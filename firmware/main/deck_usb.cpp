// USB host side of the Stream Deck +. One task owns the USB client; everyone else only
// swaps images in the slots below.
#include "deck_usb.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <usb/usb_host.h>

static const char* TAG = "deck";
static constexpr int STRIP = 12, SLOTS = 13;

static std::mutex mtx;               // guards slots, pending, info
static Jpeg slots[SLOTS];
static uint16_t pending;
static DeckInfo info;
static std::atomic<int> want_bright{-1};
static DeckEvents on_input;
static std::function<void()> on_attach;

static usb_host_client_handle_t client;
static usb_device_handle_t dev;
static usb_transfer_t *rx, *tx, *ctrl;
static proto::Pipes pipes;
static proto::Decoder decoder;
static uint8_t new_addr;
static bool gone, failed, rx_busy, tx_busy, ctrl_busy, tx_ok;
static int sent_bright = -1, cur = -1;
static unsigned page_no;
static Jpeg frame;
static int64_t tx_since, bright_retry, redraw_at;

static void set_text(const std::string& t, bool attached = false) {
  std::lock_guard g(mtx);
  info.text = t;
  info.attached = attached;
}
static void wake() { if (client) usb_host_client_unblock(client); }

void deck_usb_key(int key, Jpeg&& j) {
  { std::lock_guard g(mtx); slots[key] = std::move(j); pending |= 1 << key; }
  wake();
}
void deck_usb_strip(int x, int w, Jpeg&& j) {
  {
    std::lock_guard g(mtx);
    if (w == proto::STRIP_W) {
      slots[STRIP] = std::move(j);
      pending = (pending & 0xFF) | 1 << STRIP;   // replaces any older dial image
    } else {
      slots[8 + x / 200] = std::move(j);
      pending |= 1 << (8 + x / 200);
    }
  }
  wake();
}
void deck_usb_brightness(int p) { want_bright = p; wake(); }
Jpeg deck_usb_frame(int s) { std::lock_guard g(mtx); return s >= 0 && s < SLOTS ? slots[s] : Jpeg(); }
DeckInfo deck_usb_info() { std::lock_guard g(mtx); return info; }

static void client_event(const usb_host_client_event_msg_t* m, void*) {
  if (m->event == USB_HOST_CLIENT_EVENT_NEW_DEV) new_addr = m->new_dev.address;
  else if (m->event == USB_HOST_CLIENT_EVENT_DEV_GONE && m->dev_gone.dev_hdl == dev) gone = true;
}
static void rx_done(usb_transfer_t* t) {
  rx_busy = false;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED) { failed = true; return; }
  std::vector<proto::Event> ev;
  decoder.feed(t->data_buffer, t->actual_num_bytes, ev);
  if (!ev.empty()) on_input(ev);
}
static void tx_done(usb_transfer_t* t) {
  tx_busy = false;
  tx_ok = t->status == USB_TRANSFER_STATUS_COMPLETED && t->actual_num_bytes == t->num_bytes;
  if (!tx_ok) { ESP_LOGW(TAG, "image packet failed, status %d, %d bytes", t->status, t->actual_num_bytes); failed = true; }
}
static void ctrl_done(usb_transfer_t* t) {
  ctrl_busy = false;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED) {
    ESP_LOGW(TAG, "brightness report failed, status %d", t->status);
    sent_bright = -1;
    bright_retry = esp_timer_get_time() + 2000000;
  }
}

static bool next_report() {
  if (cur >= 0) {
    page_no++;
    bool more = cur < 8 ? proto::key_page(tx->data_buffer, cur, frame.data(), frame.size(), page_no)
              : proto::strip_page(tx->data_buffer, cur == STRIP ? 0 : (cur - 8) * 200, cur == STRIP ? 800 : 200, frame.data(), frame.size(), page_no);
    if (more) return true;
    cur = -1;
    std::lock_guard g(mtx);
    info.images++;
  }
  {
    std::lock_guard g(mtx);
    if (!pending) return false;
    // Whole strip first, then dials, then keys.
    static const uint8_t order[SLOTS] = {12, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7};
    for (int s : order) if (pending >> s & 1) { cur = s; break; }
    pending &= ~(1 << cur);
    frame = slots[cur];
  }
  page_no = 0;
  if (frame.empty()) { cur = -1; return false; }
  return cur < 8 ? proto::key_page(tx->data_buffer, cur, frame.data(), frame.size(), 0)
                 : proto::strip_page(tx->data_buffer, cur == STRIP ? 0 : (cur - 8) * 200, cur == STRIP ? 800 : 200, frame.data(), frame.size(), 0);
}

static void service() {
  const int64_t now = esp_timer_get_time();
  if (redraw_at && now > redraw_at) {               // images sent while the deck starts up can get lost
    redraw_at = 0;
    sent_bright = -1;
    on_attach();
  }
  if (!rx_busy) {
    if (usb_host_transfer_submit(rx) == ESP_OK) rx_busy = true;
    else { failed = true; return; }
  }
  const int b = want_bright;
  if (!ctrl_busy && b >= 0 && b != sent_bright && now > bright_retry) {
    // SET_REPORT(Feature, report 3) to the HID interface
    const uint8_t setup[8] = {0x21, 0x09, 0x03, 0x03, pipes.iface, 0, proto::FEATURE_REPORT, 0};
    memcpy(ctrl->data_buffer, setup, 8);
    proto::brightness(ctrl->data_buffer + 8, b);
    ctrl->num_bytes = 8 + proto::FEATURE_REPORT;
    if (usb_host_transfer_submit_control(client, ctrl) == ESP_OK) { ctrl_busy = true; sent_bright = b; }
    else bright_retry = now + 2000000;
  }
  if (tx_busy) {
    if (now - tx_since > 3000000) { ESP_LOGW(TAG, "the deck stopped taking images"); failed = true; }
    return;
  }
  if (!next_report()) return;
  tx_since = now;
  if (usb_host_transfer_submit(tx) == ESP_OK) tx_busy = true;
  else failed = true;
}

static void attach(uint8_t addr) {
  esp_err_t e = usb_host_device_open(client, addr, &dev);
  if (e != ESP_OK) { ESP_LOGE(TAG, "open: %s", esp_err_to_name(e)); return; }
  auto reject = [&](const char* why) {
    ESP_LOGE(TAG, "%s", why);
    set_text(why);
    usb_host_device_close(client, dev);
    dev = nullptr;
  };
  const usb_device_desc_t* d;
  const usb_config_desc_t* c;
  if (usb_host_get_device_descriptor(dev, &d) != ESP_OK || usb_host_get_active_config_descriptor(dev, &c) != ESP_OK)
    return reject("Could not read the USB device");
  char msg[160];
  ESP_LOGI(TAG, "USB device %04x:%04x, %d mA", d->idVendor, d->idProduct, c->bMaxPower * 2);
  if (d->idVendor != proto::VID || d->idProduct != proto::PID_PLUS) {
    snprintf(msg, sizeof msg, "USB device %04x:%04x is not a Stream Deck +", d->idVendor, d->idProduct);
    return reject(msg);
  }
  auto* raw = const_cast<uint8_t*>((const uint8_t*)c);
  ESP_LOG_BUFFER_HEX_LEVEL(TAG, raw, c->wTotalLength, ESP_LOG_INFO);   // as the deck sent it
  if (!proto::find_pipes(raw, c->wTotalLength, pipes)) return reject("The Stream Deck's USB endpoints are not as expected");
  e = usb_host_interface_claim(client, dev, pipes.iface, 0);
  if (e != ESP_OK) {
    snprintf(msg, sizeof msg, "Could not claim the Stream Deck: %s", esp_err_to_name(e));
    return reject(msg);
  }
  rx->device_handle = tx->device_handle = ctrl->device_handle = dev;
  rx->bEndpointAddress = pipes.in;
  rx->num_bytes = pipes.in_mps;
  rx->callback = rx_done;
  tx->bEndpointAddress = pipes.out;
  tx->num_bytes = proto::OUT_REPORT;
  tx->callback = tx_done;
  ctrl->bEndpointAddress = 0;
  ctrl->callback = ctrl_done;
  decoder.reset();
  sent_bright = cur = -1;
  bright_retry = 0;
  snprintf(msg, sizeof msg, "Stream Deck + connected (IN %u, OUT %u bytes)", pipes.in_mps, pipes.out_mps);
  ESP_LOGI(TAG, "%s", msg);
  set_text(msg, true);
  redraw_at = esp_timer_get_time() + 2500000;
  on_attach();
}
static void detach() {
  set_text(gone ? "Stream Deck unplugged" : "Restarting the USB connection");
  for (uint8_t ep : {pipes.in, pipes.out}) {
    usb_host_endpoint_halt(dev, ep);
    usb_host_endpoint_flush(dev, ep);
  }
  for (int i = 0; i < 40 && (rx_busy || tx_busy || ctrl_busy); i++) usb_host_client_handle_events(client, pdMS_TO_TICKS(25));
  if (rx_busy || tx_busy || ctrl_busy || usb_host_interface_release(client, dev, pipes.iface) != ESP_OK ||
      usb_host_device_close(client, dev) != ESP_OK) {
    ESP_LOGE(TAG, "USB is stuck, restarting the board");
    esp_restart();
  }
  dev = nullptr;
}
static void usb_task(void*) {
  for (;;) {
    usb_host_client_handle_events(client, pdMS_TO_TICKS(50));
    if (dev && (gone || failed)) {
      const bool reset = !gone;
      if (reset) { std::lock_guard g(mtx); info.errors++; }
      detach();
      gone = failed = false;
      if (reset) {                                  // re-enumerate
        new_addr = 0;
        usb_host_lib_set_root_port_power(false);
        vTaskDelay(pdMS_TO_TICKS(500));
        usb_host_lib_set_root_port_power(true);
      }
    }
    if (new_addr && !dev) {
      uint8_t a = new_addr;
      new_addr = 0;
      attach(a);
    }
    if (dev && !gone && !failed) service();
  }
}
static void lib_task(void*) {
  for (;;) {
    uint32_t f;
    usb_host_lib_handle_events(portMAX_DELAY, &f);
  }
}

void deck_usb_start(DeckEvents in, std::function<void()> att) {
  on_input = std::move(in);
  on_attach = std::move(att);
  info.text = "No Stream Deck detected";
#if CONFIG_DECK_EMULATED_ETHERNET
  info.text = "Emulator, no USB";                   // QEMU has no USB host
  return;
#endif
  usb_host_config_t h = {};
  h.intr_flags = ESP_INTR_FLAG_LEVEL1;
  h.root_port_unpowered = true;                     // until the client below is listening
  ESP_ERROR_CHECK(usb_host_install(&h));
  usb_host_client_config_t c = {};
  c.max_num_event_msg = 8;
  c.async.client_event_callback = client_event;
  ESP_ERROR_CHECK(usb_host_client_register(&c, &client));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(512, 0, &rx));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(proto::OUT_REPORT, 0, &tx));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(64, 0, &ctrl));
  xTaskCreatePinnedToCore(lib_task, "usb_lib", 4096, nullptr, 12, nullptr, 1);
  xTaskCreatePinnedToCore(usb_task, "usb_deck", 6144, nullptr, 11, nullptr, 1);
  usb_host_lib_set_root_port_power(true);
}
