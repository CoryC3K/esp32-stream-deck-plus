#pragma once
#include <functional>
#include <string>
#include <vector>
#include "proto.h"
#include "render.h"

struct DeckInfo {
  bool attached = false;
  std::string text;                 // for the status page
  unsigned images = 0, errors = 0;
};
// Images are for one model. They are dropped if another one has been plugged in meanwhile.
using DeckEvents = std::function<void(const std::vector<proto::Event>&)>;

void deck_usb_start(DeckEvents on_input, std::function<void(const proto::Model&)> on_attach);
void deck_usb_key(const proto::Model& m, int key, Jpeg&& j);
void deck_usb_strip(const proto::Model& m, int x, int w, Jpeg&& j);
void deck_usb_brightness(int percent);
Jpeg deck_usb_frame(int slot);      // last image: 0-31 keys, 32-35 dials, 36 whole strip or the Neo's screen
DeckInfo deck_usb_info();
uint32_t deck_usb_beat();            // ms since boot when the USB task was last seen alive, 0 = not started
