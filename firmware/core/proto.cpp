#include "proto.h"
#include <cstring>

namespace proto {
void Decoder::feed(const uint8_t* d, size_t n, std::vector<Event>& out) {
  if (n < 5 || d[0] != 0x01) return;
  auto u16 = [&](size_t i) { return i + 1 < n ? d[i] | (d[i + 1] << 8) : 0; };
  auto edges = [&](const uint8_t* s, int count, uint8_t& last, Event::Type down, Event::Type up) {
    for (int i = 0; i < count; i++) {
      bool now = s[i] != 0, was = last >> i & 1;
      if (now == was) continue;
      last ^= 1 << i;
      Event e{now ? down : up};
      e.index = i;
      out.push_back(e);
    }
  };
  switch (d[1]) {
    case 0x00:
      if (n >= 4 + KEYS) edges(d + 4, KEYS, keys_, Event::KeyDown, Event::KeyUp);
      break;
    case 0x02: {
      if (n < 10) break;
      Event e{d[4] == 1 ? Event::Tap : d[4] == 2 ? Event::LongTap : Event::Swipe};
      if (d[4] < 1 || d[4] > 3 || (d[4] == 3 && n < 14)) break;
      e.x = u16(6);
      e.x2 = d[4] == 3 ? u16(10) : e.x;
      e.index = e.x / (STRIP_W / DIALS);
      if (e.index < DIALS) out.push_back(e);
      break;
    }
    case 0x03:
      if (n < 5 + DIALS) break;
      if (d[4] == 0) edges(d + 5, DIALS, dials_, Event::DialDown, Event::DialUp);
      else if (d[4] == 1)
        for (int i = 0; i < DIALS; i++)
          if (d[5 + i]) {
            Event e{Event::DialTurn};
            e.index = i;
            e.value = (int8_t)d[5 + i];
            out.push_back(e);
          }
      break;
  }
}

static bool page_of(uint8_t* out, size_t head, const uint8_t* jpg, size_t len, unsigned page, size_t& n, bool& last) {
  const size_t cap = OUT_REPORT - head, off = page * cap;
  if (off >= len) return false;
  n = len - off < cap ? len - off : cap;
  last = off + n == len;
  memset(out, 0, OUT_REPORT);
  memcpy(out + head, jpg + off, n);
  return true;
}
bool key_page(uint8_t* o, int key, const uint8_t* jpg, size_t len, unsigned page) {
  size_t n; bool last;
  if (!page_of(o, 8, jpg, len, page, n, last)) return false;
  const uint8_t h[8] = {2, 7, (uint8_t)key, last, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)page, (uint8_t)(page >> 8)};
  memcpy(o, h, 8);
  return true;
}
bool strip_page(uint8_t* o, int x, int w, const uint8_t* jpg, size_t len, unsigned page) {
  size_t n; bool last;
  if (!page_of(o, 16, jpg, len, page, n, last)) return false;
  const uint8_t h[16] = {2, 0x0C, (uint8_t)x, (uint8_t)(x >> 8), 0, 0, (uint8_t)w, (uint8_t)(w >> 8), STRIP_H, 0,
                         last, (uint8_t)page, (uint8_t)(page >> 8), (uint8_t)n, (uint8_t)(n >> 8), 0};
  memcpy(o, h, 16);
  return true;
}
void brightness(uint8_t* o, int pct) {
  memset(o, 0, FEATURE_REPORT);
  o[0] = 3; o[1] = 8; o[2] = pct < 0 ? 0 : pct > 100 ? 100 : pct;
}

bool find_pipes(uint8_t* p, size_t left, Pipes& r) {
  bool hid = false;
  r = {};
  while (left >= 2 && p[0] >= 2 && p[0] <= left) {
    if (p[1] == 4 && p[0] >= 9) {                      // interface
      if (r.in && r.out) break;
      hid = p[5] == 3 && p[3] == 0;                    // HID, default setting
      if (hid) { r = {}; r.iface = p[2]; }
    } else if (hid && p[1] == 5 && p[0] >= 7 && (p[3] & 3) == 3) {  // interrupt endpoint
      uint16_t mps = (p[4] | p[5] << 8) & 0x7FF;
      if (p[2] & 0x80) { r.in = p[2]; r.in_mps = mps; }
      else {
        if (mps > 64) { p[4] = 64; p[5] = 0; mps = 64; }
        r.out = p[2]; r.out_mps = mps;
      }
    }
    left -= p[0];
    p += p[0];
  }
  return r.in && r.out && r.in_mps && r.in_mps <= 512;
}
}  // namespace proto
