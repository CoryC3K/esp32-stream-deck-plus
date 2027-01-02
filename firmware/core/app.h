// The deck itself: pages, keys, dials and the Home Assistant conversation.
// Knows nothing about USB, Wi-Fi or threads. Call everything from one thread.
#pragma once
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include "holiday.h"
#include "layout.h"
#include "proto.h"
#include "render.h"
#include "show.h"
#include "suggest.h"

struct cJSON;

// What the boot screen needs to know about the network.
struct Link {
  bool online = false, hotspot = false, ha_saved = false;
  std::string ssid, ha_host, url;
  std::string problem;                   // why Wi-Fi does not connect, "" = nothing known
};

// For the info screen, on top of what Link says.
struct Details {
  std::string ip, mac, built, restart;   // restart: why the board last started
  std::string hotspot, password, setup_url;   // of the setup hotspot
  int rssi = 0;                          // dBm, 0 = unknown
  uint32_t uptime = 0;                   // seconds
};

struct Entity {
  bool found = false;
  std::string state, name, unit;
  int brightness = -1;   // 0-255
  int percent = -1;      // fan speed, volume or cover position
  std::string action;    // what a thermostat is doing: heating, cooling, idle...
  float now = NAN, set = NAN, min = NAN, max = NAN, step = NAN;  // thermostat, in Home Assistant's unit
  bool color = false, white = false, dimmable = false;
  int coldest = 6500, warmest = 2000;    // kelvin
  bool has_rgb = false;  // false while off
  uint8_t rgb[3] = {};
  std::string mode;                      // which of the colours below is in use
  std::map<std::string, std::string> colors;   // attribute name: value as JSON
  std::vector<std::string> members;      // of a group
};

class App {
 public:
  struct Out {
    std::function<void(const std::string&)> send;         // to Home Assistant
    std::function<void(int key, Jpeg&&)> key;
    std::function<void(int x, int w, Jpeg&&)> strip;
    std::function<void(int percent)> brightness;
    std::function<void(const std::string&)> log;
    std::function<Details()> details;                    // asked for while the info screen is open
  };
  enum class Ha { Offline, Login, Ready, BadToken };

  explicit App(Out o);

  void set_version(const std::string& v) { version_ = v; }   // for the boot screen
  void set_token(const std::string& t) { token_ = t; }
  void set_layout(Layout l);
  void deck_attached(const proto::Model& m);  // redraw everything
  const proto::Model& model() const { return *model_; }
  void set_notice(const std::string& title, const std::string& detail);  // "" = none
  void set_link(Link l) { link_ = std::move(l); }                         // for the boot screen
  void ha_disconnected();
  void ha_restart() { ha_ = Ha::Offline; offline_since_ = 0; id_ = sub_ = sub_members_ = date_sub_ = 0; suggest_.lost(); }  // new address or token
  void ha_text(const char* json, size_t len);
  void input(const proto::Event& e, uint32_t now);
  int brightness() const { return brightness_; }   // of the deck, while it is in use
  void set_brightness(int percent);                // like its dial: until a restart or a saved layout
  bool screen_on() const { return !dark(); }
  void set_screen(bool on);                        // off: until someone touches the deck, or it is switched on again
  int page_index() const { return page_; }
  std::vector<std::string> page_names() const;     // each one different, in the layout's order
  int pages_rev() const { return pages_rev_; }     // counts changes of the above
  void set_page(int index);
  // Does timed work and draws at most one tile. True if there is more to draw.
  bool tick(uint32_t now);

  Ha ha() const { return ha_; }
  void suggest() { if (ha_ == Ha::Ready) suggest_.start(now_); }   // asks Home Assistant for lights to put on the keys
  const Suggester& suggestions() const { return suggest_; }
  std::string status_json() const;            // entity states for the editor

 private:
  // call: id of the command Home Assistant is still working on, 0 = none
  struct Turn { int value; uint32_t last, sent; bool dirty; int call; };
  struct Press { bool down = false, done = false; uint32_t at = 0; int view = 0; bool on_release = false; uint32_t again = 0; bool corner = false; };

  const Page& page() const { return overlay_.empty() ? layout_.pages[page_] : overlay_page_; }
  const Key& key_at(int i) const;             // as shown on this deck
  Entity* find(const std::string& id);
  void subscribe();
  int subscribe_to(const std::vector<std::string>& list);
  void subscribe_members();
  void note_look(const std::string& id);
  bool show_page() const { return page_ == 0 && overlay_.empty() && layout_.shows.hold >= 0; }
  void start_show(LightShow::Kind kind);
  // Holiday themes. Anything that matters on the deck comes first: a visitor leaves at the first touch.
  Theme theme() const { return layout_.theme == Theme::Auto ? season_ : layout_.theme; }
  void subscribe_date();
  void date_changed(const std::string& date);
  void plan_visit(uint32_t now);
  void end_visit();
  bool draw_visit(uint32_t now);              // true if there is more to draw
  void start_hunt(uint32_t now);
  bool draw_hunt(uint32_t now);
  Sprites on_key(int i) { return visit_.kind() == Visit::Eggs ? shown_[i] : Sprites(); }
  Sprites on_dial(int i) { return visit_.kind() == Visit::Bunny ? shown_[i] : Sprites(); }
  void apply(const std::string& id, const cJSON* attrs, bool full);
  void entity_changed(const std::string& id);
  void redraw();
  void open_page(size_t index);
  void open_overlay(const std::string& light);
  void press(int i, bool held, uint32_t now);
  bool has_page(const std::string& id);       // things with a page of their own, opened by holding their key
  void turn(const Dial& d, int clicks, uint32_t now, bool snap = false);   // by a dial or an adjust key
  void turn_hue(const std::string& id, int hue, uint32_t now);
  void turn_temp(const std::string& id, int kelvin, uint32_t now);
  void adjust(const Key& k, uint32_t now);
  bool wants_hold(const Key& k);
  void toggle(const std::string& id);
  int call(const std::string& action, const std::vector<std::string>& targets, const std::string& data = "");
  int dial_value(const std::string& id);      // as dialled, or else as reported
  int reported(const std::string& id);
  bool caught_up(const std::string& id, const Turn& t, uint32_t now);
  int hue_value(const std::string& id);       // as dialled, reported or last seen, 0-359
  int temp_value(const std::string& id);      // the same, in kelvin
  bool temp_caught_up(const std::string& id, const Turn& t, uint32_t now);
  void drop_colors(const std::string& id) { hues_.erase(id); temps_.erase(id); }
  bool hue_caught_up(const std::string& id, const Turn& t, uint32_t now);
  bool can_cycle(const Dial& d);              // a light that can do more than dim
  void cycle(int i);                          // brightness, whites, rainbow
  void push(const Dial& d);                   // a short push on a dial
  void push(const std::string& id);
  void mix_turn(int channel, int clicks, uint32_t now);
  void mix_send();
  void mix_drop() { mixed_ = mix_dirty_ = false; }
  int dial_send(const std::string& id, int value);
  void toast(const std::string& title, const std::string& detail, uint32_t ms);
  KeyLook look(const Key& k, int i);
  DialLook look(const Dial& d);
  // The Easter colours, laid over the normal looks. Not on a light's own page, where colours mean something.
  bool pastel() const { return theme() == Theme::Easter; }
  KeyLook dressed(int i);
  ClimateLook dressed_climate(int i);
  DialLook dressed_dial(int i);
  Theme dressed_in_ = Theme::None;
  DialLook named(int i);                      // the same, or the name of a mode that was just chosen
  ClimateLook climate_look(const Dial& d);
  bool running(const Dial& d);                // a thermostat that is heating or cooling right now
  void wake();
  bool dark() const { return asleep_ && !sleep_level(); }
  int sleep_level() const { return switched_off_ ? 0 : layout_.idle_brightness; }
  // Info screen: hold both upper corner keys. Works in every state, as it is for when something doesn't.
  bool is_corner(int key) const { return key == 0 || key == model_->cols - 1; }
  void corner(int key, bool down, uint32_t now);
  void open_info(uint32_t now);
  void close_info();
  void fill_info();
  bool draw_info(uint32_t now);
  bool boot(uint32_t now);                    // draws the boot screen, true if there is more to draw
  bool boot_keys(uint32_t now, int step, bool failed, float progress, const std::string& title, const std::string& detail);   // without a strip
  bool tick_keys(uint32_t now, const std::string& title, const std::string& detail);
  uint64_t all_keys() const { return (1ull << model_->keys()) - 1; }

  Out out_;
  const proto::Model* model_ = &proto::plus();
  std::string token_, version_;
  Layout layout_{};
  size_t page_ = 0;
  int view_ = 0;                              // counts page changes
  std::string overlay_;                       // light whose colour page is open
  Page overlay_page_;
  int mix_[3] = {};                           // red, green, blue as dialled in on the colour page
  bool mixed_ = false, mix_dirty_ = false;    // mixed_: show mix_ instead of what the light reports
  uint32_t mix_sent_ = 0;
  int mix_call_ = 0;                          // command still being worked on, 0 = none
  std::map<std::string, Entity> ents_;
  bool got_states_ = false;
  Ha ha_ = Ha::Offline;
  int id_ = 0, sub_ = 0;
  int sub_members_ = 0;                       // second subscription, for lamps inside the show's groups
  std::map<std::string, std::string> looks_;  // last colour of each lamp, which is not reported while it is off
  LightShow show_;
  int date_sub_ = 0;                          // third subscription, for today's date
  Theme season_ = Theme::None;                // the holiday that is near, as far as known
  Visit visit_;
  Random rnd_;
  int visits_ = 0;                            // since the theme was chosen
  uint32_t visit_at_ = 0;                     // when the next one may come
  uint32_t visit_frame_ = 0;                  // when its last picture was drawn
  size_t visit_bytes_ = 0;                    // how large that was
  Sprites shown_[proto::MAX_KEYS];            // by key or dial
  EggHunt hunt_;
  std::vector<EggHunt::Look> hunt_shown_;
  int basket_shown_ = -1;
  uint32_t hunt_at_ = 0, hunt_over_ = 0;     // hunt_over_: when one was played to the end, 0 = a while ago
  Suggester suggest_;
  Link link_;
  bool booting_ = true;                       // until the lights' states are known for the first time
  uint32_t boot_at_ = 0, boot_since_ = 0;     // last picture, start of the current step
  int boot_step_ = 0;
  unsigned boot_frame_ = 0;
  std::string boot_shown_;
  uint64_t dirty_ = 0;                        // bits 0-31 keys, 32-35 dials, 36 full strip or the Neo's screen
  std::string banner_;                        // message that covers the keys of a deck without a strip
  Message message_;
  Key home_;                                  // way back from a page that has none on this deck
  int last_key_ = 0, toast_key_ = 0;          // toasts take the place of the key that caused them
  uint32_t notice_at_ = 0, level_at_ = 0;     // level_at_: when an adjust key was last used
  Press press_[proto::MAX_KEYS];
  Press dial_press_[4];
  int named_ = -1;                            // dial that shows the name of its new mode
  uint32_t named_at_ = 0;
  std::map<std::string, Turn> turns_;
  std::map<std::string, Turn> hues_;          // the same for dials that turn through the colours
  std::map<std::string, Turn> temps_;         // and for dials that turn from warm to cool, in kelvin
  std::map<std::string, int> temp_last_;
  std::map<std::string, int> hue_last_;       // a lamp that is off reports no colour
  std::string notice_, notice_detail_, toast_, toast_detail_;
  uint32_t now_ = 0, toast_until_ = 0, last_input_ = 0, offline_since_ = 0;
  unsigned frame_ = 0;                        // thermostat animation
  uint32_t frame_at_ = 0;
  int corners_ = 0;                           // which of the two are down
  uint32_t corners_at_ = 0;                   // since when both are, 0 = they aren't
  bool info_ = false;                         // the info screen is open
  uint32_t info_at_ = 0;                      // last time it was filled in
  std::vector<InfoLook> info_tiles_;
  std::string info_title_, info_detail_;      // for the strip or the Neo's screen
  uint64_t info_dirty_ = 0;
  bool offline_shown_ = false, asleep_ = false;
  bool switched_off_ = false;                 // asleep because someone said so, not because nobody was there
  int pages_rev_ = 0;
  int brightness_ = 70;                       // as set now, may differ from the layout
};
