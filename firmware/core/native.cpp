#include "native.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr uint32_t SLOW = 60000;               // ms
constexpr size_t MAX_MESSAGE = 1024;           // Home Assistant's are far smaller
enum Type : uint32_t {
  Hello = 1, HelloReply, Login, LoginReply, Bye, ByeReply, Ping, PingReply, DeviceInfo, DeviceInfoReply,
  List = 11, ListBinarySensor = 12, ListSensor = 16, ListSwitch = 17, ListDone = 19, Subscribe = 20, BinarySensorState = 21,
  SensorState = 25, SwitchState = 26, SwitchCommand = 33, GetTime = 36, Time = 37,
  ListNumber = 49, NumberState = 50, NumberCommand = 51, ListButton = 61, ButtonCommand = 62,
  ListSelect = 52, SelectState = 53, SelectCommand = 54,
};
enum Key : uint32_t { Brightness = 1, Deck, Restart, Screen, Page, Signal, Started, UsbErrors };
enum Category { Config = 1, Diagnostic = 2 };

void varint(std::string& s, uint32_t v) {
  for (; v > 127; v >>= 7) s += char(v | 128);
  s += char(v);
}
bool varint(std::string_view& s, uint32_t& v) {
  v = 0;
  for (size_t i = 0; i < s.size() && i < 5; i++) {
    v |= uint32_t(s[i] & 127) << 7 * i;
    if (!(s[i] & 128)) { s.remove_prefix(i + 1); return true; }
  }
  return false;
}
// A protobuf message being written. Fields that are 0 or empty are left out.
struct Body {
  std::string s;
  Body& num(int f, uint32_t v) { if (v) { varint(s, f << 3); varint(s, v); } return *this; }
  Body& text(int f, std::string_view v) { if (!v.empty()) { varint(s, f << 3 | 2); varint(s, v.size()); s += v; } return *this; }
  Body& fixed(int f, uint32_t v) {
    if (v) { varint(s, f << 3 | 5); for (int i = 0; i < 4; i++) s += char(v >> 8 * i); }
    return *this;
  }
  Body& real(int f, float v) { uint32_t u; memcpy(&u, &v, 4); return fixed(f, u); }
};
void send(std::string& out, Type t, const Body& b = {}) {
  out += '\0';                                 // 0: not encrypted
  varint(out, b.s.size());
  varint(out, t);
  out += b.s;
}
// One field of a received message, "" if it isn't there. Numbers come as their bytes in the message.
std::string_view find(std::string_view s, uint32_t field) {
  uint32_t tag, n;
  while (varint(s, tag)) {
    switch (tag & 7) {
      case 0: {
        const std::string_view from = s;
        if (!varint(s, n)) return {};
        if (tag == field << 3) return from.substr(0, from.size() - s.size());
        continue;
      }
      case 1: n = 8; break;
      case 2: if (!varint(s, n)) return {}; break;
      case 5: n = 4; break;
      default: return {};
    }
    if (n > s.size()) return {};
    if (tag >> 3 == field) return s.substr(0, n);
    s.remove_prefix(n);
  }
  return {};
}
uint32_t fixed(std::string_view s, uint32_t field) {
  const std::string_view b = find(s, field);
  if (b.size() != 4) return 0;
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) v |= uint32_t(uint8_t(b[i])) << 8 * i;
  return v;
}
}  // namespace

bool NativeApi::feed(const char* d, size_t n, std::string& out) {
  in_.append(d, n);
  std::string_view s = in_;
  while (!s.empty()) {
    if (s[0]) return false;                    // it wants encryption, or is something else altogether
    std::string_view m = s.substr(1);
    uint32_t size, type;
    if (!varint(m, size) || !varint(m, type)) { if (s.size() > 11) return false; break; }
    if (size > MAX_MESSAGE) return false;
    if (m.size() < size) break;
    if (!message(type, m.substr(0, size), out)) return false;
    s = m.substr(size);
  }
  in_.erase(0, in_.size() - s.size());
  return true;
}

bool NativeApi::message(uint32_t type, std::string_view body, std::string& out) {
  if (!greeted_ && type != Hello) return false;
  switch (type) {
    case Hello:
      greeted_ = true;
      send(out, HelloReply, Body().num(1, 1).num(2, 10).text(3, "esp32-stream-deck-plus " + info_.version).text(4, info_.name));
      break;
    case Login: send(out, LoginReply); break;  // there is no password
    case Bye: send(out, ByeReply); return false;
    case Ping: send(out, PingReply); break;
    case DeviceInfo:
      // 10 is the port of the deck's own page, which Home Assistant links to as "Visit".
      send(out, DeviceInfoReply, Body().text(2, info_.name).text(3, info_.mac).text(4, info_.version).text(6, info_.model)
                                       .num(10, 80).text(12, "esp32-stream-deck-plus").text(13, "Stream Deck"));
      break;
    case List: {
      send(out, ListSwitch, Body().text(1, "screen").fixed(2, Screen).text(3, "Screen").text(5, "mdi:monitor"));
      if (!info_.pages.empty()) {
        Body b;
        b.text(1, "page").fixed(2, Page).text(3, "Page").text(5, "mdi:view-grid");
        for (auto& p : info_.pages) b.text(6, p);
        send(out, ListSelect, b);
      }
      send(out, ListNumber, Body().text(1, "brightness").fixed(2, Brightness).text(3, "Brightness").text(5, "mdi:brightness-6")
                                  .real(6, 5).real(7, 100).real(8, 1).num(10, Config).text(11, "%").num(12, 2));
      send(out, ListBinarySensor, Body().text(1, "deck").fixed(2, Deck).text(3, "Deck").text(5, "connectivity").num(9, Diagnostic));
      send(out, ListButton, Body().text(1, "restart").fixed(2, Restart).text(3, "Restart").num(7, Config).text(8, "restart"));
      send(out, ListSensor, Body().text(1, "wi-fi_signal").fixed(2, Signal).text(3, "Wi-Fi signal").text(6, "dBm")
                                  .text(9, "signal_strength").num(10, 1).num(13, Diagnostic));
      send(out, ListSensor, Body().text(1, "last_restart").fixed(2, Started).text(3, "Last restart").text(9, "timestamp").num(13, Diagnostic));
      send(out, ListSensor, Body().text(1, "usb_errors").fixed(2, UsbErrors).text(3, "USB errors").text(5, "mdi:usb-port")
                                  .num(10, 2).num(13, Diagnostic));
      send(out, ListDone);
      break;
    }
    case Subscribe:
      subscribed_ = true;
      sent_any_ = false;
      send(out, GetTime);
      break;
    case NumberCommand:
      if (fixed(body, 1) == Brightness) {
        const uint32_t u = fixed(body, 2);
        float v;
        memcpy(&v, &u, 4);
        if (std::isfinite(v)) hooks_.brightness((int)std::lround(std::clamp(v, 5.f, 100.f)));
      }
      break;
    case SwitchCommand: {
      const std::string_view on = find(body, 2);
      if (fixed(body, 1) == Screen) hooks_.screen(on.size() == 1 && on[0]);
      break;
    }
    case SelectCommand:
      if (fixed(body, 1) != Page) break;
      for (size_t i = 0; i < info_.pages.size(); i++) if (info_.pages[i] == find(body, 2)) hooks_.page(i);
      break;
    case Time: if (const uint32_t t = fixed(body, 1); t > 1700000000) hooks_.clock(t); break;
    case ButtonCommand: if (fixed(body, 1) == Restart) hooks_.restart(); break;
  }                                            // the rest is for things this device doesn't have
  return true;
}

bool NativeApi::update(const State& now, uint32_t ms, std::string& out) {
  if (!subscribed_) return true;
  if (now.pages_rev != info_.pages_rev) return false;
  const bool first = !sent_any_, slow = first || ms - slow_at_ >= SLOW;
  State s = now;
  if (!slow) { s.rssi = sent_.rssi; s.usb_errors = sent_.usb_errors; }
  const bool settled = s == last_;
  last_ = s;
  if (!first && (!settled || s == sent_)) return true;
  if (slow) slow_at_ = ms;
  auto number = [&](Type t, Key k, float v, bool missing = false) { send(out, t, Body().fixed(1, k).real(2, v).num(3, missing)); };
  if (first || s.brightness != sent_.brightness) number(NumberState, Brightness, s.brightness);
  if (first || s.deck != sent_.deck) send(out, BinarySensorState, Body().fixed(1, Deck).num(2, s.deck));
  if (first || s.screen != sent_.screen) send(out, SwitchState, Body().fixed(1, Screen).num(2, s.screen));
  if ((first || s.page != sent_.page) && s.page < (int)info_.pages.size()) send(out, SelectState, Body().fixed(1, Page).text(2, info_.pages[s.page]));
  if (first || s.rssi != sent_.rssi) number(SensorState, Signal, s.rssi, !s.rssi);
  if (first || s.usb_errors != sent_.usb_errors) number(SensorState, UsbErrors, s.usb_errors);
  if (first || s.started != sent_.started) number(SensorState, Started, s.started, !s.started);
  sent_ = s;
  sent_any_ = true;
  return true;
}
