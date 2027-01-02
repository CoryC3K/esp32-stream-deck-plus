#include "app.h"
#include <algorithm>
#include <cJSON.h>
#include <cmath>
#include <cstdlib>
#include <tuple>

static constexpr uint32_t HOLD_MS = 700, SEND_EVERY = 100, ANSWER = 1000, SETTLE = 450, KEEP = 2000, KEEP_LIGHT = 8000, KEEP_CLIMATE = 20000, SETTLE_CLIMATE = 800, FRAME = 250, OFFLINE_GRACE = 4000;
static constexpr uint32_t INFO_HOLD = 2000, INFO_EVERY = 2000;
static constexpr int COLOR_STEP = 5;          // of 255, per click
static constexpr uint32_t NAME_MS = 1500;     // how long a dial shows the name of its new mode
static constexpr int TEMP_STEP = 50;          // kelvin per step
static constexpr int HUE_STEP = 2;            // degrees per step, so 6 at the usual step of 3
static constexpr uint32_t QUIET = 4000;       // no visitor until the deck was left alone for this long
static constexpr uint32_t VISIT_FRAME = 90;
static constexpr int USB_BYTES = 45;          // per ms that a visitor may use, of the 64 that fit through
static constexpr uint32_t HUNT_INTRO = 2600, HUNT_AFTER = 1500;   // after: a press for an egg that is gone must not switch anything
static constexpr uint32_t REPEAT_AFTER = 500, REPEAT = 200;   // an adjust key that is held down
static constexpr uint64_t DIAL0 = 1ull << proto::MAX_KEYS, ALL_DIALS = DIAL0 * 0xF, STRIP = DIAL0 << proto::DIALS;
static constexpr int HUES[] = {0, 30, 60, 120, 180, 240, 280, 320};   // steps of the Color key

// While a dial turns, commands go out as fast as Home Assistant finishes them, so slow lights
// don't build up a queue. The value in between is skipped, the last one never is.
static bool may_send(uint32_t now, uint32_t sent, int waiting) {
  return now - sent >= (waiting ? ANSWER : SEND_EVERY);
}
static std::string domain(const std::string& id) { return id.substr(0, id.find('.')); }
static bool any(const std::string& s, std::initializer_list<const char*> l) {
  return std::any_of(l.begin(), l.end(), [&](const char* x) { return s == x; });
}
static std::string quote(const std::string& s) {
  cJSON* j = cJSON_CreateString(s.c_str());
  char* p = cJSON_PrintUnformatted(j);
  std::string r = p ? p : "\"\"";
  cJSON_free(p);
  cJSON_Delete(j);
  return r;
}
static double number(const cJSON* a) { return cJSON_IsNumber(a) ? a->valuedouble : NAN; }
// Thermostats rarely say their step or unit. Nobody sets a room to more than 45 degrees Celsius.
static bool fahrenheit(const Entity& e) { return e.max > 45 || e.set > 45 || e.now > 45; }
static float climate_step(const Entity& e) { return e.step > 0 ? e.step : fahrenheit(e) ? 1 : 0.5f; }
static std::string degrees(const Entity& e, float v) {
  if (std::isnan(v)) return "";
  char b[24];
  const bool tenths = climate_step(e) < 1 && std::lround(v * 10) % 10;
  snprintf(b, sizeof b, tenths ? "%.1f°" : "%.0f°", v);
  return b;
}
static bool usable(const Entity* e) { return e && e->found && e->state != "unavailable" && e->state != "unknown"; }
static bool is_on(const std::string& dom, const Entity& e) {
  if (any(dom, {"scene", "script", "button", "input_button"})) return e.state == "on";
  return any(e.state, {"on", "open", "opening", "closing", "unlocked", "unlocking", "playing", "home", "cleaning",
                       "heat", "cool", "heat_cool", "auto", "fan_only", "dry", "triggered", "jammed"});
}

App::App(Out o) : out_(std::move(o)), show_({
    [this](const std::string& action, const LightShow::Lamps& lamps, const std::string& data) { return call(action, lamps, data); },
    [this](const std::string& lamp) {
      const Entity* e = find(lamp);
      return !usable(e) ? -1 : e->state == "on";
    }}), suggest_([this](const std::string& what) {
      out_.send("{\"id\":" + std::to_string(++id_) + "," + what + "}");
      return id_;
    }) {}

// ---------------------------------------------------------------- layout and drawing requests

void App::set_layout(Layout l) {
  const std::string old = layout_.pages.empty() ? "" : layout_.pages[page_].id;
  const auto names = page_names();
  layout_ = std::move(l);
  if (page_names() != names) pages_rev_++;
  home_ = {};
  home_.type = Key::Page;
  home_.page = layout_.pages[0].id;
  home_.label = "Back";
  home_.icon = "arrow-left";
  page_ = 0;
  for (size_t i = 0; i < layout_.pages.size(); i++)
    if (layout_.pages[i].id == old) page_ = i;
  overlay_.clear();
  mix_drop();
  turns_.clear();
  hues_.clear();
  temps_.clear();
  show_.stop();
  hunt_.end();
  visits_ = 0;
  visit_at_ = now_ + QUIET;
  brightness_ = layout_.brightness;
  asleep_ = switched_off_ = false;
  last_input_ = now_;
  out_.brightness(brightness_);
  if (ha_ == Ha::Ready) subscribe();
  redraw();
}
void App::deck_attached(const proto::Model& m) {
  corners_ = corners_at_ = 0;
  info_ = false;
  hunt_.end();
  if (&m != model_) {
    model_ = &m;
    overlay_.clear();                        // it was laid out for the other deck
    mix_drop();
  }
  for (auto& p : press_) p = {};
  for (auto& p : dial_press_) p = {};
  out_.brightness(asleep_ ? sleep_level() : brightness_);
  redraw();
}
void App::redraw() {
  end_visit();
  named_ = -1;
  view_++;
  boot_shown_.clear();
  banner_.clear();
  dirty_ = all_keys() | ALL_DIALS | STRIP;
}
void App::set_notice(const std::string& t, const std::string& d) {
  if (t == notice_ && d == notice_detail_) return;
  notice_ = t;
  notice_detail_ = d;
  notice_at_ = now_;
  dirty_ |= STRIP | ALL_DIALS;
}
void App::toast(const std::string& t, const std::string& d, uint32_t ms) {
  out_.log("message on the deck: " + t + (d.empty() ? "" : " (" + d + ")"));
  if (!model_->dials) {
    dirty_ |= 1ull << toast_key_ | 1ull << last_key_;
    toast_key_ = last_key_;
  }
  toast_ = t;
  toast_detail_ = d;
  toast_until_ = now_ + ms;
  dirty_ |= STRIP | ALL_DIALS;
}
void App::open_page(size_t i) {
  if (mix_dirty_) mix_send();                // the last clicks before leaving the colour page
  mix_drop();
  page_ = i;
  overlay_.clear();
  redraw();
}
void App::open_overlay(const std::string& light) {
  overlay_ = light;
  mix_drop();
  overlay_page_ = Page();
  const Entity* e = find(light);
  const std::string d = domain(light);
  const int last = model_->keys() - 1;       // for the way back
  int n = 0;
  auto add = [&](const char* label, int color, const std::string& data, const std::string& action = "light.turn_on", const char* icon = "") {
    if (n >= last) return;
    Key& k = overlay_page_.keys[n++];
    k.type = Key::Action;
    k.label = label;
    k.color = color;
    k.icon = icon;
    k.action = action;
    k.targets = {light};
    k.data = data;
  };
  auto special = [&](Key::Type t, const char* label, const char* icon, int step = 0) {
    Key& k = overlay_page_.keys[n++];
    k.type = t;
    k.label = label;
    k.icon = icon;
    k.entity = light;
    k.step = step;
  };
  auto level = [&](int percent) {
    static constexpr int gray[] = {0x1A1A1A, 0x808080, 0xF0F0F0};
    add((std::to_string(percent) + "%").c_str(), gray[percent / 50], "{\"brightness_pct\":" + std::to_string(percent) + "}");
  };
  if (model_->dials) {
    if (e->color) {
      add("Red", 0xC00000, R"({"rgb_color":[255,0,0]})");
      add("Green", 0x007A00, R"({"rgb_color":[0,255,0]})");
      add("Blue", 0x0030D0, R"({"rgb_color":[0,0,255]})");
    }
    if (e->white) {
      add("Warm", 0xFFB46B, R"({"color_temp_kelvin":2700})");
      add("Cool", 0xFFE4CE, R"({"color_temp_kelvin":5000})");
    }
    level(10);
    level(100);
  } else {                                   // no dials: keys turn it up and down
    special(Key::Adjust, d == "light" ? "Dimmer" : d == "climate" ? "Cooler" : d == "media_player" ? "Quieter" : "Less", "minus", -10);
    special(Key::Level, "", "");
    special(Key::Adjust, d == "light" ? "Brighter" : d == "climate" ? "Warmer" : d == "media_player" ? "Louder" : "More", "plus", 10);
    if (d == "light") {
      if (last - n >= 11) {                  // room for every color
        if (e->color)
          for (auto& [name, color, hue] : {std::tuple{"Red", 0xC00000, 0}, {"Orange", 0xC85A00, 30}, {"Green", 0x007A00, 120},
                                           {"Cyan", 0x007F8C, 180}, {"Blue", 0x0030D0, 240}, {"Purple", 0x7A1FC0, 280}})
            add(name, color, "{\"hs_color\":[" + std::to_string(hue) + ",100]}");
        if (e->white) {
          add("Warm", 0xFFB46B, R"({"color_temp_kelvin":2700})");
          add("Cool", 0xFFE4CE, R"({"color_temp_kelvin":5000})");
        }
      } else {                               // one key that goes through them
        if (e->color) special(Key::Color, "Color", "palette");
        if (e->white) special(Key::White, "White", "thermometer");
      }
      const int room = last - n;
      if (room > 1) level(10);
      if (room > 2) level(50);
      if (room > 0) level(100);
    } else if (d == "cover") {
      add("Open", 0x2A2A2A, "", "cover.open_cover", "arrow-up-bold");
      add("Close", 0x2A2A2A, "", "cover.close_cover", "arrow-down-bold");
    } else if (d == "media_player") {
      add("Previous", 0x2A2A2A, "", "media_player.media_previous_track", "skip-previous");
      add("Next", 0x2A2A2A, "", "media_player.media_next_track", "skip-next");
    }
  }
  Key& back = overlay_page_.keys[last];
  back.type = Key::Back;
  back.label = "Back";
  back.icon = "arrow-left";
  if (model_->dials) overlay_page_.dials[0] = {light, "Brightness", 3};
  if (model_->dials && e->color) {
    const char* names[] = {"Red", "Green", "Blue"};
    for (int c = 0; c < 3; c++) overlay_page_.dials[c + 1] = {light, names[c], COLOR_STEP, c};
    if (e->white && e->coldest > e->warmest) {   // whites next to the colors, brightness has keys
      overlay_page_.dials[0].label = "Color temp";
      overlay_page_.dials[0].temp = true;
    }
  }
  redraw();
}

// ---------------------------------------------------------------- Home Assistant

Entity* App::find(const std::string& id) {
  auto i = ents_.find(id);
  return i == ents_.end() ? nullptr : &i->second;
}
void App::ha_disconnected() {
  if (ha_ == Ha::BadToken) return;
  if (ha_ == Ha::Ready || !offline_since_) offline_since_ = now_ ? now_ : 1;
  ha_ = Ha::Offline;
  id_ = sub_ = sub_members_ = date_sub_ = 0;
  suggest_.lost();
}
void App::subscribe() {
  for (int* s : {&sub_, &sub_members_, &date_sub_})
    if (*s) {
      out_.send("{\"id\":" + std::to_string(++id_) + ",\"type\":\"unsubscribe_events\",\"subscription\":" + std::to_string(*s) + "}");
      *s = 0;
    }
  ents_.clear();
  got_states_ = false;
  if (layout_.theme == Theme::Auto) subscribe_date();
  auto list = layout_entities(layout_);
  if (list.empty()) return;   // an empty list would subscribe to everything
  sub_ = subscribe_to(list);
}
int App::subscribe_to(const std::vector<std::string>& list) {
  std::string ids;
  for (auto& e : list) {
    ents_[e];
    ids += (ids.empty() ? "" : ",") + quote(e);
  }
  out_.send("{\"id\":" + std::to_string(++id_) + ",\"type\":\"subscribe_entities\",\"entity_ids\":[" + ids + "]}");
  return id_;
}
void App::subscribe_members() {
  std::vector<std::string> more;
  for (auto& g : layout_.shows.groups)
    if (const Entity* e = find(g))
      for (auto& m : e->members) if (!ents_.count(m) && std::find(more.begin(), more.end(), m) == more.end()) more.push_back(m);
  if (!more.empty() && !sub_members_) sub_members_ = subscribe_to(more);
}
void App::ha_text(const char* json, size_t len) {
  cJSON* r = cJSON_ParseWithLength(json, len);
  if (!r) { out_.log("unreadable message from Home Assistant"); return; }
  const cJSON* t = cJSON_GetObjectItemCaseSensitive(r, "type");
  const std::string type = cJSON_IsString(t) ? t->valuestring : "";
  const cJSON* id = cJSON_GetObjectItemCaseSensitive(r, "id");
  if (type == "auth_required") {
    ha_ = Ha::Login;
    out_.send("{\"type\":\"auth\",\"access_token\":" + quote(token_) + "}");
  } else if (type == "auth_ok") {
    ha_ = Ha::Ready;
    offline_since_ = 0;
    id_ = sub_ = sub_members_ = date_sub_ = 0;
    if (offline_shown_) { offline_shown_ = false; dirty_ |= STRIP | ALL_DIALS; }
    subscribe();
  } else if (type == "auth_invalid") {
    ha_ = Ha::BadToken;
    out_.log("Home Assistant rejected the access token");
  } else if (type == "result") {
    if (cJSON_IsNumber(id)) {                // a finished command makes room for the dial's next one
      if (id->valueint == mix_call_) mix_call_ = 0;
      show_.answered(id->valueint);
      for (auto* m : {&turns_, &hues_, &temps_}) for (auto& [_, t] : *m) if (id->valueint == t.call) t.call = 0;
    }
    const bool failed = cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(r, "success"));
    if (cJSON_IsNumber(id) && suggest_.result(id->valueint, !failed, cJSON_GetObjectItemCaseSensitive(r, "result"))) {
      // Not something the person did, so no message if it failed.
    } else if (failed && cJSON_IsNumber(id) && id->valueint && id->valueint == date_sub_) {
      out_.log("Home Assistant does not say what day it is, so no holiday theme");
    } else if (failed) {
      const cJSON* m = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "error"), "message");
      const std::string msg = cJSON_IsString(m) ? m->valuestring : "unknown error";
      out_.log("Home Assistant refused a command: " + msg);
      toast("That didn't work", msg, 4000);
    }
  } else if (type == "event" && cJSON_IsNumber(id) && suggest_.event(id->valueint, cJSON_GetObjectItemCaseSensitive(r, "event"))) {
  } else if (type == "event" && cJSON_IsNumber(id) && id->valueint && id->valueint == date_sub_) {
    const cJSON* d = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "event"), "result");
    if (cJSON_IsString(d)) date_changed(d->valuestring);
  } else if (type == "event" && cJSON_IsNumber(id) && id->valueint && (id->valueint == sub_ || id->valueint == sub_members_)) {
    const cJSON* ev = cJSON_GetObjectItemCaseSensitive(r, "event");
    const cJSON* c;
    auto state = [&](const cJSON* o, Entity& e) {
      const cJSON* s = cJSON_GetObjectItemCaseSensitive(o, "s");
      if (cJSON_IsString(s)) e.state = s->valuestring;
    };
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(ev, "a")) {
      Entity& e = ents_[c->string];
      e = {};
      e.found = true;
      state(c, e);
      apply(c->string, cJSON_GetObjectItemCaseSensitive(c, "a"), true);
      entity_changed(c->string);
    }
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(ev, "c")) {
      Entity* e = find(c->string);
      if (!e) continue;
      const cJSON* plus = cJSON_GetObjectItemCaseSensitive(c, "+");
      const cJSON* gone;
      state(plus, *e);
      apply(c->string, cJSON_GetObjectItemCaseSensitive(plus, "a"), false);
      cJSON_ArrayForEach(gone, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(c, "-"), "a")) {
        if (!cJSON_IsString(gone)) continue;
        std::string g = gone->valuestring;
        if (g == "brightness") e->brightness = -1;
        if (g == "rgb_color") e->has_rgb = false;
        e->colors.erase(g);
        if (g == "hvac_action") e->action.clear();
        if (g == "temperature") e->set = NAN;
        if (g == "current_temperature") e->now = NAN;
        if (any(g, {"percentage", "volume_level", "current_position"})) e->percent = -1;
      }
      entity_changed(c->string);
    }
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(ev, "r"))
      if (cJSON_IsString(c)) {
        ents_[c->valuestring] = {};
        entity_changed(c->valuestring);
      }
    if (!got_states_) {
      got_states_ = true;
      dirty_ |= all_keys() | ALL_DIALS;       // anything not listed does not exist
      subscribe_members();
    }
  }
  cJSON_Delete(r);
}
void App::apply(const std::string& id, const cJSON* attrs, bool) {
  Entity& e = ents_[id];
  const cJSON* a;
  cJSON_ArrayForEach(a, attrs) {
    const std::string k = a->string;
    if (any(k, {"color_temp_kelvin", "hs_color", "rgb_color", "xy_color", "rgbw_color", "rgbww_color"})) {
      char* v = cJSON_IsNull(a) ? nullptr : cJSON_PrintUnformatted(a);
      if (v) e.colors[k] = v;
      else e.colors.erase(k);
      cJSON_free(v);
    }
    if (k == "hs_color" && cJSON_GetArraySize(a) == 2 && cJSON_IsNumber(cJSON_GetArrayItem(a, 0)))
      hue_last_[id] = (int)std::lround(cJSON_GetArrayItem(a, 0)->valuedouble) % 360;
    if (k == "color_temp_kelvin" && cJSON_IsNumber(a) && a->valueint > 0) temp_last_[id] = a->valueint;
    if (k == "min_color_temp_kelvin" && cJSON_IsNumber(a) && a->valueint > 0) e.warmest = a->valueint;
    if (k == "max_color_temp_kelvin" && cJSON_IsNumber(a) && a->valueint > 0) e.coldest = a->valueint;
    if (k == "color_mode") e.mode = cJSON_IsString(a) ? a->valuestring : "";
    else if (k == "entity_id" && cJSON_IsArray(a)) {
      e.members.clear();
      const cJSON* m;
      cJSON_ArrayForEach(m, a) if (cJSON_IsString(m)) e.members.push_back(m->valuestring);
    } else if (k == "friendly_name" && cJSON_IsString(a)) e.name = a->valuestring;
    else if (k == "unit_of_measurement" && cJSON_IsString(a)) e.unit = a->valuestring;
    else if (k == "hvac_action") e.action = cJSON_IsString(a) ? a->valuestring : "";
    else if (k == "current_temperature") e.now = number(a);
    else if (k == "temperature") e.set = number(a);
    else if (k == "min_temp") e.min = number(a);
    else if (k == "max_temp") e.max = number(a);
    else if (k == "target_temp_step") e.step = number(a);
    else if (k == "brightness") e.brightness = cJSON_IsNumber(a) ? a->valueint : -1;
    else if (k == "percentage" || k == "current_position") e.percent = cJSON_IsNumber(a) ? a->valueint : -1;
    else if (k == "volume_level") e.percent = cJSON_IsNumber(a) ? (int)std::lround(a->valuedouble * 100) : -1;
    else if (k == "rgb_color") {
      e.has_rgb = cJSON_GetArraySize(a) == 3;
      for (int c = 0; e.has_rgb && c < 3; c++) e.rgb[c] = std::clamp(cJSON_GetArrayItem(a, c)->valueint, 0, 255);
    } else if (k == "supported_color_modes") {
      e.color = e.white = e.dimmable = false;
      const cJSON* m;
      cJSON_ArrayForEach(m, a) {
        if (!cJSON_IsString(m)) continue;
        const std::string s = m->valuestring;
        if (any(s, {"hs", "rgb", "rgbw", "rgbww", "xy"})) e.color = true;
        if (any(s, {"color_temp", "rgbww"})) e.white = true;
        if (s != "onoff") e.dimmable = true;
      }
    }
  }
}
void App::entity_changed(const std::string& id) {
  note_look(id);
  for (int i = 0; i < model_->keys(); i++) if (key_at(i).entity == id) dirty_ |= 1ull << i;
  for (int i = 0; i < 4; i++) if (page().dials[i].entity == id) dirty_ |= DIAL0 << i;
}
int App::call(const std::string& action, const std::vector<std::string>& targets, const std::string& data) {
  if (ha_ != Ha::Ready) {
    out_.log("not sent, no connection: " + action + (targets.empty() ? "" : " " + targets[0]));
    toast("Not connected to Home Assistant", "Nothing was sent", 2500);
    return 0;
  }
  size_t dot = action.find('.');
  std::string m = "{\"id\":" + std::to_string(++id_) + ",\"type\":\"call_service\",\"domain\":" + quote(action.substr(0, dot)) +
                  ",\"service\":" + quote(action.substr(dot + 1));
  if (!data.empty()) m += ",\"service_data\":" + data;
  if (!targets.empty()) {
    m += ",\"target\":{\"entity_id\":[";
    for (size_t i = 0; i < targets.size(); i++) m += (i ? "," : "") + quote(targets[i]);
    m += "]}";
  }
  out_.send(m + "}");
  return id_;
}
void App::toggle(const std::string& id) {
  drop_colors(id);                           // a late colour would switch the light back on
  const std::string d = domain(id);
  const Entity* e = find(id);
  if (any(d, {"sensor", "binary_sensor", "weather", "person", "device_tracker", "sun", "zone"})) return;
  if (any(d, {"scene", "script"})) call(d + ".turn_on", {id});
  else if (any(d, {"button", "input_button"})) call(d + ".press", {id});
  else if (d == "cover") call("cover.toggle", {id});
  else if (d == "media_player") call("media_player.media_play_pause", {id});
  else if (d == "lock") {                    // never guess what a lock is doing
    if (e && e->state == "locked") call("lock.unlock", {id});
    else if (e && e->state == "unlocked") call("lock.lock", {id});
  } else if (d == "vacuum") call(e && e->state == "cleaning" ? "vacuum.return_to_base" : "vacuum.start", {id});
  else call("homeassistant.toggle", {id});
}

// ---------------------------------------------------------------- light shows

void App::note_look(const std::string& id) {
  const Entity* e = find(id);
  if (show_.unfinished() || !e || !e->color || e->state != "on") return;   // not the show's own colours
  const std::string own = e->mode == "color_temp" ? "color_temp_kelvin" : e->mode + "_color";
  // Some lamps don't say which mode they are in, or leave out its value.
  for (const std::string& name : {own, std::string("color_temp_kelvin"), std::string("hs_color"), std::string("rgb_color"), std::string("xy_color")}) {
    auto c = e->colors.find(name);
    if (c == e->colors.end()) continue;
    looks_[id] = "{\"" + name + "\":" + c->second + (e->brightness > 0 ? ",\"brightness\":" + std::to_string(e->brightness) : "") + "}";
    return;
  }
}
void App::start_show(LightShow::Kind kind) {
  std::map<std::string, LightShow::Before> lamps;
  auto add = [&](const std::string& id) {
    const Entity* e = find(id);
    if (!usable(e) || !e->color || !any(e->state, {"on", "off"})) {
      out_.log("light show without " + id + (!e || !e->found ? ": not found" : !usable(e) ? ": " + e->state : ": it has no colors"));
      return;
    }
    auto l = looks_.find(id);
    lamps[id] = {e->state == "off", l == looks_.end() ? R"({"color_temp_kelvin":2700})" : l->second};
  };
  for (auto& g : layout_.shows.groups) if (const Entity* e = find(g)) for (auto& m : e->members) add(m);
  for (auto& l : layout_.shows.lights) add(l);
  show_.start(kind, std::move(lamps), now_);
}

// ---------------------------------------------------------------- holiday themes

// Home Assistant knows the date where it is, so the deck needs no clock and no time server. It answers now and after every midnight.
void App::subscribe_date() {
  date_sub_ = ++id_;
  out_.send("{\"id\":" + std::to_string(date_sub_) + R"(,"type":"render_template","template":"day {{ now().strftime('%Y-%m-%d') }}"})");
}
void App::date_changed(const std::string& s) {
  int y, m, d;
  if (sscanf(s.c_str(), "day %d-%d-%d", &y, &m, &d) != 3 || y < 2000 || y > 9999 || m < 1 || m > 12 || d < 1 || d > 31) return;
  const Theme was = season_;
  season_ = theme_on(y, m, d);
  if (season_ != was) { visits_ = 0; visit_at_ = now_ + QUIET; }
}
// The first two come soon, so that someone who just chose a theme sees what it does.
void App::plan_visit(uint32_t now) {
  visits_++;
  visit_at_ = now + (visits_ < 2 ? 8000 : rnd_(6 * 60, 18 * 60) * 1000);
}
void App::end_visit() {
  if (visit_.kind() == Visit::None) return;
  const int first = visit_.kind() == Visit::Bunny ? proto::MAX_KEYS : 0;
  for (int i = 0; i < proto::MAX_KEYS; i++)
    if (!shown_[i].empty()) {
      shown_[i].clear();
      dirty_ |= 1ull << (first + i);
    }
  visit_.end();
  plan_visit(now_);
}
bool App::draw_visit(uint32_t now) {
  if (visit_.kind() == Visit::None) {
    // Pictures for the older decks are ten times as large, too much to move anything.
    if (theme() == Theme::None || model_->bmp() || (int32_t)(now - visit_at_) < 0 || now - last_input_ < QUIET || dark() || ha_ != Ha::Ready || show_.running()) return false;
    rnd_.seed(now);
    visit_.start(model_->dials && visits_ % 2 == 0 ? Visit::Bunny : Visit::Eggs, *model_, now, rnd_);
    visit_frame_ = now - VISIT_FRAME;
    visit_bytes_ = 0;
  }
  // No faster than USB can carry it, so a key or dial that changes never has to queue behind a visitor.
  if (now - visit_frame_ < std::max<uint32_t>(VISIT_FRAME, visit_bytes_ / USB_BYTES)) return false;
  if (visit_.over(now)) { end_visit(); return dirty_; }
  visit_frame_ = now;
  visit_bytes_ = 0;
  const bool bunny = visit_.kind() == Visit::Bunny;
  for (int i = 0; i < (bunny ? model_->dials : model_->keys()); i++) {
    Sprites s = bunny ? visit_.on_dial(i, now) : visit_.on_key(i, now);
    if (s == shown_[i]) continue;
    shown_[i] = std::move(s);
    dirty_ |= (bunny ? DIAL0 : 1ull) << i;
  }
  return dirty_;
}

void App::start_hunt(uint32_t now) {
  end_visit();
  rnd_.seed(now);
  hunt_.start(model_->keys(), now, model_->dials ? HUNT_INTRO : 1200, rnd_);
  hunt_shown_.assign(model_->keys(), {EggHunt::Nothing, -1});
  basket_shown_ = -1;
  hunt_at_ = now;
}
bool App::draw_hunt(uint32_t now) {
  hunt_.tick(now);
  if (hunt_.finished()) {
    const int n = hunt_.found();
    hunt_.end();
    hunt_over_ = now | 1;
    redraw();
    toast(n ? "You found " + std::to_string(n) + " of " + std::to_string(EggHunt::EGGS) + " eggs!" : "The bunny kept all the eggs",
          !n ? "" : n == EggHunt::EGGS ? "Every single one. Happy Easter!" : "Happy Easter!", 6000);
    if (n && ha_ == Ha::Ready) start_show(LightShow::Kind::Pastel);
    return true;
  }
  // Keys first, as an egg doesn't wait.
  for (int i = 0; i < model_->keys(); i++)
    if (const auto l = hunt_.at(i); !(l == hunt_shown_[i])) {
      hunt_shown_[i] = l;
      out_.key(i, render_hunt(l, *model_));
      return true;
    }
  if (!model_->dials) return false;
  if (now - hunt_at_ < HUNT_INTRO - 400) {
    if (basket_shown_ == -1) out_.strip(0, 800, render_notice("Egg hunt!", "Press the eggs before they hide"));
    basket_shown_ = -2;
    return false;
  }
  // The basket: three eggs above every dial. After the message all four parts are new, later only the one with the new egg.
  static constexpr int EACH = EggHunt::EGGS / proto::DIALS;
  const int next = basket_shown_ < 0 ? -2 - basket_shown_ : basket_shown_ < hunt_.found() ? basket_shown_ / EACH : -1;
  if (next < 0) return false;
  int styles[EACH];
  for (int i = 0; i < EACH; i++) styles[i] = hunt_.basket(next * EACH + i);
  out_.strip(next * 200, 200, render_basket(styles, EACH));
  if (basket_shown_ >= 0) basket_shown_++;
  else if (--basket_shown_ == -2 - proto::DIALS) basket_shown_ = 0;
  return true;
}

// ---------------------------------------------------------------- input

void App::wake() {
  asleep_ = switched_off_ = false;
  out_.brightness(brightness_);
}
const Key& App::key_at(int i) const {
  // Without a strip to swipe, and with the page's own way back on a key this deck doesn't have.
  if (i == model_->keys() - 1 && page_ && overlay_.empty() && !model_->dials && !model_->touch) {
    const auto& keys = page().keys;
    if (std::none_of(keys.begin(), keys.begin() + model_->keys(), [](const Key& k) { return k.type == Key::Page; })) return home_;
  }
  return page().keys[i];
}
bool App::has_page(const std::string& id) {
  const Entity* e = find(id);
  const std::string d = domain(id);
  if (!usable(e) || !overlay_.empty()) return false;
  if (d == "light") return e->dimmable;
  return !model_->dials && (d == "climate" || (any(d, {"media_player", "fan", "cover"}) && e->percent >= 0));
}
bool App::wants_hold(const Key& k) {
  if (k.hold) return true;
  return k.type == Key::Entity && has_page(k.entity) && domain(k.entity) != "climate";
}
void App::press(int i, bool held, uint32_t now) {
  const Key k = key_at(i);                   // a copy: the page may change below
  switch (k.type) {
    case Key::Empty: return;
    case Key::Adjust: adjust(k, now); return;
    case Key::Level: push(k.entity); return;
    case Key::Color: {
      const int was = hue_value(k.entity);
      const int* next = std::upper_bound(std::begin(HUES), std::end(HUES), was);
      const Entity* e = find(k.entity);
      const bool colored = hues_.count(k.entity) || (!temps_.count(k.entity) && usable(e) && e->state == "on" && e->mode != "color_temp");
      turn_hue(k.entity, !colored || next == std::end(HUES) ? HUES[0] : *next, now);
      return;
    }
    case Key::White: {
      const Entity* e = find(k.entity);
      if (!usable(e)) return;
      const int was = temp_value(k.entity);
      const bool white = temps_.count(k.entity) || (!hues_.count(k.entity) && e->state == "on" && e->mode == "color_temp");
      int next = 2700;                         // warm, neutral, cool and around again
      if (white) for (int t : {6000, 4000}) if (was < t - 200 && std::min(t, e->coldest) > was + 200) next = t;
      turn_temp(k.entity, std::clamp(next, e->warmest, std::max(e->warmest, e->coldest)), now);
      return;
    }
    case Key::Back: open_page(page_); return;
    case Key::Page:
      for (size_t p = 0; p < layout_.pages.size(); p++)
        if (layout_.pages[p].id == k.page) { open_page(p); return; }
      return;
    case Key::Action:
    case Key::Entity:
      if (k.hold && !held) {
        toast("Hold the key to use it", "", 2000);
        return;
      }
      if (!overlay_.empty()) { mix_drop(); drop_colors(overlay_); turns_.erase(overlay_); }   // a preset replaces what was dialled in
      if (k.type == Key::Action) call(k.action, k.targets, k.data);
      else if ((held && !k.hold) || (domain(k.entity) == "climate" && has_page(k.entity))) open_overlay(k.entity);
      else toggle(k.entity);
  }
}
void App::input(const proto::Event& e, uint32_t now) {
  using E = proto::Event;
  now_ = now;
  last_input_ = now;
  if (layout_.pages.empty() || (e.type <= E::KeyUp && e.index >= model_->keys())) return;
  if (e.type <= E::KeyUp && is_corner(e.index)) corner(e.index, e.type == E::KeyDown, now);
  if (asleep_) {
    const bool was_dark = dark();
    wake();
    if (was_dark) return;                        // the first touch only lights the deck
  }
  if (e.type == E::KeyDown) last_key_ = e.index;
  if (info_) {                               // anything closes it, and does nothing else
    if (e.type != E::KeyUp && e.type != E::DialUp) close_info();
    if (e.type == E::KeyDown) press_[e.index] = {true, true, now, view_};
    else if (e.type == E::KeyUp) press_[e.index] = {};
    return;
  }
  if (!banner_.empty()) {                    // a message covers the keys
    if (e.type == E::KeyDown) press_[e.index] = {true, true, now, view_};
    else if (e.type == E::KeyUp) press_[e.index] = {};
    return;
  }
  if (hunt_.running()) {                     // keys catch eggs, anything else ends it
    if (e.type == E::KeyDown) {
      press_[e.index] = {true, true, now, view_};
      hunt_.press(e.index, now);
    } else if (e.type == E::KeyUp) press_[e.index] = {};
    else if (e.type != E::DialUp) { hunt_.end(); redraw(); }
    return;
  }
  if (hunt_over_ && (int32_t)(now - hunt_over_) >= (int32_t)HUNT_AFTER) hunt_over_ = 0;
  if (hunt_over_ && e.type == E::KeyDown) { press_[e.index] = {true, true, now, view_}; return; }
  if (e.type == E::Tap && visit_.hit(e.x, now)) { start_hunt(now); return; }   // caught the bunny
  end_visit();
  if (booting_) {                            // nothing works yet, and the screen says why
    if (e.type == E::KeyUp) press_[e.index] = {};
    else if (e.type == E::KeyDown) press_[e.index] = {true, true, now, view_};
    if (e.type != E::KeyUp && e.type != E::DialUp) out_.log("a key or dial was used during startup, ignored");
    return;
  }
  if (show_.running() && e.type != E::KeyUp && e.type != E::DialUp) {
    show_.stop();                            // any key or dial, which then does nothing else
    if (e.type == E::KeyDown) press_[e.index] = {true, true, now, view_};
    return;
  }
  switch (e.type) {
    case E::KeyDown: {
      Press& p = press_[e.index];
      p = {true, false, now, view_};
      if (show_page()) {
        const Shows& s = layout_.shows;
        if (e.index == s.hold && !corners_at_) {   // acts when released, as it may become part of a combination
          p.on_release = true;
          break;
        }
        if ((e.index == s.colors || e.index == s.storm || e.index == s.eggs) && press_[s.hold].down && press_[s.hold].view == view_) {
          p.done = press_[s.hold].done = true;
          corners_at_ = 0;
          if (e.index == s.eggs) start_hunt(now);
          else start_show(e.index == s.storm ? LightShow::Kind::Storm : LightShow::Kind::Colors);
          break;
        }
      }
      if (corners_at_ && is_corner(e.index)) {
        p.done = true;                       // the second one of the two
      } else if (!wants_hold(key_at(e.index))) {
        // A corner key waits until it is released, as the other corner may follow.
        if (is_corner(e.index)) { p.corner = true; break; }
        p.done = true;
        p.again = now + REPEAT_AFTER;
        press(e.index, false, now);
      }
      break;
    }
    case E::KeyUp: {
      Press& p = press_[e.index];
      if (p.down && !p.done && p.view == view_) press(e.index, !p.corner && now - p.at >= HOLD_MS, now);
      p = {};
      break;
    }
    case E::DialTurn: {
      const Dial& d = page().dials[e.index];
      if (d.entity.empty()) break;
      if (dial_press_[e.index].down) break;  // a slip while pushing
      if (named_ == e.index) { named_ = -1; dirty_ |= DIAL0 << e.index; }
      turn(d, e.value, now);
      break;
    }
    case E::DialDown: {
      // Lights with colours act on release, because holding the dial changes what it does.
      if (can_cycle(page().dials[e.index])) dial_press_[e.index] = {true, false, now, view_};
      else push(page().dials[e.index]);
      break;
    }
    case E::DialUp: {
      Press& p = dial_press_[e.index];
      if (p.down && !p.done && p.view == view_) {
        if (now - p.at >= HOLD_MS) cycle(e.index);
        else push(page().dials[e.index]);
      }
      p = {};
      break;
    }
    case E::Tap:
    case E::LongTap: {
      const std::string id = page().dials[e.index].entity;
      if (domain(id) != "light") break;
      turns_.erase(id);
      drop_colors(id);
      mix_dirty_ = false;
      if (e.type == E::Tap) call("light.turn_off", {id});
      else call("light.turn_on", {id}, R"({"brightness_pct":100})");
      break;
    }
    case E::Swipe: {
      if (std::abs(e.x2 - e.x) < 60) break;
      const size_t n = layout_.pages.size();
      open_page(!overlay_.empty() ? page_ : e.x2 < e.x ? (page_ + 1) % n : (page_ + n - 1) % n);
      break;
    }
  }
}

void App::adjust(const Key& k, uint32_t now) {
  Dial d;
  d.entity = k.entity;
  d.step = std::abs(k.step);
  level_at_ = now | 1;
  turn(d, k.step < 0 ? -1 : 1, now, true);
}
void App::turn_temp(const std::string& id, int kelvin, uint32_t now) {
  hues_.erase(id);
  if (id == overlay_) mix_drop();            // it replaces the color that was mixed
  auto h = temps_.find(id);
  temps_[id] = {kelvin, now, h == temps_.end() ? now - SEND_EVERY : h->second.sent, true, h == temps_.end() ? 0 : h->second.call};
  entity_changed(id);
}
void App::turn_hue(const std::string& id, int hue, uint32_t now) {
  temps_.erase(id);
  auto h = hues_.find(id);
  hues_[id] = {hue, now, h == hues_.end() ? now - SEND_EVERY : h->second.sent, true, h == hues_.end() ? 0 : h->second.call};
  entity_changed(id);
}
void App::set_screen(bool on) {
  if (on == screen_on()) return;
  if (on) {
    last_input_ = now_;                      // or it could go dark again right away
    wake();
  } else {
    asleep_ = switched_off_ = true;
    out_.brightness(0);
  }
}
std::vector<std::string> App::page_names() const {
  std::vector<std::string> all;
  for (const Page& p : layout_.pages) {
    const std::string name = p.name.empty() ? p.id : p.name;
    std::string s = name;
    for (int n = 2; std::find(all.begin(), all.end(), s) != all.end(); n++) s = name + " (" + std::to_string(n) + ")";
    all.push_back(s);
  }
  return all;
}
void App::set_page(int i) {
  if (i >= 0 && i < (int)layout_.pages.size() && ((size_t)i != page_ || !overlay_.empty())) open_page(i);
}
void App::set_brightness(int percent) {
  brightness_ = std::clamp(percent, 5, 100);
  if (!asleep_) out_.brightness(brightness_);
  entity_changed(DECK_BRIGHTNESS);
}
void App::turn(const Dial& d, int clicks, uint32_t now, bool snap) {
  if (d.entity == DECK_BRIGHTNESS) {
    set_brightness(brightness_ + clicks * d.step);
    return;
  }
  if (!usable(find(d.entity)) || ha_ != Ha::Ready) return;
  if (d.channel >= 0) {
    mix_turn(d.channel, clicks, now);
    for (int i = 0; i < 4; i++) if (page().dials[i].channel == d.channel) dirty_ |= DIAL0 << i;
    return;
  }
  if (d.temp) {
    const Entity& l = *find(d.entity);
    if (!l.white || l.coldest <= l.warmest) return;
    const int was = temp_value(d.entity), to = std::clamp(was + clicks * d.step * TEMP_STEP, l.warmest, l.coldest);
    // At either end there is nothing to send, unless the lamp shows a colour or is off.
    if (to == was && l.state == "on" && (l.mode == "color_temp" || temps_.count(d.entity))) return;
    turn_temp(d.entity, to, now);
    return;
  }
  if (d.hue) {
    if (find(d.entity)->color) turn_hue(d.entity, ((hue_value(d.entity) + clicks * d.step * HUE_STEP) % 360 + 360) % 360, now);   // round and round
    return;
  }
  const int v = dial_value(d.entity);
  if (v < 0) return;
  if (domain(d.entity) == "climate") {
    const Entity& t = *find(d.entity);
    const float step = climate_step(t);
    float to = (std::round(v / 10.f / step) + clicks) * step;
    if (!std::isnan(t.min)) to = std::max(to, t.min);
    if (!std::isnan(t.max)) to = std::min(to, t.max);
    const int tenths = std::lround(to * 10);
    if (tenths == v) return;
    turns_[d.entity] = {tenths, now, 0, true, 0};
    entity_changed(d.entity);
    return;
  }
  // Keys go to round numbers: 1, 10, 20 rather than 1, 11, 21.
  const int to = !snap ? v + clicks * d.step : clicks > 0 ? (v / d.step + 1) * d.step : (v + d.step - 1) / d.step * d.step - d.step;
  int next = std::clamp(to, 0, 100);
  if (next == 0 && v > 1) next = 1;
  if (domain(d.entity) == "light") {
    // Turning never switches a light off, only a push does. Turning down leaves an off light off.
    next = std::max(next, 1);
    if (next == v || (v == 0 && clicks < 0)) return;
  }
  auto it = turns_.find(d.entity);
  const uint32_t sent = it == turns_.end() ? now - SEND_EVERY : it->second.sent;
  const int waiting = it == turns_.end() ? 0 : it->second.call;
  turns_[d.entity] = {next, now, sent, true, waiting};
  entity_changed(d.entity);
}

bool App::can_cycle(const Dial& d) {
  if (!overlay_.empty() || domain(d.entity) != "light") return false;
  const Entity* e = find(d.entity);
  return usable(e) && (e->color || e->white);
}
void App::cycle(int i) {
  Dial& d = layout_.pages[page_].dials[i];   // until the next restart or saved layout
  const Entity* e = find(d.entity);
  const int now = d.hue ? 2 : d.temp ? 1 : 0;
  int next = now;
  do next = (next + 1) % 3; while ((next == 1 && !e->white) || (next == 2 && !e->color));
  d.temp = next == 1;
  d.hue = next == 2;
  named_ = i;
  named_at_ = now_;
  dirty_ |= DIAL0 << i;
}
void App::push(const Dial& d) { push(d.push.empty() ? d.entity : d.push); }
void App::push(const std::string& id) {
  if (id.empty() || id == DECK_BRIGHTNESS) return;
  if (domain(id) == "climate") return;       // a bumped knob must not switch the heat off
  turns_.erase(id);
  mix_dirty_ = false;                        // a late colour would switch the light back on
  if (domain(id) == "cover") call("cover.stop_cover", {id});
  else toggle(id);
}
int App::dial_value(const std::string& id) {
  auto t = turns_.find(id);
  if (t != turns_.end()) return t->second.value;   // tick() drops it when the entity has caught up
  return reported(id);
}
int App::reported(const std::string& id) {
  const Entity* e = find(id);
  if (!usable(e)) return -1;
  const std::string d = domain(id);
  if (d == "light") {
    if (e->state != "on") return 0;
    return e->brightness < 0 ? 100 : std::max(1, (int)std::lround(e->brightness / 2.55f));
  }
  if (d == "climate") return e->state == "off" || std::isnan(e->set) ? -1 : (int)std::lround(e->set * 10);   // tenths
  if (d == "fan") return e->state == "on" ? std::max(0, e->percent) : 0;
  if (d == "media_player" || d == "cover") return e->percent;
  return -1;
}
int App::temp_value(const std::string& id) {
  auto t = temps_.find(id);
  if (t != temps_.end()) return t->second.value;
  const Entity* e = find(id);
  auto l = temp_last_.find(id);
  const int k = l == temp_last_.end() ? 2700 : l->second;
  return e && e->coldest > e->warmest ? std::clamp(k, e->warmest, e->coldest) : k;
}
bool App::temp_caught_up(const std::string& id, const Turn& t, uint32_t now) {
  const uint32_t age = now - t.last;
  const Entity* e = find(id);
  if (!usable(e) || e->state != "on") return age >= KEEP / 2;
  auto l = temp_last_.find(id);
  return age >= KEEP_LIGHT || (age >= KEEP && e->mode == "color_temp" && l != temp_last_.end() && std::abs(l->second - t.value) <= t.value / 40);
}
int App::hue_value(const std::string& id) {
  auto t = hues_.find(id);
  if (t != hues_.end()) return t->second.value;
  auto l = hue_last_.find(id);
  return l == hue_last_.end() ? 0 : l->second;
}
bool App::hue_caught_up(const std::string& id, const Turn& t, uint32_t now) {
  const uint32_t age = now - t.last;
  const Entity* e = find(id);
  if (!usable(e) || e->state != "on") return age >= KEEP / 2;
  auto l = hue_last_.find(id);
  const int off = l == hue_last_.end() ? 180 : std::abs(l->second - t.value);
  return age >= KEEP_LIGHT || (age >= KEEP && std::min(off, 360 - off) <= 4);
}
void App::mix_turn(int channel, int clicks, uint32_t now) {
  if (!mixed_) {
    const Entity* e = find(overlay_);
    for (int c = 0; c < 3; c++) mix_[c] = e->has_rgb ? e->rgb[c] : 0;
    mixed_ = true;
    if (!mix_dirty_) mix_sent_ = now - SEND_EVERY;
  }
  const int others = mix_[0] + mix_[1] + mix_[2] - mix_[channel];
  if (!others && !mix_[channel] && clicks < 0) return;
  // All three at zero is no colour at all, so the last one stops just above it.
  const int next = std::clamp(mix_[channel] + clicks * COLOR_STEP, others ? 0 : 1, 255);
  if (next == mix_[channel]) return;
  mix_[channel] = next;
  mix_dirty_ = true;
  if (temps_.erase(overlay_)) entity_changed(overlay_);   // a late white would replace the color
}
void App::mix_send() {
  drop_colors(overlay_);
  // The dials set the colour only, brightness has its own. Scaling to full keeps a light that takes
  // RGB literally from going dark, and matches what the others do anyway.
  const int top = std::max({mix_[0], mix_[1], mix_[2], 1});
  std::string rgb;
  for (int c : mix_) rgb += (rgb.empty() ? "" : ",") + std::to_string((c * 255 + top / 2) / top);
  mix_dirty_ = false;
  mix_sent_ = now_;
  mix_call_ = call("light.turn_on", {overlay_}, "{\"rgb_color\":[" + rgb + "]}");
}
bool App::caught_up(const std::string& id, const Turn& t, uint32_t now) {
  const uint32_t age = now - t.last;
  if (domain(id) == "climate") {              // some answer through the maker's cloud
    const int v = reported(id);
    return age >= KEEP_CLIMATE || (age >= KEEP && (v < 0 || v == t.value));
  }
  if (domain(id) != "light") return age >= KEEP;
  // Bulbs fade and groups update one bulb at a time, so old and in-between values arrive for a while.
  const int v = reported(id);
  if (v <= 0) return age >= KEEP / 2;         // switched off elsewhere, or gone
  return age >= KEEP_LIGHT || (age >= KEEP && std::abs(v - t.value) <= 2);
}
int App::dial_send(const std::string& id, int v) {
  const std::string d = domain(id), n = std::to_string(v);
  if (d == "light") {
    if (v) return call("light.turn_on", {id}, "{\"brightness_pct\":" + n + "}");
    return call("light.turn_off", {id});
  } else if (d == "fan") return call("fan.set_percentage", {id}, "{\"percentage\":" + n + "}");
  else if (d == "cover") return call("cover.set_cover_position", {id}, "{\"position\":" + n + "}");
  else if (d == "media_player") {
    char b[40];
    snprintf(b, sizeof b, "{\"volume_level\":%d.%02d}", v / 100, v % 100);
    return call("media_player.volume_set", {id}, b);
  }
  else if (d == "climate") {
    char b[40];
    snprintf(b, sizeof b, v % 10 ? "{\"temperature\":%d.%d}" : "{\"temperature\":%d}", v / 10, v % 10);
    return call("climate.set_temperature", {id}, b);
  }
  return 0;
}

// ---------------------------------------------------------------- looks

KeyLook App::look(const Key& k, int i) {
  KeyLook r;
  r.label = k.label;
  r.icon = k.icon;
  switch (k.type) {
    case Key::Empty: return {};
    case Key::Page:
    case Key::Back:
      r.bg = 0x123A6B; r.fg = 0xFFFFFF; r.icon_fg = 0x9CC9FF;
      break;
    case Key::Adjust: {
      r.bg = 0x1C1C1C; r.fg = 0xFFFFFF; r.icon_fg = 0xFFC45C;
      if (r.icon.empty()) r.icon = k.step < 0 ? "minus" : "plus";
      Dial d;
      d.entity = k.entity;
      const DialLook l = look(d);
      if (r.label.empty()) r.label = l.label;
      if (k.entity != DECK_BRIGHTNESS && got_states_ && !usable(find(k.entity))) {
        r.fg = 0xE0705F; r.icon_fg = 0x7A3A32;
        if (l.value == "not found") r.icon = "help-circle-outline";
      } else if (level_at_ && i == last_key_ && overlay_.empty()) {      // where it is now, for a moment
        const int v = dial_value(k.entity);
        r.value = domain(k.entity) == "climate" && v >= 0 ? degrees(*find(k.entity), v / 10.f) : l.value;
      }
      return r;
    }
    case Key::Color:
    case Key::White: {
      r.bg = 0x2A2A2A; r.fg = 0xFFFFFF;
      r.icon_fg = k.type == Key::Color ? hue_rgb(hue_value(k.entity)) : white_rgb(std::clamp((temp_value(k.entity) - 2700) / 33, 0, 100));
      return r;
    }
    case Key::Level: {
      Dial d;
      d.entity = k.entity;
      const DialLook l = look(d);
      r.label = l.label;
      r.value = l.value;
      r.fg = 0xFFFFFF;
      r.icon_fg = l.fg;
      const Entity* e = find(k.entity);
      if (domain(k.entity) == "climate" && usable(e)) {
        const ClimateLook c = climate_look(d);
        r.value = c.set.empty() ? c.status : c.set;
        r.icon_fg = c.color;
        if (!c.now.empty()) r.label = "Now " + c.now;
      }
      return r;
    }
    case Key::Action: r.bg = 0x2A2A2A; r.fg = 0xFFFFFF; r.icon_fg = 0xE0E0E0; break;
    case Key::Entity: {
      const Entity* e = find(k.entity);
      const std::string d = domain(k.entity);
      if (r.label.empty() && e) r.label = e->name.empty() ? k.entity : e->name;
      r.fg = 0xA8A8A8; r.icon_fg = 0x9A9A9A;
      if (got_states_ && !usable(e)) {
        // Say which: it was renamed or removed, or it is only offline right now.
        const bool gone = !e || !e->found;
        if (gone || e->state == "unavailable") { r.fg = 0xE0705F; r.icon_fg = 0x7A3A32; }
        if (gone) { r.icon = "help-circle-outline"; if (r.label.empty()) r.label = k.entity; }
        return r;
      }
      if (!usable(e)) return r;
      if (d == "sensor") { r.value = e->state + (e->unit.empty() ? "" : " " + e->unit); r.icon_fg = r.fg = 0xFFFFFF; }
      else if (d == "climate" && !model_->dials) {     // it has no other place to show the temperature
        Dial t;
        t.entity = k.entity;
        const ClimateLook c = climate_look(t);
        r.value = c.now.empty() ? c.set : c.now;
        r.fg = 0xFFFFFF; r.icon_fg = c.color;
      }
      else if (is_on(d, *e)) { r.bg = 0xA86400; r.fg = 0xFFFFFF; r.icon_fg = 0xFFE9A8; }
    }
  }
  if (k.color >= 0 && (k.type != Key::Entity || r.bg)) {
    r.bg = k.color;
    const int luma = ((k.color >> 16 & 255) * 3 + (k.color >> 8 & 255) * 6 + (k.color & 255)) / 10;
    r.fg = luma > 140 ? 0x000000 : 0xFFFFFF;
    r.icon_fg = luma > 140 ? 0x303030 : 0xE8E8E8;
  }
  return r;
}
DialLook App::look(const Dial& d) {
  DialLook r;
  if (d.entity.empty()) return r;
  r.fg = 0xA8A8A8;
  if (d.entity == DECK_BRIGHTNESS) {
    r.label = d.label.empty() ? "Deck" : d.label;
    r.percent = brightness_;
    r.value = std::to_string(brightness_) + "%";
    r.fg = 0xFFFFFF;
    return r;
  }
  const Entity* e = find(d.entity);
  r.label = !d.label.empty() ? d.label : e && !e->name.empty() ? e->name : d.entity;
  if (!usable(e)) {
    if (!got_states_) r.value = "...";
    else {
      r.fg = 0xE0705F;
      r.value = !e || !e->found ? "not found" : "offline";
    }
    return r;
  }
  if (d.channel >= 0) {
    static constexpr uint32_t tint[] = {0xFF6B5E, 0x5FD36A, 0x6FA8FF};
    const int c = mixed_ ? mix_[d.channel] : e->has_rgb ? e->rgb[d.channel] : 0;
    r.percent = (c * 100 + 127) / 255;
    r.value = std::to_string(c);
    r.fg = tint[d.channel];
    return r;
  }
  if (d.temp) {
    if (!e->white) { r.value = "no whites"; return r; }
    r.whites = true;
    const bool dialled = temps_.count(d.entity);
    if (e->state != "on" && !dialled) { r.value = "off"; return r; }
    if (!dialled && !e->mode.empty() && e->mode != "color_temp") { r.value = "Color"; r.fg = 0xFFFFFF; return r; }
    const int k = temp_value(d.entity), span = std::max(1, e->coldest - e->warmest);
    r.white_at = std::clamp((k - e->warmest) * 100 / span, 0, 100);
    r.value = std::to_string((k + 25) / 50 * 50) + " K";
    r.fg = white_rgb(r.white_at);
    return r;
  }
  if (d.hue) {
    r.rainbow = true;
    if (!e->color) { r.rainbow = false; r.value = "no colors"; return r; }
    const bool dialled = hues_.count(d.entity);
    if (e->state != "on" && !dialled) { r.value = "off"; return r; }
    if (!dialled && (e->mode == "color_temp" || e->mode == "white")) { r.value = "White"; r.fg = 0xFFFFFF; r.hue = -1; return r; }
    static constexpr struct { int upto; const char* name; } names[] = {{12, "Red"}, {42, "Orange"}, {68, "Yellow"}, {95, "Lime"},
      {150, "Green"}, {175, "Teal"}, {200, "Cyan"}, {255, "Blue"}, {285, "Purple"}, {318, "Magenta"}, {346, "Pink"}, {360, "Red"}};
    r.hue = hue_value(d.entity);
    for (auto& n : names) if (r.hue < n.upto) { r.value = n.name; break; }
    const uint32_t c = hue_rgb(r.hue);       // paler, so that blue can be read on black
    r.fg = 0;
    for (int s : {16, 8, 0}) r.fg |= ((c >> s & 255) * 6 / 10 + 102) << s;
    return r;
  }
  int v = dial_value(d.entity);
  if (v < 0) { r.value = e->state; return r; }
  r.percent = v;
  r.value = v ? std::to_string(v) + "%" : domain(d.entity) == "cover" ? "closed" : "off";
  if (v) r.fg = 0xFFC45C;
  return r;
}

DialLook App::named(int i) {
  const Dial& d = page().dials[i];
  DialLook r = look(d);
  if (i != named_ || !usable(find(d.entity))) return r;
  r.value = d.hue ? "Color" : d.temp ? "Color temp" : "Brightness";
  r.fg = 0xFFFFFF;
  return r;
}

bool App::running(const Dial& d) {
  if (domain(d.entity) != "climate") return false;
  const Entity* e = find(d.entity);
  return usable(e) && any(e->action, {"heating", "preheating", "cooling"});
}
ClimateLook App::climate_look(const Dial& d) {
  const Entity& e = *find(d.entity);
  ClimateLook r;
  const bool off = e.state == "off";
  if (any(e.action, {"heating", "preheating"})) { r.status = "Heating"; r.icon = "fire"; r.flow = 1; }
  else if (e.action == "cooling") { r.status = "Cooling"; r.icon = "snowflake"; r.flow = -1; }
  else if (off) { r.status = "Off"; r.icon = "power"; }
  else if (e.action == "fan") { r.status = "Fan"; r.icon = "fan"; }
  else if (e.action == "drying") { r.status = "Drying"; r.icon = "water-percent"; }
  else {
    // Not running, or it doesn't say: show what it is set to do.
    r.icon = e.state == "heat" ? "fire" : e.state == "cool" ? "snowflake" : "thermostat";
    r.status = e.state == "heat" ? "Heat" : e.state == "cool" ? "Cool" : "Auto";
    if (e.action == "idle") r.status += " · idle";
  }
  r.color = r.flow > 0 || (!r.flow && e.state == "heat") ? 0xFFA23E : r.flow < 0 || e.state == "cool" ? 0x6CC4FF : off ? 0x9A9A9A : 0x8FDC9A;
  const int v = dial_value(d.entity);
  const float set = v < 0 ? NAN : v / 10.f, span = fahrenheit(e) ? 10 : 6;
  r.now = degrees(e, e.now);
  r.set = degrees(e, set);
  if (!std::isnan(e.now)) r.now_at = 0.5f;
  if (!std::isnan(set)) r.set_at = std::isnan(e.now) ? 0.5f : std::clamp(0.5f + (set - e.now) / span / 2, 0.f, 1.f);
  r.frame = frame_;
  return r;
}

// ---- the same in Easter colours
static constexpr uint32_t INK = 0x3D2A55, FADED = 0x6F6480, ALARM = 0xB3261E;
static uint32_t toward(uint32_t a, uint32_t b, int percent) {
  uint32_t r = 0;
  for (int s : {16, 8, 0}) r |= (uint32_t)((int)(a >> s & 255) + ((int)(b >> s & 255) - (int)(a >> s & 255)) * percent / 100) << s;
  return r;
}
KeyLook App::dressed(int i) {
  const Key& k = key_at(i);
  KeyLook r = look(k, i);
  if (!pastel() || (!overlay_.empty() && k.type == Key::Action)) return r;       // those keys show the colour they set
  r.pastel = true;
  const std::string d = domain(k.entity);
  const Entity* e = k.entity.empty() ? nullptr : find(k.entity);
  if ((k.type == Key::Entity || k.type == Key::Adjust) && k.entity != DECK_BRIGHTNESS && got_states_ && !usable(e)) {
    r.bg = 0xEADFE6; r.fg = ALARM; r.icon_fg = 0xC9887F; r.muted = true;
    return r;
  }
  r.fg = INK;
  switch (k.type) {
    case Key::Empty: r.bg = 0xEDE3F7; break;
    case Key::Page:
    case Key::Back: r.bg = 0xC9B2F5; r.icon_fg = 0x7C4FD0; break;
    case Key::Adjust: r.bg = 0xFFD9B8; r.icon_fg = 0xE07A2E; break;
    case Key::Action:
      r.bg = k.color >= 0 ? toward(k.color, 0xFFD6E0, 78) : 0xFFC4D8;             // a hint of the colour that was picked
      r.icon_fg = k.color >= 0 ? toward(k.color, 0xFF6F9C, 55) : 0xDB4F85;
      break;
    case Key::Color:
    case Key::White: r.bg = 0xF1E8FA; break;
    case Key::Level: r.bg = 0xF1E8FA; r.icon_fg = INK; break;
    case Key::Entity:
      if (d == "sensor" || d == "climate") { r.bg = 0xBFE3FA; r.icon_fg = INK; }
      else if (usable(e) && is_on(d, *e)) { r.lit = true; r.bg = k.color >= 0 ? toward(k.color, 0xFFF3C4, 55) : 0xFFC93C; r.icon_fg = 0xE8710A; }
      else { r.bg = 0xB4DCC8; r.fg = 0x35594A; r.icon_fg = 0x5B9C80; r.muted = true; }
  }
  return r;
}
DialLook App::dressed_dial(int i) {
  DialLook r = named(i);
  if (!pastel()) return r;
  static constexpr uint32_t bars[] = {0x8A55DB, 0xE0558E, 0xE5772A, 0x2FA36B};
  const bool gone = r.fg == 0xE0705F, off = r.fg == 0xA8A8A8;
  r.place = i;
  r.bar = page().dials[i].channel >= 0 ? toward(r.fg, 0x000000, 15) : bars[i];
  r.fg = gone ? ALARM : off ? FADED : INK;
  return r;
}
ClimateLook App::dressed_climate(int i) {
  ClimateLook r = climate_look(page().dials[i]);
  if (!pastel()) return r;
  r.place = i;
  r.color = r.color == 0xFFA23E ? 0xB8430A : r.color == 0x6CC4FF ? 0x1F62B0 : r.color == 0x8FDC9A ? 0x1F7A4A : FADED;
  return r;
}

// ---------------------------------------------------------------- time

bool App::tick(uint32_t now) {
  now_ = now;
  if (layout_.pages.empty()) return false;
  if (corners_at_ && now - corners_at_ >= INFO_HOLD) open_info(now);
  for (int i = 0; i < model_->keys(); i++) {
    Press& p = press_[i];
    if (p.down && p.done && p.again && p.view == view_ && banner_.empty() && !show_.running() && key_at(i).type == Key::Adjust && !key_at(i).hold && (int32_t)(now - p.again) >= 0) {
      p.again = now + REPEAT;
      last_input_ = now;
      press(i, false, now);
    }
    if (p.down && !p.done && !p.on_release && now - p.at >= HOLD_MS) {
      p.done = true;
      if (p.corner) p.again = now + REPEAT;
      if (p.view == view_) press(i, !p.corner, now);
    }
  }
  for (int i = 0; i < 4; i++) {
    Press& p = dial_press_[i];
    if (p.down && !p.done && now - p.at >= HOLD_MS) {
      p.done = true;
      if (p.view == view_ && can_cycle(page().dials[i])) cycle(i);
    }
  }
  if (named_ >= 0 && now - named_at_ >= NAME_MS) { dirty_ |= DIAL0 << named_; named_ = -1; }
  for (auto it = turns_.begin(); it != turns_.end();) {
    Turn& t = it->second;
    // Lights and volume follow the dial. Slow things like covers wait for it to stop.
    const bool live = any(domain(it->first), {"light", "media_player"});
    if (t.dirty && (live ? may_send(now, t.sent, t.call) : now - t.last >= (domain(it->first) == "climate" ? SETTLE_CLIMATE : SETTLE))) {
      t.dirty = false;
      t.sent = now;
      t.call = dial_send(it->first, t.value);
    }
    if (!t.dirty && caught_up(it->first, t, now)) {
      const std::string id = it->first;
      it = turns_.erase(it);
      entity_changed(id);
    } else ++it;
  }
  for (auto it = temps_.begin(); it != temps_.end();) {
    Turn& t = it->second;
    if (t.dirty && may_send(now, t.sent, t.call)) {
      t.dirty = false;
      t.sent = now;
      temp_last_[it->first] = t.value;
      t.call = call("light.turn_on", {it->first}, "{\"color_temp_kelvin\":" + std::to_string(t.value) + "}");
    }
    if (!t.dirty && temp_caught_up(it->first, t, now)) {
      const std::string id = it->first;
      it = temps_.erase(it);
      entity_changed(id);
    } else ++it;
  }
  for (auto it = hues_.begin(); it != hues_.end();) {
    Turn& t = it->second;
    if (t.dirty && may_send(now, t.sent, t.call)) {
      t.dirty = false;
      t.sent = now;
      hue_last_[it->first] = t.value;
      t.call = call("light.turn_on", {it->first}, "{\"hs_color\":[" + std::to_string(t.value) + ",100]}");
    }
    if (!t.dirty && hue_caught_up(it->first, t, now)) {
      const std::string id = it->first;
      it = hues_.erase(it);
      entity_changed(id);
    } else ++it;
  }
  if (mix_dirty_ && may_send(now, mix_sent_, mix_call_)) mix_send();
  if (ha_ != Ha::Ready) show_.lost();
  else if (show_.unfinished() && !show_.running() && got_states_) show_.restore();   // it was cut off
  show_.tick(now);
  suggest_.tick(now);
  if (!toast_.empty() && (int32_t)(now - toast_until_) >= 0) {
    toast_.clear();
    dirty_ |= ALL_DIALS | STRIP;
    if (!model_->dials) dirty_ |= 1ull << toast_key_;
  }
  const bool offline = ha_ != Ha::Ready && (ha_ == Ha::BadToken || (offline_since_ && now - offline_since_ > OFFLINE_GRACE));
  if (offline != offline_shown_) {
    offline_shown_ = offline;
    dirty_ |= ALL_DIALS | STRIP;
  }
  if (layout_.idle_minutes && !asleep_ && now - last_input_ >= layout_.idle_minutes * 60000u) {
    asleep_ = true;
    out_.brightness(layout_.idle_brightness);
  }

  if (level_at_ && now - level_at_ >= KEEP) {
    level_at_ = 0;
    for (int i = 0; i < model_->keys(); i++) if (key_at(i).type == Key::Adjust) dirty_ |= 1ull << i;
  }

  if (info_) return draw_info(now);
  if (hunt_.running()) return draw_hunt(now);
  if (booting_) {
    if (ha_ != Ha::Ready || (sub_ && !got_states_)) return boot(now);
    booting_ = false;
    redraw();
  }

  // Not while dark, and not when saving power.
  if (now - frame_at_ >= FRAME && !layout_.wifi_save && !dark()) {
    frame_at_ = now;
    frame_++;
    for (int i = 0; i < 4; i++) if (running(page().dials[i])) dirty_ |= DIAL0 << i;
  }

  if (theme() != dressed_in_) { dressed_in_ = theme(); redraw(); }
  std::string title, detail;
  if (!toast_.empty()) { title = toast_; detail = toast_detail_; }
  else if (!notice_.empty()) { title = notice_; detail = notice_detail_; }
  else if (offline_shown_ && ha_ == Ha::BadToken) { title = "Home Assistant rejected the token"; detail = "Enter a new one in the deck's web page"; }
  else if (offline_shown_) { title = "Can't reach Home Assistant"; detail = "Still trying"; }
  if (!title.empty()) end_visit();           // a message needs the strip
  else if (!dirty_) draw_visit(now);
  if (!model_->dials) return tick_keys(now, title, detail);
  if (!title.empty()) {
    if (dirty_ & STRIP) {
      dirty_ &= ~(STRIP | ALL_DIALS);
      out_.strip(0, 800, render_notice(title, detail));
      return dirty_;
    }
    dirty_ &= ~ALL_DIALS;
  } else dirty_ &= ~STRIP;

  // Dials first, so a turning dial never waits for a page of keys.
  for (int i = 0; i < 4; i++)
    if (dirty_ & DIAL0 << i) {
      dirty_ &= ~(DIAL0 << i);
      const Dial& d = page().dials[i];
      const bool climate = domain(d.entity) == "climate" && usable(find(d.entity));
      Jpeg j = climate ? render_climate(dressed_climate(i), on_dial(i)) : render_dial(dressed_dial(i), on_dial(i));
      visit_bytes_ += j.size();
      out_.strip(i * 200, 200, std::move(j));
      return dirty_;
    }
  for (int i = 0; i < model_->keys(); i++)
    if (dirty_ >> i & 1) {
      dirty_ &= ~(1ull << i);
      Jpeg j = render_key(dressed(i), *model_, on_key(i));
      visit_bytes_ += j.size();
      out_.key(i, std::move(j));
      return dirty_;
    }
  return false;
}

// Decks with keys only. Short messages take the place of the key that caused them. While nothing works anyway,
// a message covers all keys.
bool App::tick_keys(uint32_t now, const std::string& title, const std::string& detail) {
  const bool toast = !toast_.empty();
  // A short Wi-Fi hiccup is not worth it.
  const bool cover = !toast && !title.empty() && (title != notice_ || link_.online || now - notice_at_ >= OFFLINE_GRACE);
  const std::string shown = cover ? title + "\n" + detail : "";
  if (shown != banner_) {
    banner_ = shown;
    if (cover) message_ = fit_message(title, detail, model_->keys());
    dirty_ |= all_keys() | STRIP;
  }
  dirty_ &= all_keys() | (model_->bar_w ? STRIP : 0);
  if (dirty_ & STRIP) {
    dirty_ &= ~STRIP;
    const Entity* e = overlay_.empty() ? nullptr : find(overlay_);
    out_.strip(0, model_->bar_w, render_bar(toast || cover ? title : e && !e->name.empty() ? e->name : layout_.pages[page_].name, *model_));
    return dirty_;
  }
  for (int i = 0; i < model_->keys(); i++)
    if (dirty_ >> i & 1) {
      dirty_ &= ~(1ull << i);
      if (cover) out_.key(i, render_message(message_, i, *model_));
      else if (toast && i == toast_key_) out_.key(i, render_message(fit_message(title, "", 1), 0, *model_, 0x6B1512));
      else {
        Jpeg j = render_key(dressed(i), *model_, on_key(i));
        visit_bytes_ += j.size();
        out_.key(i, std::move(j));
      }
      return dirty_;
    }
  return false;
}

// ---------------------------------------------------------------- info screen

void App::corner(int key, bool down, uint32_t now) {
  const int bit = key ? 2 : 1;
  corners_ = down ? corners_ | bit : corners_ & ~bit;
  corners_at_ = 0;
  if (corners_ != 3) return;
  corners_at_ = now | 1;
  for (int k : {0, model_->cols - 1}) {      // neither does what it normally does
    press_[k].done = true;
    press_[k].again = 0;
  }
}
void App::open_info(uint32_t now) {
  corners_at_ = 0;
  if (info_) return;
  info_ = true;
  hunt_.end();
  end_visit();
  info_tiles_.clear();
  info_title_.clear();
  fill_info();
  info_at_ = now;
}
void App::close_info() {
  info_ = false;
  redraw();
}
void App::fill_info() {
  static constexpr uint32_t GOOD = 0x8FDC9A, WARN = 0xFFC45C, BAD = 0xFF8A78, PLAIN = 0xFFFFFF;
  const Details d = out_.details ? out_.details() : Details();
  const bool keys_only = !model_->dials;
  std::vector<InfoLook> t;                   // most important first, as small decks don't have room for all
  const std::string problem = link_.problem.empty() ? "Not connected" : link_.problem;
  std::string title, detail = "Press any key to close";
  if (link_.online) {
    title = "http://" + d.ip;
    detail = "or http://deck.local   \u00b7   " + detail;
    if (keys_only) t.push_back({"Address", d.ip, WARN});
    t.push_back({"Wi-Fi", link_.ssid.empty() ? "Connected" : link_.ssid, GOOD});
  } else if (link_.hotspot) {
    title = "Join Wi-Fi \"" + d.hotspot + "\", password: " + d.password;
    detail = "Then open " + d.setup_url + "   \u00b7   " + detail;
    if (keys_only) {
      t.push_back({"Join Wi-Fi", d.hotspot, WARN});
      t.push_back({"Password", d.password, WARN});
      t.push_back({"Then open", d.setup_url.substr(d.setup_url.find("//") + 2), WARN});
    }
    if (!link_.ssid.empty()) t.push_back({"Can't join", link_.ssid, BAD});
  } else {
    title = problem;
    detail = (link_.ssid.empty() ? "" : "Trying \"" + link_.ssid + "\"   \u00b7   ") + detail;
    if (keys_only) t.push_back({"Address", "None, no Wi-Fi", BAD});
    t.push_back({"Can't join", link_.ssid.empty() ? "No Wi-Fi saved" : link_.ssid, BAD});
    if (keys_only) t.push_back({"Problem", problem, BAD});
  }
  t.push_back({"Home Assist.", !link_.ha_saved ? "Not set up" : ha_ == Ha::Ready ? "Connected" : ha_ == Ha::BadToken ? "Token rejected" : "Not connected",
               !link_.ha_saved ? WARN : ha_ == Ha::Ready ? GOOD : BAD});
  t.push_back({"Firmware", version_.empty() ? "?" : version_, PLAIN});
  if (link_.online && d.rssi) {
    const char* word = d.rssi >= -60 ? "Strong" : d.rssi >= -70 ? "Good" : d.rssi >= -80 ? "Weak" : "Very weak";
    t.push_back({"Wi-Fi signal", std::string(word) + "\n" + std::to_string(d.rssi) + " dBm", d.rssi >= -70 ? GOOD : d.rssi >= -80 ? WARN : BAD});
  }
  if (link_.ha_saved) t.push_back({"HA address", link_.ha_host, PLAIN});
  if (!d.mac.empty()) t.push_back({"MAC", d.mac.substr(0, 9) + "\n" + d.mac.substr(9), PLAIN});
  const uint32_t min = d.uptime / 60, hours = min / 60;
  t.push_back({"Running for", hours >= 24 ? std::to_string(hours / 24) + " d " + std::to_string(hours % 24) + " h"
                            : hours ? std::to_string(hours) + " h " + std::to_string(min % 60) + " min" : std::to_string(min) + " min", PLAIN});
  if (!d.restart.empty()) t.push_back({"Last start", d.restart, PLAIN});
  if (keys_only) {
    if (!d.built.empty()) t.push_back({"Built", d.built, PLAIN});
    if (link_.online) t.push_back({"Name", "deck.local", PLAIN});
    std::string name = model_->name;
    t.push_back({"Model", name.rfind("Stream Deck ", 0) == 0 ? name.substr(12) : name, PLAIN});
  }
  const size_t n = model_->keys(), room = n - keys_only;
  if (t.size() > room) t.resize(room);
  t.resize(n);
  if (keys_only) t[n - 1] = {"", "Press any key to close", 0x9CC9FF};

  info_tiles_.resize(n, {"-", "-", 0});
  for (size_t i = 0; i < n; i++)
    if (!(t[i] == info_tiles_[i])) info_dirty_ |= 1ull << i;
  if (title != info_title_ || detail != info_detail_) info_dirty_ |= STRIP;
  info_tiles_ = std::move(t);
  info_title_ = title;
  info_detail_ = detail;
}
bool App::draw_info(uint32_t now) {
  if (now - info_at_ >= INFO_EVERY) { info_at_ = now; fill_info(); }
  if (info_dirty_ & STRIP) {
    info_dirty_ &= ~STRIP;
    if (model_->dials) out_.strip(0, 800, render_notice(info_title_, info_detail_));
    else if (model_->bar_w) out_.strip(0, model_->bar_w, render_bar(info_tiles_[link_.online || !link_.hotspot ? 0 : 2].value, *model_));
    return info_dirty_;
  }
  for (int i = 0; i < model_->keys(); i++)
    if (info_dirty_ >> i & 1) {
      info_dirty_ &= ~(1ull << i);
      out_.key(i, render_info(info_tiles_[i], *model_));
      return info_dirty_;
    }
  return false;
}

static BootStep boot_step(int i, int step, bool failed, const std::string& version) {
  const std::string names[] = {version.empty() ? "Deck" : "Deck " + version, "Wi-Fi", "Home Assistant", "Lights"};
  static constexpr const char* icons[] = {"view-grid", "wifi", "home-assistant", "lightbulb-group"};
  return {i < step ? BootStep::Done : i > step ? BootStep::Waiting : failed ? BootStep::Failed : BootStep::Active, names[i], icons[i]};
}
bool App::boot(uint32_t now) {
  static constexpr uint32_t WIFI_SLOW = 9000, HA_SLOW = 8000, TICK = 320;   // USB carries 64 KB a second
  const int step = !link_.online ? 1 : ha_ != Ha::Ready ? 2 : 3;      // 0, the deck itself, is always done
  if (step != boot_step_ || (step == 2 && !link_.ha_saved)) { boot_step_ = step; boot_since_ = now; }
  const uint32_t waited = now - boot_since_;
  std::string title, detail;
  bool failed = false;
  if (step == 1) {
    if (link_.hotspot) {
      // The notice says how to join it.
      failed = !link_.ssid.empty();
      title = notice_;
      detail = notice_detail_;
    } else if (waited > WIFI_SLOW && !link_.problem.empty()) {
      failed = true;
      title = link_.problem;
      detail = "Still trying \"" + link_.ssid + "\". A setup hotspot opens after 2 minutes.";
    } else {
      title = "Connecting to Wi-Fi";
      detail = link_.ssid;
    }
  } else if (step == 2) {
    if (!link_.ha_saved) { title = "Connect Home Assistant from your computer"; detail = link_.url; }
    else if (ha_ == Ha::BadToken) { failed = true; title = "Home Assistant rejected the token"; detail = "Enter a new one at " + link_.url; }
    else if (waited > HA_SLOW) { failed = true; title = "Can't reach Home Assistant"; detail = "No answer from " + link_.ha_host + ". Is it running? Still trying."; }
    else { title = "Connecting to Home Assistant"; detail = link_.ha_host; }
  } else {
    title = "Getting your lights";
    if (waited > HA_SLOW) { failed = true; detail = "Home Assistant is slow to answer. Still waiting."; }
  }
  const float progress = (step + (failed ? 0 : 0.5f)) / 4;
  if (!model_->dials) return boot_keys(now, step, failed, progress, title, detail);

  if (now - boot_at_ >= TICK) {
    boot_at_ = now;
    boot_frame_++;
    if (!dark() && !failed) dirty_ |= 0xF0 | 1 << step;
  }
  const std::string shown = title + "\n" + detail + "\n" + std::to_string(step) + (failed ? "!" : "");
  if (shown != boot_shown_) {
    boot_shown_ = shown;
    if (failed) out_.log("startup: " + title);
    dirty_ = all_keys() | STRIP;
  }
  dirty_ &= all_keys() | STRIP;
  if (dirty_ & STRIP) {
    dirty_ &= ~STRIP;
    out_.strip(0, 800, render_boot_strip(title, detail, progress, failed));
    return dirty_;
  }
  for (int i = 0; i < 8; i++)
    if (dirty_ >> i & 1) {
      dirty_ &= ~(1ull << i);
      out_.key(i, i >= 4 ? render_boot_wave(i - 4, 4, progress, failed, boot_frame_, *model_)
                         : render_boot_step(boot_step(i, step, failed, version_), boot_frame_, *model_));
      return dirty_;
    }
  return false;
}
// The same without a strip: anything the person has to read goes on the keys.
bool App::boot_keys(uint32_t now, int step, bool failed, float progress, const std::string& title, const std::string& detail) {
  const int n = model_->keys(), cols = model_->cols;
  const bool read = failed || link_.hotspot || (step == 2 && !link_.ha_saved);
  const int below = std::max(4, cols);                               // first key after the row with the steps
  const bool steps = !read || n - below >= 10;                       // small decks need all their keys for the text
  const int from = steps ? below : 0, wave = std::max(4, n - cols);  // the wave runs through the last row
  const uint32_t pace = model_->bmp() ? 1600 : 320;                  // those pictures take a quarter of a second each

  const std::string shown = title + "\n" + detail + "\n" + std::to_string(step) + (failed ? "!" : "");
  if (shown != boot_shown_) {
    boot_shown_ = shown;
    if (failed) out_.log("startup: " + title);
    if (read) message_ = fit_message(title, detail, n - from);
    dirty_ = all_keys() | STRIP;
  }
  if (now - boot_at_ >= pace) {
    boot_at_ = now;
    boot_frame_++;
    if (!dark() && !failed) {
      if (steps) dirty_ |= 1ull << step;
      if (!read && !model_->bmp()) dirty_ |= all_keys() >> wave << wave;
    }
  }
  dirty_ &= all_keys() | (model_->bar_w ? STRIP : 0);
  if (dirty_ & STRIP) {
    dirty_ &= ~STRIP;
    out_.strip(0, model_->bar_w, render_bar(title, *model_));
    return dirty_;
  }
  for (int i = 0; i < n; i++)
    if (dirty_ >> i & 1) {
      dirty_ &= ~(1ull << i);
      if (steps && i < 4) out_.key(i, render_boot_step(boot_step(i, step, failed, version_), boot_frame_, *model_));
      else if (!read && i >= wave) out_.key(i, render_boot_wave(i - wave, n - wave, progress, failed, boot_frame_, *model_));
      else out_.key(i, render_message(read && i >= from ? message_ : Message(), i - from, *model_));
      return dirty_;
    }
  return false;
}

std::string App::status_json() const {
  cJSON* r = cJSON_CreateObject();
  cJSON_AddStringToObject(r, "ha", ha_ == Ha::Ready ? "ready" : ha_ == Ha::BadToken ? "bad_token" : ha_ == Ha::Login ? "login" : "offline");
  if (!layout_.pages.empty()) cJSON_AddStringToObject(r, "page", layout_.pages[page_].id.c_str());
  cJSON* m = cJSON_AddObjectToObject(r, "model");
  cJSON_AddStringToObject(m, "name", model_->name);
  cJSON_AddNumberToObject(m, "cols", model_->cols);
  cJSON_AddNumberToObject(m, "rows", model_->rows);
  cJSON_AddNumberToObject(m, "dials", model_->dials);
  cJSON_AddNumberToObject(m, "touch", model_->touch);
  cJSON* s = cJSON_AddObjectToObject(r, "states");
  if (got_states_)
    for (auto& [id, e] : ents_) {
      if (e.found) cJSON_AddStringToObject(s, id.c_str(), e.state.c_str());
      else cJSON_AddNullToObject(s, id.c_str());
    }
  char* p = cJSON_PrintUnformatted(r);
  std::string out = p ? p : "{}";
  cJSON_free(p);
  cJSON_Delete(r);
  return out;
}
