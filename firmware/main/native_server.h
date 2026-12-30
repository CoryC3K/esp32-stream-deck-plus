// Lets Home Assistant connect to the deck as an ESPHome device. See core/native.h.
#pragma once
#include <functional>
#include "native.h"
struct NativeServer {
  std::function<NativeApi::Info()> info;       // asked for at each connection
  std::function<NativeApi::State()> state;
  NativeApi::Hooks hooks;
};
void native_start(NativeServer s);
