// USB host side of the Stream Deck. One task owns the USB client; everyone else only
// swaps images in the slots below.
#include "deck_usb.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <esp_attr.h>
#include <esp_log.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <soc/soc.h>
#include <usb/usb_host.h>
#include "store.h"
#include "web.h"

static const char* TAG = "deck";
static constexpr int DIAL = proto::MAX_KEYS, STRIP = DIAL + proto::DIALS, SLOTS = STRIP + 1;

static std::mutex mtx;               // guards slots, pending, info, model
static Jpeg slots[SLOTS];
static uint64_t pending;
static const proto::Model* model = &proto::plus();   // only the USB task changes it
static DeckInfo info;
static std::atomic<int> want_bright{-1};
static DeckEvents on_input;
static std::function<void(const proto::Model&)> on_attach;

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
static uint8_t* report;               // being sent, in pieces the USB host can queue
static size_t report_len, report_off;
static int64_t tx_since, bright_retry, redraw_at, rx_at;
static std::atomic<uint32_t> beat{0};

// Getting a lost deck back. ESP-IDF tries once to set up a deck and says nothing when that fails,
// and the deck keeps its power and its last picture, so it would look frozen for good.
static constexpr int64_t SEC = 1000000;
static constexpr int TRIES = 3;               // USB restarts before the whole board restarts
static constexpr uint32_t MAX_RESTARTS = 3, RESTARTS_MAGIC = 0xDEC0BACC;
RTC_NOINIT_ATTR static uint32_t restarts_magic, restarts;   // in a row without finding a deck
static bool unsupported;                      // something else is plugged in: leave it alone
static int64_t lost_at, next_try;             // 0 = no deck is missing
static int tries;

// The USB hardware has 200 words of buffer. Most decks need them for 512-byte packets from the deck, the first
// Stream Deck for 512-byte packets to it, and there is no room for both. The split is made at startup, for the
// deck from last time. With a different kind of deck, the board restarts once the app has stored the new one.
static bool first_split;
static const proto::Model* refit;             // the deck to restart for
static int64_t refit_at;

static void set_text(const std::string& t, bool attached = false) {
  std::lock_guard g(mtx);
  info.text = t;
  info.attached = attached;
}
static void wake() { if (client) usb_host_client_unblock(client); }

void deck_usb_key(const proto::Model& m, int key, Jpeg&& j) {
  {
    std::lock_guard g(mtx);
    if (&m != model) return;
    slots[key] = std::move(j);
    pending |= 1ull << key;
  }
  wake();
}
void deck_usb_strip(const proto::Model& m, int x, int w, Jpeg&& j) {
  {
    std::lock_guard g(mtx);
    if (&m != model) return;
    if (w == proto::STRIP_W || !m.dials) {
      slots[STRIP] = std::move(j);
      pending = (pending & 0xFFFFFFFF) | 1ull << STRIP;   // replaces any older dial image
    } else {
      slots[DIAL + x / 200] = std::move(j);
      pending |= 1ull << (DIAL + x / 200);
    }
  }
  wake();
}
void deck_usb_brightness(int p) { want_bright = p; wake(); }
Jpeg deck_usb_frame(int s) { std::lock_guard g(mtx); return s >= 0 && s < SLOTS ? slots[s] : Jpeg(); }
uint32_t deck_usb_beat() { return beat; }
DeckInfo deck_usb_info() { std::lock_guard g(mtx); return info; }

static void client_event(const usb_host_client_event_msg_t* m, void*) {
  if (m->event == USB_HOST_CLIENT_EVENT_NEW_DEV) new_addr = m->new_dev.address;
  else if (m->event == USB_HOST_CLIENT_EVENT_DEV_GONE && m->dev_gone.dev_hdl == dev) gone = true;
}
static void rx_done(usb_transfer_t* t) {
  rx_busy = false;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED) {
    if (!gone && !failed) ESP_LOGW(TAG, "reading keys failed, status %d", t->status);
    failed = true;
    return;
  }
  rx_at = esp_timer_get_time();
  std::vector<proto::Event> ev;
  decoder.feed(t->data_buffer, t->actual_num_bytes, ev);
  if (!ev.empty()) on_input(ev);
}
static void tx_done(usb_transfer_t* t) {
  tx_busy = false;
  tx_ok = t->status == USB_TRANSFER_STATUS_COMPLETED && t->actual_num_bytes == t->num_bytes;
  if (!tx_ok && !gone && !failed) ESP_LOGW(TAG, "image packet failed, status %d, %d bytes", t->status, t->actual_num_bytes);
  failed |= !tx_ok;
}
static void ctrl_done(usb_transfer_t* t) {
  ctrl_busy = false;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED) {
    ESP_LOGW(TAG, "brightness report failed, status %d", t->status);
    sent_bright = -1;
    bright_retry = esp_timer_get_time() + 2000000;
  }
}

// The first Stream Deck shows nothing until it has been greeted the way a PC does it.
// (Found by Retsamel, sequence from dochevviktor's esp-deck, MIT.)
static void greet_done(usb_transfer_t* t) {
  ctrl_busy = false;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED) ESP_LOGW(TAG, "greeting failed, status %d", t->status);
}
static void greet(uint8_t type, uint8_t request, uint16_t value, uint16_t len) {
  if (ctrl_busy || gone) return;
  const uint8_t setup[8] = {type, request, (uint8_t)value, (uint8_t)(value >> 8), pipes.iface, 0, (uint8_t)len, (uint8_t)(len >> 8)};
  memcpy(ctrl->data_buffer, setup, 8);
  ctrl->num_bytes = 8 + (len + 63) / 64 * 64;       // whole packets, as ESP-IDF wants it
  if (usb_host_transfer_submit_control(client, ctrl) != ESP_OK) { ESP_LOGW(TAG, "greeting not sent"); return; }
  ctrl_busy = true;
  for (int i = 0; i < 40 && ctrl_busy; i++) usb_host_client_handle_events(client, pdMS_TO_TICKS(25));
}
static void greet_first() {
  ctrl->callback = greet_done;
  greet(0x21, 0x0A, 0, 0);                          // SET_IDLE
  greet(0x81, 0x06, 0x2200, 267);                   // GET_DESCRIPTOR, HID report
  greet(0xA1, 0x01, 0x0304, 17);                    // GET_REPORT, feature 4 (its firmware version)
  ctrl->callback = ctrl_done;
  memset(report, 0, proto::MAX_REPORT);             // an empty report ends a picture that was cut off
  report[0] = 2;
  report_len = proto::MAX_REPORT;
}

static bool fill_report() {
  report_off = 0;
  report_len = cur < DIAL ? proto::key_page(*model, report, cur, frame.data(), frame.size(), page_no)
             : !model->dials ? proto::bar_page(report, frame.data(), frame.size(), page_no)
             : proto::strip_page(report, cur == STRIP ? 0 : (cur - DIAL) * 200, cur == STRIP ? 800 : 200, frame.data(), frame.size(), page_no);
  return report_len;
}
static bool next_report() {
  if (cur >= 0) {
    page_no++;
    if (fill_report()) return true;
    cur = -1;
    std::lock_guard g(mtx);
    info.images++;
  }
  {
    std::lock_guard g(mtx);
    if (!pending) return false;
    // Whole strip first, then dials, then keys.
    if (pending >> STRIP & 1) cur = STRIP;
    else {
      for (int s = DIAL; s < STRIP && cur < 0; s++) if (pending >> s & 1) cur = s;
      for (int s = 0; s < DIAL && cur < 0; s++) if (pending >> s & 1) cur = s;
    }
    pending &= ~(1ull << cur);
    frame = slots[cur];
  }
  page_no = 0;
  if (!frame.empty() && fill_report()) return true;
  cur = -1;
  return false;
}

// Why did a transfer get stuck? Enabled channels mean that the deck keeps saying "not now", a stopped one
// that the USB host lost track. Frame numbers that stand still mean that the USB host itself has stopped.
static void log_usb(int64_t now) {
  constexpr uint32_t USB = 0x60080000;        // reading these changes nothing
  const unsigned frame_no = REG_READ(USB + 0x408) & 0xFFFF;
  vTaskDelay(pdMS_TO_TICKS(20));
  ESP_LOGW(TAG, "picture %d, byte %u of %u, last key or dial %d s ago, waiting: keys %d, brightness %d", cur, (unsigned)report_off,
           (unsigned)report_len, (int)((now - rx_at) / SEC), rx_busy, ctrl_busy);
  ESP_LOGW(TAG, "port %08x, frame %u then %u, interrupts %08x, channels %08x", (unsigned)REG_READ(USB + 0x440), frame_no,
           (unsigned)(REG_READ(USB + 0x408) & 0xFFFF), (unsigned)REG_READ(USB + 0x14), (unsigned)REG_READ(USB + 0x414));
  for (uint32_t c = 0; c < 8; c++) {
    const uint32_t at = USB + 0x500 + c * 0x20;
    if (const uint32_t chr = REG_READ(at); chr & 0x7FF)
      ESP_LOGW(TAG, "channel %u: endpoint %u %s, %08x, status %08x, size %08x", (unsigned)c, (unsigned)(chr >> 11 & 15),
               chr >> 15 & 1 ? "in" : "out", (unsigned)chr, (unsigned)REG_READ(at + 8), (unsigned)REG_READ(at + 0x10));
  }
}

static void service() {
  const int64_t now = esp_timer_get_time();
  if (redraw_at && now > redraw_at) {               // images sent while the deck starts up can get lost
    redraw_at = 0;
    sent_bright = -1;
    on_attach(*model);
  }
  if (!rx_busy) {
    if (usb_host_transfer_submit(rx) == ESP_OK) rx_busy = true;
    else { failed = true; return; }
  }
  const int b = want_bright;
  if (!ctrl_busy && b >= 0 && b != sent_bright && now > bright_retry) {
    // SET_REPORT(Feature, report ID) to the HID interface
    const uint8_t n = proto::brightness(*model, ctrl->data_buffer + 8, b);
    const uint8_t setup[8] = {0x21, 0x09, ctrl->data_buffer[8], 0x03, pipes.iface, 0, n, 0};
    memcpy(ctrl->data_buffer, setup, 8);
    ctrl->num_bytes = 8 + n;
    if (usb_host_transfer_submit_control(client, ctrl) == ESP_OK) { ctrl_busy = true; sent_bright = b; }
    else bright_retry = now + 2000000;
  }
  if (tx_busy) {
    if (now - tx_since > 3000000) { ESP_LOGW(TAG, "the deck stopped taking images"); log_usb(now); failed = true; }
    return;
  }
  if (report_off >= report_len && !next_report()) return;
  // The host takes at most 32 packets at once. Cut at full packets, the deck sees one report.
  const size_t n = std::min({report_len - report_off, proto::OUT_REPORT, (size_t)pipes.out_mps * 32});
  memcpy(tx->data_buffer, report + report_off, n);
  tx->num_bytes = n;
  report_off += n;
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
  const proto::Model* found = d->idVendor == proto::VID ? proto::find_model(d->idProduct) : nullptr;
  if (!found) {
    snprintf(msg, sizeof msg, "USB device %04x:%04x is not a supported Stream Deck", d->idVendor, d->idProduct);
    unsupported = true;
    return reject(msg);
  }
  const bool first = found->wire == proto::Model::First;
  if (first != first_split) {
    refit = found;
    refit_at = esp_timer_get_time() + SEC;
    unsupported = true;                             // not lost, so don't go looking for it
    restarts = 0;
    on_attach(*found);                              // the app stores it
    return reject("Restarting for a different kind of Stream Deck");
  }
  auto* raw = const_cast<uint8_t*>((const uint8_t*)c);
  ESP_LOG_BUFFER_HEX_LEVEL(TAG, raw, c->wTotalLength, ESP_LOG_INFO);   // as the deck sent it
  if (!proto::find_pipes(raw, c->wTotalLength, pipes, first)) return reject("The Stream Deck's USB endpoints are not as expected");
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
  tx->callback = tx_done;
  ctrl->bEndpointAddress = 0;
  ctrl->callback = ctrl_done;
  {
    std::lock_guard g(mtx);
    if (found != model) {                           // nothing drawn for the other one fits
      model = found;
      pending = 0;
      for (auto& s : slots) s.clear();
    }
  }
  decoder.reset(*model);
  sent_bright = cur = -1;
  report_len = report_off = 0;
  bright_retry = 0;
  rx_at = esp_timer_get_time();
  if (first) greet_first();
  snprintf(msg, sizeof msg, "%s connected (IN %u, OUT %u bytes)", model->name, pipes.in_mps, pipes.out_mps);
  ESP_LOGI(TAG, "%s", msg);
  set_text(msg, true);
  lost_at = tries = 0;
  restarts = 0;
  redraw_at = esp_timer_get_time() + 2500000;
  on_attach(*model);
}
[[noreturn]] static void stuck() {
  ESP_LOGE(TAG, "USB is stuck, restarting the board");
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_restart();
}
// After an error, take the port's power away before anything else. Stopping a transfer on a port that is on
// can wait forever in ESP-IDF, when the channel stops with an error or doesn't answer (esp-usb issue 633).
// Without power, ESP-IDF drops the transfers by itself, as if the deck had been unplugged.
static void drop() {
  ESP_LOGW(TAG, "restarting the USB connection");
  usb_host_lib_set_root_port_power(false);
  for (int i = 0; i < 40 && !gone; i++) usb_host_client_handle_events(client, pdMS_TO_TICKS(25));
  if (!gone) stuck();
}
static void detach() {                        // only once the deck is gone, see drop()
  for (uint8_t ep : {pipes.in, pipes.out}) {
    usb_host_endpoint_halt(dev, ep);
    usb_host_endpoint_flush(dev, ep);
  }
  for (int i = 0; i < 40 && (rx_busy || tx_busy || ctrl_busy); i++) usb_host_client_handle_events(client, pdMS_TO_TICKS(25));
  if (rx_busy || tx_busy || ctrl_busy || usb_host_interface_release(client, dev, pipes.iface) != ESP_OK ||
      usb_host_device_close(client, dev) != ESP_OK) {
    stuck();
  }
  dev = nullptr;
}
static void power_cycle() {                   // of the USB port only, the deck keeps its 5 V
  new_addr = 0;
  usb_host_lib_set_root_port_power(false);
  vTaskDelay(pdMS_TO_TICKS(500));
  const esp_err_t e = usb_host_lib_set_root_port_power(true);
  if (e != ESP_OK) ESP_LOGW(TAG, "USB port: %s", esp_err_to_name(e));
}
static bool may_restart() {
  if (restarts >= MAX_RESTARTS || web_updating()) return false;
  esp_ota_img_states_t s;                     // restarting a new firmware too early would undo the update
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &s) != ESP_OK || s != ESP_OTA_IMG_PENDING_VERIFY;
}
static void recover() {
  const int64_t now = esp_timer_get_time();
  if (!lost_at) {
    usb_host_lib_info_t i;                    // seen, but not set up: normally over in a moment
    if (!restarts && (usb_host_lib_info(&i) != ESP_OK || !i.num_devices)) return;
    lost_at = now;
    next_try = now + 5 * SEC;
    return;
  }
  if (now < next_try) return;
  if (tries >= TRIES && may_restart()) {
    restarts++;
    ESP_LOGW(TAG, "the deck did not come back, restarting the board (%u of %u)", (unsigned)restarts, (unsigned)MAX_RESTARTS);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
  }
  if (tries < TRIES) ESP_LOGW(TAG, "no deck, restarting USB (%d of %d)", ++tries, TRIES);
  power_cycle();
  next_try = esp_timer_get_time() + (tries < TRIES ? 10 : 60) * SEC;
}
static void restart_to_refit() {
  if (esp_timer_get_time() < refit_at) return;
  refit_at = esp_timer_get_time() + SEC;
  if (store_get("model") != std::to_string(refit->pid)) return;   // without it, this would go round in circles
  vTaskDelay(pdMS_TO_TICKS(1000));                  // the app may still be storing the rest
  if (!may_restart()) return;                       // later, once the update has proven itself
  ESP_LOGW(TAG, "restarting to set up USB for the %s", refit->name);
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_restart();
}
static void usb_task(void*) {
  for (;;) {
    beat = (uint32_t)(esp_timer_get_time() / 1000) | 1;
    usb_host_client_handle_events(client, pdMS_TO_TICKS(50));
    if (dev && (gone || failed)) {
      const bool reset = !gone;
      if (reset) { std::lock_guard g(mtx); info.errors++; }
      set_text(reset ? "Restarting the USB connection" : "Stream Deck unplugged");
      if (reset) drop();
      detach();
      gone = failed = false;
      tries = 0;
      if (reset) power_cycle();                     // re-enumerate
      lost_at = esp_timer_get_time();
      next_try = lost_at + (reset ? 5 : 30) * SEC;  // unplugged: give it time to be plugged in again
    }
    if (new_addr && !dev) {
      uint8_t a = new_addr;
      new_addr = 0;
      unsupported = false;
      refit = nullptr;
      attach(a);
    }
    if (refit) restart_to_refit();
    if (!dev && !unsupported) recover();
    if (dev && !gone && !failed) service();
  }
}
static void lib_task(void*) {
  for (;;) {
    uint32_t f;
    usb_host_lib_handle_events(portMAX_DELAY, &f);
  }
}

void deck_usb_start(DeckEvents in, std::function<void(const proto::Model&)> att) {
  on_input = std::move(in);
  on_attach = std::move(att);
  info.text = "No Stream Deck detected";
#if CONFIG_DECK_EMULATED_ETHERNET
  info.text = "Emulator, no USB";                   // QEMU has no USB host
  return;
#endif
  report = new uint8_t[proto::MAX_REPORT];
  if (restarts_magic != RESTARTS_MAGIC || esp_reset_reason() == ESP_RST_POWERON) { restarts_magic = RESTARTS_MAGIC; restarts = 0; }
  usb_host_config_t h = {};
  h.intr_flags = ESP_INTR_FLAG_LEVEL1;
  h.root_port_unpowered = true;                     // until the client below is listening
  const proto::Model* last = proto::find_model(atoi(store_get("model").c_str()));
  first_split = last && last->wire == proto::Model::First;
  if (first_split) h.fifo_settings_custom = {.nptx_fifo_lines = 16, .ptx_fifo_lines = 149, .rx_fifo_lines = 35};
  ESP_ERROR_CHECK(usb_host_install(&h));
  usb_host_client_config_t c = {};
  c.max_num_event_msg = 8;
  c.async.client_event_callback = client_event;
  ESP_ERROR_CHECK(usb_host_client_register(&c, &client));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(512, 0, &rx));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(proto::OUT_REPORT, 0, &tx));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(512, 0, &ctrl));
  xTaskCreatePinnedToCore(lib_task, "usb_lib", 4096, nullptr, 12, nullptr, 1);
  xTaskCreatePinnedToCore(usb_task, "usb_deck", 6144, nullptr, 11, nullptr, 1);
  usb_host_lib_set_root_port_power(true);
}
