#include "suggest.h"
#include <algorithm>
#include <cJSON.h>
#include <map>
#include <tuple>
#include "render.h"

static constexpr uint32_t GIVE_UP = 20000;
static constexpr int KEYS = 6;                // lights on keys, however large the deck is
static constexpr size_t CHECK = 60;           // how many to look up in the registry

// The used lights in their order, then the others: [entity, name, state, room, icon, dimmable, group, used]
static const char TEMPLATE[] =
    "{%- macro row(s, u) -%}{%- set a = s.attributes -%}"
    "{{ [s.entity_id, s.name[:80], s.state[:24], area_name(s.entity_id) or '', (a.get('icon') or '') | string,"
    " 1 if (a.get('supported_color_modes') or []) | reject('in', ['onoff', 'unknown']) | list else 0,"
    " 1 if 'entity_id' in a or 'is_hue_group' in a else 0, u] | to_json }}{%- endmacro -%}"
    "{%- set ns = namespace(l=[]) -%}"
    "{%- for id in used if states[id] and not is_hidden_entity(id) -%}{%- set ns.l = ns.l + [row(states[id], 1)] -%}{%- endfor -%}"
    "{%- for s in (states.light | list)[:200] if s.entity_id not in used and not is_hidden_entity(s.entity_id) -%}"
    "{%- set ns.l = ns.l + [row(s, 0)] -%}{%- endfor -%}"
    "[{{ ns.l | join(',') }}]";

static std::string print(cJSON* j) {          // and delete
  char* p = cJSON_PrintUnformatted(j);
  std::string s = p ? p : "";
  cJSON_free(p);
  cJSON_Delete(j);
  return s;
}
static std::string shortened(std::string s) { // to about what the editor's label field takes, not in the middle of a letter
  if (s.size() <= 40) return s;
  size_t n = 40;
  while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
  s.resize(n);
  return s;
}

void Suggester::start(uint32_t now) {
  if (state_ == Busy) return;
  state_ = Busy;
  since_ = now;
  lights_.clear();
  list_ = registry_ = 0;
  // Home Assistant 2025.10 and later: what the token's owner used in its apps lately, at about this time of day.
  usage_ = ask_(R"("type":"usage_prediction/common_control","limit":50)");
}
void Suggester::tick(uint32_t now) {
  if (state_ == Busy && now - since_ > GIVE_UP) state_ = Done;
}
bool Suggester::result(int id, bool ok, const cJSON* r) {
  if (!id) return false;
  if (id == usage_) {                         // older versions don't know the question
    usage_ = 0;
    if (state_ == Busy) ask_lights(ok ? cJSON_GetObjectItemCaseSensitive(r, "entities") : nullptr);
    return true;
  }
  if (id == list_) {                          // the list itself comes as an event
    if (!ok) state_ = Done;
    return true;
  }
  if (id == registry_) {                      // leave out settings, such as the status light of a plug
    registry_ = 0;
    std::erase_if(lights_, [&](const Light& l) {
      return cJSON_IsString(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, l.id.c_str()), "entity_category"));
    });
    state_ = Done;
    return true;
  }
  return false;
}
void Suggester::ask_lights(const cJSON* used) {
  cJSON* o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "render_template");
  cJSON_AddStringToObject(o, "template", TEMPLATE);
  cJSON* ids = cJSON_AddArrayToObject(cJSON_AddObjectToObject(o, "variables"), "used");
  const cJSON* u;
  cJSON_ArrayForEach(u, used)
    if (cJSON_IsString(u) && std::string(u->valuestring).rfind("light.", 0) == 0) cJSON_AddItemToArray(ids, cJSON_CreateString(u->valuestring));
  const std::string s = print(o);
  if (s.size() < 2) { state_ = Done; return; }
  list_ = ask_(s.substr(1, s.size() - 2));
}
bool Suggester::event(int id, const cJSON* e) {
  if (!id || id != list_) return false;
  list_ = 0;
  ask_(R"("type":"unsubscribe_events","subscription":)" + std::to_string(id));   // or it comes again with every change
  if (state_ != Busy) return true;
  const cJSON* r = cJSON_GetObjectItemCaseSensitive(e, "result");
  if (cJSON_IsString(r)) {                    // Home Assistant turns it into a list only if it can
    cJSON* j = cJSON_Parse(r->valuestring);
    take(j);
    cJSON_Delete(j);
  } else take(r);
  if (lights_.empty()) { state_ = Done; return true; }
  std::string ids;
  for (auto& l : lights_) ids += (ids.empty() ? "\"" : ",\"") + l.id + "\"";
  registry_ = ask_("\"type\":\"config/entity_registry/get_entries\",\"entity_ids\":[" + ids + "]");
  return true;
}
void Suggester::take(const cJSON* rows) {
  std::map<std::string, std::vector<Light>> rooms;
  const cJSON* row;
  cJSON_ArrayForEach(row, rows) {
    auto text = [&](int i) { const cJSON* v = cJSON_GetArrayItem(row, i); return std::string(cJSON_IsString(v) ? v->valuestring : ""); };
    auto flag = [&](int i) { const cJSON* v = cJSON_GetArrayItem(row, i); return cJSON_IsNumber(v) && v->valueint; };
    Light l;
    l.id = text(0);
    if (l.id.rfind("light.", 0) || l.id.find_first_of("\"\\") != std::string::npos || text(2) == "unavailable") continue;
    l.name = text(1);
    l.on = text(2) == "on";
    l.area = text(3);
    l.icon = text(4);
    l.icon = l.icon.rfind("mdi:", 0) == 0 && has_icon(l.icon.substr(4)) ? l.icon.substr(4) : "lightbulb";
    l.dimmable = flag(5);
    l.group = flag(6);
    l.used = flag(7);
    if (l.used) lights_.push_back(l);
    else rooms[l.area].push_back(l);
  }
  // After the used ones, one light from each room, then a second from each. Groups first, then what is on now.
  std::vector<std::vector<Light>*> order;
  for (auto& [_, r] : rooms) {
    std::stable_sort(r.begin(), r.end(), [](const Light& a, const Light& b) {
      return std::tuple(a.group, a.on, a.dimmable) > std::tuple(b.group, b.on, b.dimmable);
    });
    order.push_back(&r);
  }
  std::stable_sort(order.begin(), order.end(), [](auto* a, auto* b) { return a->size() > b->size(); });
  auto rest = rooms.find("");                 // without a room: groups are fine, the others come last
  auto groups = [](const Light& l) { return l.group; };
  if (rest != rooms.end()) std::copy_if(rest->second.begin(), rest->second.end(), std::back_inserter(lights_), groups);
  for (size_t i = 0, more = 1; more; i++) {
    more = 0;
    for (auto* r : order)
      if (!r->front().area.empty() && i < r->size()) { lights_.push_back((*r)[i]); more = 1; }
  }
  if (rest != rooms.end()) std::remove_copy_if(rest->second.begin(), rest->second.end(), std::back_inserter(lights_), groups);
  if (lights_.size() > CHECK) lights_.resize(CHECK);
}

std::string Suggester::fill(const std::string& starter, const proto::Model& m) const {
  if (lights_.empty()) return "";
  cJSON* o = cJSON_Parse(starter.c_str());
  cJSON* page = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(o, "pages"), 0);
  // Puts the next light in every empty place, until there are no more of either.
  auto put = [&](const char* where, int places, int most, bool dial) {
    cJSON* list = cJSON_GetObjectItemCaseSensitive(page, where);
    auto l = lights_.begin();
    for (int i = 0; i < places && i < cJSON_GetArraySize(list) && most; i++) {
      if (!cJSON_IsNull(cJSON_GetArrayItem(list, i))) continue;
      while (dial && l != lights_.end() && !l->dimmable) l++;
      if (l == lights_.end()) return;
      cJSON* k = cJSON_CreateObject();
      if (!dial) cJSON_AddStringToObject(k, "type", "entity");
      cJSON_AddStringToObject(k, "entity", l->id.c_str());
      cJSON_AddStringToObject(k, "label", shortened(l->name).c_str());
      if (dial) cJSON_AddNumberToObject(k, "step", 3);
      else cJSON_AddStringToObject(k, "icon", l->icon.c_str());
      cJSON_ReplaceItemInArray(list, i, k);
      l++;
      most--;
    }
  };
  put("keys", m.keys(), KEYS, false);
  put("dials", m.dials, proto::DIALS, true);
  return print(o);
}
