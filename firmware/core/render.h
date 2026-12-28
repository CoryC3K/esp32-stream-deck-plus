#pragma once
#include <cstdint>
#include <string>
#include <vector>

using Jpeg = std::vector<uint8_t>;

struct KeyLook {
  std::string label, icon, value;  // value replaces the icon (sensors)
  uint32_t bg = 0, fg = 0, icon_fg = 0;
};
struct DialLook {
  std::string label, value;
  int percent = -1;                // -1 = no bar
  uint32_t fg = 0;
  bool rainbow = false;            // the bar is the whole colour circle
  int hue = -1;                    // marker on the rainbow, 0-359, -1 = none
  bool whites = false;             // the bar goes from warm to cool white
  int white_at = -1;               // marker on it, 0-100, -1 = none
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
};

// Boot screen: four steps on the upper keys, a wave of light on the lower ones.
struct BootStep {
  enum State : uint8_t { Waiting, Active, Done, Failed } state = Waiting;
  std::string label, icon;
};

// Fonts must stay in memory. icons is the sorted "name HEX\n" table.
bool render_init(const uint8_t* text_ttf, const uint8_t* icon_ttf, const char* icons, size_t icons_len);
Jpeg render_key(const KeyLook&);
Jpeg render_dial(const DialLook&);                  // 200x100
Jpeg render_climate(const ClimateLook&);            // 200x100
Jpeg render_boot_step(const BootStep&, unsigned frame);
Jpeg render_boot_wave(int key, float progress, bool failed, unsigned frame);   // key 0-3, progress 0-1
Jpeg render_boot_strip(const std::string& title, const std::string& detail, float progress, bool failed);   // 800x100
Jpeg render_notice(const std::string& title, const std::string& detail);  // 800x100
