#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "holiday.h"
#include "proto.h"

struct Key {
  // Adjust turns something up or down. Level, Color and White only exist on a light's own page.
  enum Type : uint8_t { Empty, Entity, Page, Action, Adjust, Back, Level, Color, White } type = Empty;
  std::string entity, label, icon, page;
  std::string action, data;           // "domain.service" and its extra data as JSON
  std::vector<std::string> targets;
  int color = -1;                     // 0xRRGGBB background, -1 = automatic
  bool hold = false;                  // only act after a long press
  int step = 0;                       // Adjust: percent per press, negative = down
};
struct Dial {
  std::string entity, label;
  int step = 3;                       // percent per click
  int channel = -1;                   // 0-2: red, green or blue of the light, only on the colour page
  bool hue = false;                   // turn through the rainbow instead of dimming, lights only
  bool temp = false;                  // turn from warm to cool white, lights only
  std::string push;                   // what a push controls, empty = the same entity
};
struct Page {
  std::string id, name;
  std::vector<Key> keys = std::vector<Key>(proto::MAX_KEYS);   // a deck shows as many as it has
  Dial dials[4];
};
// Hidden light shows: on the first page, hold one key and press another.
struct Shows {
  bool given = false;                 // the layout says something about them, even if that is "none"
  int hold = -1, colors = -1, storm = -1, eggs = -1;   // key index, -1 = none
  std::vector<std::string> lights;
  std::vector<std::string> groups;    // stand for their members, if Home Assistant lists those
};
struct Layout {
  int brightness = 70;
  int idle_minutes = 0;               // 0 = never dim
  int idle_brightness = 0;
  bool wifi_save = false;             // let Wi-Fi nap between beacons (for battery use)
  Theme theme = Theme::None;
  std::vector<Page> pages;
  Shows shows;
};

constexpr const char* DECK_BRIGHTNESS = "deck.brightness";  // pseudo entity for a dial

// Returns an empty string, or what is wrong in words the editor can show.
std::string parse_layout(const char* json, Layout& out);
// What a new deck starts with. `plus` is the one for the Stream Deck +.
std::string starter_layout(const char* plus, const proto::Model&);
std::vector<std::string> layout_entities(const Layout&);
