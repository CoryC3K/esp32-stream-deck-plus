#include "native.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr size_t MAX_MESSAGE = 1024;           // Home Assistant's are far smaller
enum Type : uint32_t {
  Hello = 1, HelloReply, Login, LoginReply, Bye, ByeReply, Ping, PingReply, DeviceInfo, DeviceInfoReply,
  List = 11, ListBinarySensor = 12, ListDone = 19, Subscribe = 20, BinarySensorState = 21,
  ListNumber = 49, NumberState = 50, NumberCommand = 51, ListButton = 61, ButtonCommand = 62,
};
enum Key : uint32_t { Brightness = 1, Deck, Restart };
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
// One 32-bit field of a received message, 0 if it isn't there.
uint32_t fixed(std::string_view s, uint32_t field) {
  uint32_t tag, n;
  while (varint(s, tag)) {
    switch (tag & 7) {
      case 0: if (!varint(s, n)) return 0; continue;
      case 1: n = 8; break;
      case 2: if (!varint(s, n)) return 0; break;
      case 5: n = 4; break;
      default: return 0;
    }
    if (n > s.size()) return 0;
    if (tag == (field << 3 | 5)) {
      uint32_t v = 0;
      for (int i = 0; i < 4; i++) v |= uint32_t(uint8_t(s[i])) << 8 * i;
      return v;
    }
    s.remove_prefix(n);
  }
  return 0;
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
    case List:
      send(out, ListNumber, Body().text(1, "brightness").fixed(2, Brightness).text(3, "Brightness").text(5, "mdi:brightness-6")
                                  .real(6, 5).real(7, 100).real(8, 1).num(10, Config).text(11, "%").num(12, 2));
      send(out, ListBinarySensor, Body().text(1, "deck").fixed(2, Deck).text(3, "Deck").text(5, "connectivity").num(9, Diagnostic));
      send(out, ListButton, Body().text(1, "restart").fixed(2, Restart).text(3, "Restart").num(7, Config).text(8, "restart"));
      send(out, ListDone);
      break;
    case Subscribe:
      subscribed_ = true;
      sent_any_ = false;
      break;
    case NumberCommand:
      if (fixed(body, 1) == Brightness) {
        const uint32_t u = fixed(body, 2);
        float v;
        memcpy(&v, &u, 4);
        if (std::isfinite(v)) hooks_.brightness((int)std::lround(std::clamp(v, 5.f, 100.f)));
      }
      break;
    case ButtonCommand: if (fixed(body, 1) == Restart) hooks_.restart(); break;
  }                                            // the rest is for things this device doesn't have
  return true;
}

void NativeApi::update(const State& s, std::string& out) {
  const bool settled = s == last_;
  last_ = s;
  if (!subscribed_ || (sent_any_ && (!settled || s == sent_))) return;
  if (!sent_any_ || s.brightness != sent_.brightness) send(out, NumberState, Body().fixed(1, Brightness).real(2, s.brightness));
  if (!sent_any_ || s.deck != sent_.deck) send(out, BinarySensorState, Body().fixed(1, Deck).num(2, s.deck));
  sent_ = s;
  sent_any_ = true;
}
