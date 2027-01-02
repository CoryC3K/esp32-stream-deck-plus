#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "holiday.h"
#include "proto.h"

using Jpeg = std::vector<uint8_t>;   // for the older decks it holds a BMP

struct KeyLook {
  std::string label, icon, value;  // value replaces the icon (sensors)
  uint32_t bg = 0, fg = 0, icon_fg = 0;
  bool pastel = false, lit = false, muted = false;   // in the Easter theme, and then: it is on, or it is off or gone
};
struct DialLook {
  std::string label, value;
  int percent = -1;                // -1 = no bar
  uint32_t fg = 0;
  bool rainbow = false;            // the bar is the whole colour circle
  int hue = -1;                    // marker on the rainbow, 0-359, -1 = none
  bool whites = false;             // the bar goes from warm to cool white
  int white_at = -1;               // marker on it, 0-100, -1 = none
  int place = -1;                  // which dial, for the Easter background, -1 = black
  uint32_t bar = 0;                // its colour on that background
};
uint32_t hue_rgb(int hue);         // full, bright colour
uint32_t white_rgb(int percent);   // 0 = warm, 100 = cool

struct ClimateLook {
  std::string status, icon;        // "Heating" and its picture
  std::string now, set;            // "71°", empty = unknown
  float now_at = -1, set_at = -1;  // places on the scale, 0 to 1, -1 = none
  int flow = 0;                    // 1 = heating, -1 = cooling, 0 = still
  uint32_t color = 0;
  unsigned frame = 0;              // moves the embers or the snow
  int place = -1;                  // as above
};

// One fact on the info screen: a caption with its value below.
struct InfoLook {
  std::string caption, value;
  uint32_t color = 0xFFFFFF;
  bool operator==(const InfoLook&) const = default;
};

// Boot screen: four steps on the upper keys, a wave of light on the lower ones.
struct BootStep {
  enum State : uint8_t { Waiting, Active, Done, Failed } state = Waiting;
  std::string label, icon;
};

// Fonts must stay in memory. icons is the sorted "name HEX\n" table.
bool has_icon(const std::string& name);
bool render_art(const uint8_t* packed, size_t len);   // assets/easter.bin, must stay in memory
bool render_init(const uint8_t* text_ttf, const uint8_t* icon_ttf, const char* icons, size_t icons_len);
// Sprites go on top of everything else.
Jpeg render_key(const KeyLook&, const proto::Model&, const Sprites& = {});
Jpeg render_dial(const DialLook&, const Sprites& = {});         // 200x100
Jpeg render_climate(const ClimateLook&, const Sprites& = {});   // 200x100
Jpeg render_hunt(const EggHunt::Look&, const proto::Model&);
Jpeg render_basket(const int* styles, int count);               // 200x100, -1 = this egg is still missing
Jpeg render_info(const InfoLook&, const proto::Model&);
Jpeg render_boot_step(const BootStep&, unsigned frame, const proto::Model&);
// One wave runs through `count` keys. progress is 0 to 1.
Jpeg render_boot_wave(int key, int count, float progress, bool failed, unsigned frame, const proto::Model&);
Jpeg render_boot_strip(const std::string& title, const std::string& detail, float progress, bool failed);   // 800x100
Jpeg render_notice(const std::string& title, const std::string& detail);  // 800x100
Jpeg render_bar(const std::string& text, const proto::Model&);   // the Neo's small screen

// Decks without a touch strip show messages on their keys, a few words on each.
struct Message {
  struct Cell { std::vector<std::string> lines; bool title; };
  std::vector<Cell> cells;
  float px = 0;
};
Message fit_message(const std::string& title, const std::string& detail, int keys);
Jpeg render_message(const Message&, int cell, const proto::Model&, uint32_t bg = 0);   // empty key if there is no such cell
