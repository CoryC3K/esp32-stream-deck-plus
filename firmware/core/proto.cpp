#include "proto.h"
#include <cstring>

namespace proto {
// Product IDs and sizes: docs.elgato.com/streamdeck/hid, python-elgato-streamdeck and node-elgato-stream-deck.
static constexpr Model MODELS[] = {
    {PID_PLUS, "Stream Deck +", 4, 2, 120, Model::Main, DIALS},
    {0x0080, "Stream Deck MK.2", 5, 3, 72},
    {0x00A5, "Stream Deck MK.2 Scissor Keys", 5, 3, 72},
    {0x006D, "Stream Deck V2", 5, 3, 72},
    {0x00B9, "Stream Deck Module 15", 5, 3, 72},
    {0x006C, "Stream Deck XL", 8, 4, 96},
    {0x008F, "Stream Deck XL V2", 8, 4, 96},
    {0x00BA, "Stream Deck Module 32", 8, 4, 96},
    {0x009A, "Stream Deck Neo", 4, 2, 96, Model::Main, 0, 2, 248, 58},
    {0x0063, "Stream Deck Mini", 3, 2, 80, Model::Mini},
    {0x0090, "Stream Deck Mini MK.2", 3, 2, 80, Model::Mini},
    {0x00B3, "Stream Deck Mini Discord", 3, 2, 80, Model::Mini},
    {0x00B8, "Stream Deck Module 6", 3, 2, 80, Model::Mini},
    {0x0060, "Stream Deck (first version)", 5, 3, 72, Model::First},
};
const Model& plus() { return MODELS[0]; }
const Model* find_model(uint16_t pid) {
  for (auto& m : MODELS) if (m.pid == pid) return &m;
  return nullptr;
}
// The first Stream Deck counts each row from the right.
static int wire_key(const Model& m, int key) {
  return m.wire == Model::First ? key - key % m.cols + m.cols - 1 - key % m.cols : key;
}

void Decoder::feed(const uint8_t* d, size_t n, std::vector<Event>& out) {
  const Model& m = *model_;
  if (n < 5 || d[0] != 0x01) return;
  auto u16 = [&](size_t i) { return i + 1 < n ? d[i] | (d[i + 1] << 8) : 0; };
  // Bit i of `last` is what s[i] said before. Returns the bits that changed.
  auto edges = [](const uint8_t* s, int count, uint64_t& last) {
    uint64_t now = 0;
    for (int i = 0; i < count; i++) now |= (uint64_t)(s[i] != 0) << i;
    const uint64_t changed = now ^ last;
    last = now;
    return changed;
  };
  const size_t head = m.wire == Model::Main ? 4 : 1;       // the older ones have no command byte
  if (m.wire != Model::Main || d[1] == 0x00) {
    const int count = m.keys() + m.touch;
    if (n < head + count) return;
    const uint64_t changed = edges(d + head, count, keys_);
    for (int i = 0; i < m.keys(); i++) {
      const int w = wire_key(m, i);
      if (!(changed >> w & 1)) continue;
      Event e{keys_ >> w & 1 ? Event::KeyDown : Event::KeyUp};
      e.index = i;
      out.push_back(e);
    }
    for (int t = 0; t < m.touch; t++) {                    // the same as a swipe on the Stream Deck +
      const int w = m.keys() + t;
      if (!(changed >> w & 1) || !(keys_ >> w & 1)) continue;
      Event e{Event::Swipe};
      (t ? e.x : e.x2) = STRIP_W;
      out.push_back(e);
    }
    return;
  }
  if (!m.dials) return;
  switch (d[1]) {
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
      if (d[4] == 0) {
        const uint64_t changed = edges(d + 5, DIALS, dials_);
        for (int i = 0; i < DIALS; i++)
          if (changed >> i & 1) {
            Event e{dials_ >> i & 1 ? Event::DialDown : Event::DialUp};
            e.index = i;
            out.push_back(e);
          }
      } else if (d[4] == 1)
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

static bool page_of(uint8_t* out, size_t report, size_t head, size_t cap, const uint8_t* img, size_t len, unsigned page, size_t& n, bool& last) {
  const size_t off = page * cap;
  if (off >= len) return false;
  n = len - off < cap ? len - off : cap;
  last = off + n == len;
  memset(out, 0, report);
  memcpy(out + head, img + off, n);
  return true;
}
static size_t short_page(uint8_t* o, uint8_t command, int key, const uint8_t* jpg, size_t len, unsigned page) {
  size_t n; bool last;
  if (!page_of(o, OUT_REPORT, 8, OUT_REPORT - 8, jpg, len, page, n, last)) return 0;
  const uint8_t h[8] = {2, command, (uint8_t)key, last, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)page, (uint8_t)(page >> 8)};
  memcpy(o, h, 8);
  return OUT_REPORT;
}
size_t key_page(const Model& m, uint8_t* o, int key, const uint8_t* img, size_t len, unsigned page) {
  if (m.wire == Model::Main) return short_page(o, 7, key, img, len, page);
  // The first Stream Deck takes an image in two halves, counted from 1.
  const bool first = m.wire == Model::First;
  const size_t report = first ? MAX_REPORT : OUT_REPORT, cap = first ? (len + 1) / 2 : OUT_REPORT - 16;
  size_t n; bool last;
  if (cap > report - 16 || !page_of(o, report, 16, cap, img, len, page, n, last)) return 0;
  const uint8_t h[6] = {2, 1, (uint8_t)(page + first), 0, last, (uint8_t)(wire_key(m, key) + 1)};
  memcpy(o, h, 6);
  return report;
}
size_t bar_page(uint8_t* o, const uint8_t* jpg, size_t len, unsigned page) { return short_page(o, 0x0B, 0, jpg, len, page); }
size_t strip_page(uint8_t* o, int x, int w, const uint8_t* jpg, size_t len, unsigned page) {
  size_t n; bool last;
  if (!page_of(o, OUT_REPORT, 16, OUT_REPORT - 16, jpg, len, page, n, last)) return 0;
  const uint8_t h[16] = {2, 0x0C, (uint8_t)x, (uint8_t)(x >> 8), 0, 0, (uint8_t)w, (uint8_t)(w >> 8), STRIP_H, 0,
                         last, (uint8_t)page, (uint8_t)(page >> 8), (uint8_t)n, (uint8_t)(n >> 8), 0};
  memcpy(o, h, 16);
  return OUT_REPORT;
}
size_t brightness(const Model& m, uint8_t* o, int pct) {
  const uint8_t p = pct < 0 ? 0 : pct > 100 ? 100 : pct;
  memset(o, 0, FEATURE_REPORT);
  if (m.wire == Model::Main) {
    o[0] = 3; o[1] = 8; o[2] = p;
    return FEATURE_REPORT;
  }
  const uint8_t h[6] = {5, 0x55, 0xAA, 0xD1, 1, p};
  memcpy(o, h, 6);
  return 17;
}

bool find_pipes(uint8_t* p, size_t left, Pipes& r, bool first) {
  bool hid = false;
  r = {};
  while (left >= 2 && p[0] >= 2 && p[0] <= left) {
    if (p[1] == 4 && p[0] >= 9) {                      // interface
      if (r.in && r.out) break;
      hid = p[5] == 3 && p[3] == 0;                    // HID, default setting
      if (hid) { r = {}; r.iface = p[2]; }
    } else if (hid && p[1] == 5 && p[0] >= 7 && (p[3] & 3) == 3) {  // interrupt endpoint
      uint16_t mps = (p[4] | p[5] << 8) & 0x7FF;
      const bool in = p[2] & 0x80;
      if (mps > 64 && in == first) { p[4] = 64; p[5] = 0; mps = 64; }
      if (in) { r.in = p[2]; r.in_mps = mps; }
      else { r.out = p[2]; r.out_mps = mps; }
    }
    left -= p[0];
    p += p[0];
  }
  return r.in && r.out && r.in_mps && r.in_mps <= 512;
}
}  // namespace proto
