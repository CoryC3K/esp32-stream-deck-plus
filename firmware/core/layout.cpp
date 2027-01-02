#include "layout.h"
#include <algorithm>
#include <cJSON.h>
#include <cctype>
#include <cstdlib>

static std::string str(const cJSON* o, const char* k) {
  const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
  return cJSON_IsString(v) ? v->valuestring : "";
}
static int num(const cJSON* o, const char* k, int def, int lo, int hi) {
  const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
  return cJSON_IsNumber(v) ? std::clamp(v->valueint, lo, hi) : def;
}
static bool dotted(const std::string& s) {
  size_t p = s.find('.');
  return p != std::string::npos && p > 0 && p + 1 < s.size() && s.find('.', p + 1) == std::string::npos &&
         std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::islower(c) || std::isdigit(c) || c == '_' || c == '.'; });
}

static std::string parse_key(const cJSON* j, Key& k) {
  if (!cJSON_IsObject(j)) return "";  // null = empty
  const std::string type = str(j, "type");
  k.label = str(j, "label");
  k.icon = str(j, "icon");
  k.hold = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "hold"));
  const std::string color = str(j, "color");
  if (color.size() == 7 && color[0] == '#') k.color = strtol(color.c_str() + 1, nullptr, 16);
  if (type == "entity") {
    k.type = Key::Entity;
    k.entity = str(j, "entity");
    if (!dotted(k.entity)) return "\"" + k.entity + "\" is not an entity ID";
  } else if (type == "adjust") {
    k.type = Key::Adjust;
    k.entity = str(j, "entity");
    k.step = num(j, "step", 10, -50, 50);
    if (!k.step) k.step = 10;
    if (!dotted(k.entity)) return "\"" + k.entity + "\" is not an entity ID";
  } else if (type == "page") {
    k.type = Key::Page;
    k.page = str(j, "page");
  } else if (type == "action") {
    k.type = Key::Action;
    k.action = str(j, "action");
    if (!dotted(k.action)) return "\"" + k.action + "\" is not an action (it should look like light.turn_off)";
    const cJSON* t;
    cJSON_ArrayForEach(t, cJSON_GetObjectItemCaseSensitive(j, "targets")) {
      if (!cJSON_IsString(t) || !dotted(t->valuestring)) return "one of the targets is not an entity ID";
      k.targets.push_back(t->valuestring);
    }
    const cJSON* d = cJSON_GetObjectItemCaseSensitive(j, "data");
    if (cJSON_IsObject(d) && d->child) {
      char* s = cJSON_PrintUnformatted(d);
      if (s) k.data = s;
      cJSON_free(s);
    }
  } else if (!type.empty() && type != "empty") {
    return "unknown key type \"" + type + "\"";
  }
  return "";
}

std::string parse_layout(const char* json, Layout& out) {
  cJSON* r = cJSON_Parse(json);
  if (!r) return "That is not valid JSON.";
  Layout l;
  l.brightness = num(r, "brightness", 70, 5, 100);
  l.idle_minutes = num(r, "idle_minutes", 0, 0, 1440);
  l.idle_brightness = num(r, "idle_brightness", 0, 0, 100);
  l.wifi_save = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "wifi_save"));
  std::string err;
  if (!parse_theme(str(r, "theme"), l.theme)) err = "There is no theme \"" + str(r, "theme") + "\".";
  if (const cJSON* s = cJSON_GetObjectItemCaseSensitive(r, "shows")) {
    l.shows.given = true;
    l.shows.hold = num(s, "hold", 0, 0, proto::MAX_KEYS) - 1;       // counted from 1, like in the editor
    l.shows.colors = num(s, "colors", 0, 0, proto::MAX_KEYS) - 1;
    l.shows.storm = num(s, "storm", 0, 0, proto::MAX_KEYS) - 1;
    l.shows.eggs = num(s, "eggs", 0, 0, proto::MAX_KEYS) - 1;
    for (auto [name, list] : {std::pair{"lights", &l.shows.lights}, {"groups", &l.shows.groups}}) {
      const cJSON* t;
      cJSON_ArrayForEach(t, cJSON_GetObjectItemCaseSensitive(s, name)) {
        if (cJSON_IsString(t) && dotted(t->valuestring)) list->push_back(t->valuestring);
        else err = "One of the light show's lights is not an entity ID.";
      }
    }
  }
  const cJSON* pj;
  cJSON_ArrayForEach(pj, cJSON_GetObjectItemCaseSensitive(r, "pages")) {
    if (!err.empty()) break;
    if (l.pages.size() == 24) { err = "There is room for 24 pages at most."; break; }
    l.pages.emplace_back();
    Page& p = l.pages.back();
    p.id = str(pj, "id");
    p.name = str(pj, "name");
    if (p.id.empty()) { err = "A page has no id."; break; }
    const cJSON* kj = cJSON_GetObjectItemCaseSensitive(pj, "keys");
    for (int i = 0; i < proto::MAX_KEYS && err.empty(); i++) {
      err = parse_key(cJSON_GetArrayItem(kj, i), p.keys[i]);
      if (!err.empty()) err = "Page " + p.name + ", key " + std::to_string(i + 1) + ": " + err + ".";
    }
    const cJSON* dj = cJSON_GetObjectItemCaseSensitive(pj, "dials");
    for (int i = 0; i < 4 && err.empty(); i++) {
      const cJSON* d = cJSON_GetArrayItem(dj, i);
      if (!cJSON_IsObject(d)) continue;
      p.dials[i] = {str(d, "entity"), str(d, "label"), num(d, "step", 3, 1, 25)};
      p.dials[i].temp = str(d, "mode") == "white" && p.dials[i].entity.rfind("light.", 0) == 0;
      p.dials[i].hue = str(d, "mode") == "color" && p.dials[i].entity.rfind("light.", 0) == 0;
      p.dials[i].push = str(d, "push");
      for (const std::string& id : {p.dials[i].entity, p.dials[i].push})
        if (!id.empty() && !dotted(id)) err = "Page " + p.name + ", dial " + std::to_string(i + 1) + ": \"" + id + "\" is not an entity ID.";
    }
    if (!err.empty()) break;
  }
  cJSON_Delete(r);
  if (err.empty() && l.pages.empty()) err = "The layout needs at least one page.";
  for (size_t i = 0; i < l.pages.size() && err.empty(); i++) {
    auto same = [&](const std::string& id) {
      return std::count_if(l.pages.begin(), l.pages.end(), [&](const Page& p) { return p.id == id; });
    };
    if (same(l.pages[i].id) > 1) err = "Two pages share the id \"" + l.pages[i].id + "\".";
    for (auto& k : l.pages[i].keys)
      if (k.type == Key::Page && err.empty() && !same(k.page))
        err = "A key on page " + l.pages[i].name + " opens a page that does not exist.";
  }
  if (err.empty()) out = std::move(l);
  return err;
}

std::string starter_layout(const char* plus, const proto::Model& m) {
  if (m.dials) return plus;
  std::string none;
  for (int i = 0; i < m.keys() - 4; i++) none += "null,";
  return R"~({"version":1,"brightness":70,"idle_minutes":0,"idle_brightness":0,"wifi_save":false,"shows":null,"pages":[
{"id":"home","name":"Home","keys":[null,null,)~" + none + R"~({"type":"page","page":"more","label":"More","icon":"arrow-right"},
{"type":"action","action":"light.turn_off","data":{"entity_id":"all"},"targets":[],"hold":true,"label":"All lights off (hold)","icon":"power","color":"#6B1512"}]},
{"id":"more","name":"More","keys":[null,)~" + none + R"~({"type":"adjust","entity":"deck.brightness","step":-10,"label":"Deck dimmer","icon":"brightness-4"},
{"type":"adjust","entity":"deck.brightness","step":10,"label":"Deck brighter","icon":"brightness-7"},
{"type":"page","page":"home","label":"Back","icon":"arrow-left"}]}]})~";
}

std::vector<std::string> layout_entities(const Layout& l) {
  std::vector<std::string> v;
  for (auto& p : l.pages) {
    for (auto& k : p.keys) if (k.type == Key::Entity || (k.type == Key::Adjust && k.entity != DECK_BRIGHTNESS)) v.push_back(k.entity);
    for (auto& d : p.dials)
      for (const std::string& id : {d.entity, d.push}) if (!id.empty() && id != DECK_BRIGHTNESS) v.push_back(id);
  }
  if (l.shows.hold >= 0) {
    v.insert(v.end(), l.shows.lights.begin(), l.shows.lights.end());
    v.insert(v.end(), l.shows.groups.begin(), l.shows.groups.end());
  }
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
  return v;
}
