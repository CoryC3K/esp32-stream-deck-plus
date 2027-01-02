// Runs the deck logic on a PC. Loaded from Python with ctypes.
#include <cstdio>
#include <cstring>
#include "app.h"
#include "native.h"
typedef void (*Cb)(int kind, int a, int b, const uint8_t* d, size_t n);
static App* app; static Cb cb; static proto::Decoder dec; static const proto::Model* model = &proto::plus();
static int rssi = -58;
extern "C" {
int sim_init(const uint8_t* t, const uint8_t* m, const char* ic, size_t n, Cb c, const char* token) {
  cb = c;
  App::Out o;
  o.send = [](const std::string& s) { cb(0, 0, 0, (const uint8_t*)s.data(), s.size()); };
  o.key = [](int k, Jpeg&& j) { cb(1, k, 0, j.data(), j.size()); };
  o.strip = [](int x, int w, Jpeg&& j) { cb(2, x, w, j.data(), j.size()); };
  o.brightness = [](int b) { cb(3, b, 0, nullptr, 0); };
  o.log = [](const std::string& s) { cb(4, 0, 0, (const uint8_t*)s.data(), s.size()); };
  o.details = [] { return Details{"192.168.1.77", "a0:85:e3:0b:7c:14", "Dec 30 2026", "power on", "StreamDeck-Setup", "streamdeck", "http://192.168.4.1", rssi, 273840}; };
  delete app; app = new App(o); app->set_token(token); app->set_version("1.11.0"); if (model != &proto::plus()) app->deck_attached(*model); dec.reset(*model);
  return render_init(t, m, ic, n);
}
const char* sim_layout(const char* j) { static std::string e; Layout l; e = parse_layout(j, l); if (e.empty()) app->set_layout(l); return e.c_str(); }
void sim_text(const char* s, size_t n) { app->ha_text(s, n); }
void sim_link(int online, int hotspot, int saved, const char* ssid, const char* problem) {
  app->set_link({!!online, !!hotspot, !!saved, ssid, "192.168.1.5:8123", "http://deck.local  or  http://192.168.1.77", problem});
  app->set_notice(hotspot ? "Join Wi-Fi \"StreamDeck-Setup\", password: streamdeck" : "", hotspot ? "Then open http://192.168.4.1 on that phone or computer" : "");
}
void sim_rssi(int r) { rssi = r; }
void sim_drop() { app->ha_disconnected(); }
void sim_report(const uint8_t* d, size_t n, uint32_t now) { std::vector<proto::Event> v; dec.feed(d, n, v); for (auto& e : v) app->input(e, now); }
int sim_tick(uint32_t now) { return app->tick(now); }
const char* sim_status() { static std::string s; s = app->status_json(); return s.c_str(); }
// Before sim_init: which deck to be. 0 = not supported.
int sim_model(int pid) { auto* m = proto::find_model(pid); if (m) model = m; return m != nullptr; }
const char* sim_starter(const char* plus) { static std::string s; s = starter_layout(plus, *model); return s.c_str(); }
void sim_suggest() { app->suggest(); }
int sim_suggest_state() { return app->suggestions().state(); }
const char* sim_fill(const char* plus) { static std::string s; s = app->suggestions().fill(starter_layout(plus, *model), *model); return s.c_str(); }
void sim_set_screen(int on) { app->set_screen(on); }
int sim_screen_on() { return app->screen_on(); }
void sim_set_page(int i) { app->set_page(i); }
int sim_page() { return app->page_index(); }
int sim_pages_rev() { return app->pages_rev(); }
const char* sim_page_names() { static std::string s; s.clear(); for (auto& n : app->page_names()) s += n + "\n"; return s.c_str(); }
void sim_set_brightness(int p) { app->set_brightness(p); }
int sim_get_brightness() { return app->brightness(); }
// The device connection: one client at a time.
static NativeApi* napi; static std::string nout;
void nat_open(const char* name, const char* mac) {
  delete napi;
  napi = new NativeApi({name, mac, "1.2.3", "Stream Deck +", {"Home", "Lamps", "Lamps (2)"}, 7}, {[](int p) { cb(5, p, 0, nullptr, 0); }, [] { cb(6, 0, 0, nullptr, 0); },
    [](bool on) { cb(7, on, 0, nullptr, 0); }, [](int i) { cb(8, i, 0, nullptr, 0); }, [](uint32_t t) { cb(9, t, 0, nullptr, 0); }});
}
int nat_feed(const uint8_t* d, size_t n) { return napi->feed((const char*)d, n, nout); }
int nat_update(int brightness, int deck, int screen, int page, int rev, int rssi, unsigned errors, uint32_t started, uint32_t now) {
  return napi->update({brightness, !!deck, !!screen, page, rev, rssi, errors, started}, now, nout);
}
size_t nat_take(uint8_t* o, size_t max) { size_t n = std::min(max, nout.size()); memcpy(o, nout.data(), n); nout.erase(0, n); return n; }
// The keys' texts, lines separated by |, keys by newlines.
const char* sim_message(const char* t, const char* d, int keys) {
  static std::string s; s.clear();
  for (auto& c : fit_message(t, d, keys).cells) { for (auto& l : c.lines) s += l + "|"; s += "\n"; }
  return s.c_str();
}
int sim_brightness(uint8_t* o, int p) { return proto::brightness(*model, o, p); }
int sim_bar_page(uint8_t* o, const uint8_t* j, size_t n, unsigned p) { return proto::bar_page(o, j, n, p); }
int sim_key_page(uint8_t* o, int k, const uint8_t* j, size_t n, unsigned p) { return proto::key_page(*model, o, k, j, n, p); }
int sim_strip_page(uint8_t* o, int x, int w, const uint8_t* j, size_t n, unsigned p) { return proto::strip_page(o, x, w, j, n, p); }
int sim_pipes(uint8_t* c, size_t n, int* r, int first) { proto::Pipes p; bool ok = proto::find_pipes(c, n, p, first); r[0] = p.iface; r[1] = p.in; r[2] = p.out; r[3] = p.in_mps; r[4] = p.out_mps; return ok; }
}
// Days since 1970, and whether the Easter theme is on that day.
extern "C" int sim_easter(int y) { return easter(y); }
extern "C" int sim_theme_on(int y, int m, int d) { return theme_on(y, m, d) == Theme::Easter; }
extern "C" int sim_art(const uint8_t* d, size_t n) { return render_art(d, n); }
