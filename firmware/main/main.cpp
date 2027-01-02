// Stream Deck on an ESP32-S3, controlling Home Assistant over Wi-Fi.
#include <atomic>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <driver/gpio.h>
#include <esp_app_desc.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "app.h"
#include "deck_usb.h"
#include "ha.h"
#include "native_server.h"
#include "net.h"
#include "store.h"
#include "web.h"

static const char* TAG = "main";
extern const uint8_t mdi_ttf[] asm("_binary_mdi_ttf_start"), roboto_ttf[] asm("_binary_roboto_ttf_start");
extern const char icons_start[] asm("_binary_icons_txt_start"), icons_end[] asm("_binary_icons_txt_end");
extern const uint8_t easter_start[] asm("_binary_easter_bin_start"), easter_end[] asm("_binary_easter_bin_end");
extern const char default_layout[] asm("_binary_default_layout_json_start");

struct Msg {
  enum { HaText, HaDrop, Input, Attached, NewLayout, NewHa, Brightness, Screen, Page } type;
  std::string text = {};
  proto::Event ev = {proto::Event::KeyUp};
  std::unique_ptr<Layout> layout = {};
  const proto::Model* model = nullptr;   // Attached
  int connection = 0;                // HaText, HaDrop: which one it came from
  int value = 0;                     // Brightness: percent, Screen: 1 = on, Page: index
};
static QueueHandle_t queue;
static std::mutex app_mtx;           // the app belongs to app_task; the web page only reads its status
static App* app;

static void post(Msg* m) {
  if (xQueueSend(queue, &m, pdMS_TO_TICKS(500)) != pdTRUE) { ESP_LOGW(TAG, "busy, dropped an event"); delete m; }
}
static uint32_t ms() { return esp_timer_get_time() / 1000; }

// Layouts saved by versions before the light shows don't mention them: use the built-in ones.
static void add_shows(Layout& l) {
  Layout d;
  if (!l.shows.given && parse_layout(default_layout, d).empty()) l.shows = d.shows;
}

// Until a deck is plugged in, the one from last time. The web page and the starter layout depend on it.
static std::atomic<const proto::Model*> deck{&proto::plus()};
static std::string starter() { return starter_layout(default_layout, *deck); }

// A deck whose layout was never saved gets a few lights from Home Assistant.
// "filled" in the store marks such a layout. It is dropped again when a different deck is connected. Anything saved by a person is left alone.
static enum { NoFill, WantFill, Filling } fill;     // these three are guarded by app_mtx
static uint32_t filled_at;
static int layout_rev;
static void fill_step(uint32_t now) {
  if (fill == NoFill || app->ha() != App::Ha::Ready) return;
  const Suggester& s = app->suggestions();
  if (fill == WantFill) {
    app->suggest();
    fill = Filling;
  } else if (s.state() == Suggester::Idle) {
    fill = WantFill;                 // the connection was lost in between
  } else if (s.state() == Suggester::Done) {
    fill = NoFill;
    if (!store_get("layout").empty()) return;
    const std::string made = s.fill(starter(), *deck);
    Layout l;
    if (made.empty() || !parse_layout(made.c_str(), l).empty()) { ESP_LOGW(TAG, "found no lights to put on the keys"); return; }
    if (!store_set("filled", "1") || !store_set("layout", made)) return;
    ESP_LOGI(TAG, "put some lights on the keys");
    add_shows(l);
    app->set_layout(std::move(l));
    layout_rev++;
    filled_at = now | 1;
  }
}

static void attached(const proto::Model& m) {
  if (&m != deck) {
    deck = &m;
    store_set("model", std::to_string(m.pid));
    if (!store_get("filled").empty()) {              // it was made for the other deck
      store_set("layout", "");
      store_set("filled", "");
    }
    if (store_get("layout").empty()) { fill = WantFill; layout_rev++; }
    Layout l;
    if (store_get("layout").empty() && parse_layout(starter().c_str(), l).empty()) {
      add_shows(l);
      app->deck_attached(m);
      app->set_layout(std::move(l));
      return;
    }
  }
  app->deck_attached(m);
}

static std::atomic<uint32_t> app_beat{0};   // when the app task was last seen alive
static bool ha_running;
static uint32_t ha_since;             // last time it was connected or started over
static int connection;                // counts up, so what is still queued from an older one is ignored
static void connect_ha() {
  const HaAddress a = ha_parse(store_get("ha"));
  const std::string token = store_get("token");
  ha_running = net_online() && !a.host.empty() && !token.empty();
  if (!ha_running) return;
  app->set_token(token);
  ha_since = ms();
  auto from = [n = ++connection](Msg* m) { m->connection = n; post(m); };
  ha_start(a, [from](std::string&& s) { from(new Msg{Msg::HaText, std::move(s)}); }, [from] { from(new Msg{Msg::HaDrop}); });
}

// What to show on the touch strip while something still needs setting up.
static void update_notice(uint32_t now) {
  static uint32_t online_at = 0;
  std::string t, d;
  if (!net_online()) {
    online_at = 0;
    if (net_setup_mode()) {
      t = std::string("Join Wi-Fi \"") + SETUP_SSID + "\", password: " + SETUP_PASS;
      d = "Then open http://192.168.4.1 on that phone or computer";
    } else { t = "Connecting to Wi-Fi"; d = store_get("ssid"); }
  } else {
    if (!online_at) online_at = now | 1;
    const std::string url = "http://" + std::string(HOSTNAME) + ".local  or  http://" + net_ip();
    if (store_get("token").empty() || store_get("ha").empty()) { t = "Connect Home Assistant from your computer"; d = url; }
    else if (now - online_at < 8000 && now < 60000 && store_get("layout").empty()) { t = "Edit this deck at"; d = url; }
    else if (filled_at && now - filled_at < 8000 && (*deck).dials) { t = "Here are some of your lights. Change them at"; d = url; }
  }
  app->set_notice(t, d);
  app->set_link({net_online(), net_setup_mode(), !store_get("token").empty() && !store_get("ha").empty(), store_get("ssid"),
                 ha_parse(store_get("ha")).host, "http://" + std::string(HOSTNAME) + ".local  or  http://" + net_ip(), net_problem()});
}

static void app_task(void*) {
  uint32_t notice_at = 0;
  bool more = true, was_online = false;
  for (;;) {
    app_beat = ms();
    Msg* m = nullptr;
    if (xQueueReceive(queue, &m, more ? 0 : pdMS_TO_TICKS(20)) == pdTRUE) {
      std::unique_ptr<Msg> own(m);
      std::lock_guard g(app_mtx);
      switch (m->type) {
        case Msg::HaText: if (m->connection == connection) app->ha_text(m->text.data(), m->text.size()); break;
        case Msg::HaDrop: if (m->connection == connection) app->ha_disconnected(); break;
        case Msg::Input: app->input(m->ev, ms()); break;
        case Msg::Attached: attached(*m->model); break;
        case Msg::NewLayout:
          net_power_save(m->layout->wifi_save);
          app->set_layout(std::move(*m->layout));
          break;
        case Msg::Brightness: app->set_brightness(m->value); break;
        case Msg::Screen: app->set_screen(m->value); break;
        case Msg::Page: app->set_page(m->value); break;
        case Msg::NewHa:
          ha_stop();
          app->ha_restart();
          if (store_get("layout").empty()) fill = WantFill;
          connect_ha();
          break;
      }
      // Asking again with a bad token could get the deck banned, so wait for a new one.
      if (app->ha() == App::Ha::BadToken && ha_running) { ha_running = false; ha_stop(); }
      more = true;
      continue;                       // input always goes before drawing
    }
    const uint32_t now = ms();
    std::lock_guard g(app_mtx);
    if (now - notice_at >= 250) {
      notice_at = now;
      update_notice(now);
      fill_step(now);
      if (net_online() && !was_online) {
        was_online = true;
        esp_ota_mark_app_valid_cancel_rollback();
        if (!ha_running) connect_ha();
      }
      // The client reconnects by itself. If that has not worked for a while, start it afresh.
      if (app->ha() == App::Ha::Ready || !net_online()) ha_since = now;
      // Signed: connecting just above makes ha_since a little later than now.
      if (ha_running && (int32_t)(now - ha_since) > 60000) connect_ha();
    }
    more = app->tick(now);
    if (more) vTaskDelay(1);
  }
}

// Nothing here should take more than a few seconds. A slow network can add up to about half a minute.
static constexpr uint32_t STUCK_MS = 90000, USB_STUCK_MS = 30000;
static void check_alive() {
  const uint32_t app_at = app_beat, usb_at = deck_usb_beat(), now = ms();   // the clock last
  const char* who = now - app_at > STUCK_MS ? "app" : usb_at && now > usb_at && now - usb_at > USB_STUCK_MS ? "USB" : nullptr;
  if (!who) return;
  ESP_LOGE(TAG, "the %s task is stuck, restarting the board", who);
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_system_abort("a task is stuck");   // unlike esp_restart, does not wait for anything
}

static void button_task(void*) {      // hold BOOT for 5 s to forget the Wi-Fi network; also the watchdog
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << GPIO_NUM_0;
  c.mode = GPIO_MODE_INPUT;
  c.pull_up_en = GPIO_PULLUP_ENABLE;
  gpio_config(&c);
  bool seen_up = false;               // ignore a pin that is stuck low
  for (int held = 0;; vTaskDelay(pdMS_TO_TICKS(100))) {
    check_alive();
    held = gpio_get_level(GPIO_NUM_0) ? 0 : held + 1;
    seen_up |= held == 0;
    if (seen_up && held == 50) {
      ESP_LOGW(TAG, "BOOT held: forgetting the Wi-Fi network");
      store_set("ssid", "");
      store_set("pass", "");
      esp_restart();
    }
  }
}

extern "C" void app_main() {
  log_capture_start();
  store_init();
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  if (!render_init(roboto_ttf, mdi_ttf, icons_start, icons_end - icons_start)) ESP_LOGE(TAG, "fonts are damaged");
  if (!render_art(easter_start, easter_end - easter_start)) ESP_LOGE(TAG, "the theme's pictures are damaged");

  queue = xQueueCreate(64, sizeof(Msg*));
  App::Out out;
  out.send = ha_send;
  out.key = [](int k, Jpeg&& j) { deck_usb_key(app->model(), k, std::move(j)); };
  out.strip = [](int x, int w, Jpeg&& j) { deck_usb_strip(app->model(), x, w, std::move(j)); };
  out.brightness = deck_usb_brightness;
  out.log = [](const std::string& s) { ESP_LOGW("deck", "%s", s.c_str()); };
  out.details = [] {
    return Details{net_ip(), net_mac(), esp_app_get_description()->date, restart_reason(), SETUP_SSID, SETUP_PASS, "http://192.168.4.1", net_rssi(), (uint32_t)(esp_timer_get_time() / 1000000)};
  };
  app = new App(out);
  app->set_version(esp_app_get_description()->version);
  if (const auto* m = proto::find_model(atoi(store_get("model").c_str()))) {
    deck = m;
    app->deck_attached(*m);
  }

  Layout l;
  std::string saved = store_get("layout");
  std::string err = saved.empty() ? "none saved" : parse_layout(saved.c_str(), l);
  if (!err.empty()) {
    ESP_LOGI(TAG, "using the built-in layout (%s)", err.c_str());
    err = parse_layout(starter().c_str(), l);
    if (!err.empty()) ESP_LOGE(TAG, "built-in layout: %s", err.c_str());
  }
  if (saved.empty()) fill = WantFill;
  add_shows(l);
  net_power_save_early(l.wifi_save);
  app->set_layout(std::move(l));

  net_start(store_get("ssid"), store_get("pass"));
  deck_usb_start([](const std::vector<proto::Event>& ev) { for (auto& e : ev) post(new Msg{Msg::Input, "", e}); },
                 [](const proto::Model& model) { Msg* m = new Msg{Msg::Attached}; m->model = &model; post(m); });
  app_beat = ms();
  xTaskCreatePinnedToCore(app_task, "app", 16384, nullptr, 5, nullptr, 0);
  xTaskCreate(button_task, "button", 3072, nullptr, 2, nullptr);

  WebHooks w;
  w.app_status = [] { std::lock_guard g(app_mtx); return app->status_json(); };
  w.layout = [] { std::string s = store_get("layout"); return s.empty() ? starter() : s; };
  w.save_layout = [](const std::string& s) -> std::string {
    auto l = std::make_unique<Layout>();
    std::string e = parse_layout(s.c_str(), *l);
    if (!e.empty()) return e;
    add_shows(*l);
    {
      std::lock_guard g(app_mtx);
      if (!store_set("layout", s)) return "There is not enough room to save this layout.";
      store_set("filled", "");
      fill = NoFill;
      layout_rev++;
    }
    Msg* m = new Msg{Msg::NewLayout};
    m->layout = std::move(l);
    post(m);
    return "";
  };
  w.save_ha = [](const std::string& host, const std::string& token) -> std::string {
    if (ha_parse(host).host.empty()) return "Enter the address of Home Assistant.";
    if (token.empty() && store_get("token").empty()) return "Paste a long-lived access token.";
    if (!store_set("ha", host) || (!token.empty() && !store_set("token", token))) return "Could not save that.";
    post(new Msg{Msg::NewHa});
    return "";
  };
  w.input = [](const proto::Event& e) { post(new Msg{Msg::Input, "", e}); };
  w.layout_info = [] {
    std::lock_guard g(app_mtx);
    return WebHooks::Info{layout_rev, !store_get("filled").empty(), fill != NoFill && app->ha() == App::Ha::Ready};
  };
  web_start(std::move(w));

  static uint32_t started_at;        // in seconds since 1970. Only the native task uses it.
  NativeServer n;
  n.info = [] {
    std::string mac = net_mac();
    for (char& c : mac) c = toupper(c);
    std::lock_guard g(app_mtx);
    return NativeApi::Info{net_name(), mac, esp_app_get_description()->version, std::string((*deck).name) + " on an ESP32-S3",
                           app->page_names(), app->pages_rev()};
  };
  n.state = [] {
    static int rssi;                 // only this one task gets here
    static uint32_t rssi_at;
    if (!rssi_at || ms() - rssi_at > 10000) { rssi = net_rssi(); rssi_at = ms() | 1; }
    const DeckInfo d = deck_usb_info();
    NativeApi::State s;
    s.deck = d.attached;
    s.usb_errors = d.errors;
    s.rssi = rssi;
    s.started = started_at;
    std::lock_guard g(app_mtx);
    s.brightness = app->brightness();
    s.screen = app->screen_on();
    s.page = app->page_index();
    s.pages_rev = app->pages_rev();
    return s;
  };
  static auto tell = [](decltype(Msg::type) t, int value) { Msg* m = new Msg{t}; m->value = value; post(m); };
  n.hooks.brightness = [](int percent) { tell(Msg::Brightness, percent); };
  n.hooks.screen = [](bool on) { tell(Msg::Screen, on); };
  n.hooks.page = [](int index) { tell(Msg::Page, index); };
  n.hooks.clock = [](uint32_t now) { if (!started_at) started_at = now - ms() / 1000; };
  n.hooks.restart = [] {
    if (web_updating()) return;
    ESP_LOGW(TAG, "restart asked for in Home Assistant");
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
  };
  native_start(std::move(n));
  ESP_LOGI(TAG, "ready");
}
