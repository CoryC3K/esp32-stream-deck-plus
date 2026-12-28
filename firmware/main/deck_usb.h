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
using DeckEvents = std::function<void(const std::vector<proto::Event>&)>;

void deck_usb_start(DeckEvents on_input, std::function<void()> on_attach);
void deck_usb_key(int key, Jpeg&& j);
void deck_usb_strip(int x, int w, Jpeg&& j);
void deck_usb_brightness(int percent);
Jpeg deck_usb_frame(int slot);      // last image: 0-7 keys, 8-11 dials, 12 whole strip
DeckInfo deck_usb_info();
