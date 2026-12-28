#include "render.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "stb_truetype.h"
extern "C" int stbi_write_jpg_to_func(void (*)(void*, void*, int), void*, int, int, int, const void*, int);

static stbtt_fontinfo text_font, icon_font;
static const char* icon_table;
static size_t icon_table_len;

bool render_init(const uint8_t* t, const uint8_t* i, const char* icons, size_t n) {
  icon_table = icons;
  icon_table_len = n;
  return stbtt_InitFont(&text_font, t, 0) && stbtt_InitFont(&icon_font, i, 0);
}

static int icon_codepoint(const std::string& name) {  // binary search over sorted lines
  size_t lo = 0, hi = icon_table_len;
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    while (mid > lo && icon_table[mid - 1] != '\n') mid--;
    const char* line = icon_table + mid;
    const char* end = (const char*)memchr(line, '\n', icon_table_len - mid);
    if (!end) return 0;
    const char* sp = (const char*)memchr(line, ' ', end - line);
    if (!sp) return 0;
    int c = name.compare(0, std::string::npos, line, sp - line);
    if (c == 0) return strtol(sp + 1, nullptr, 16);
    if (c < 0) hi = mid;
    else lo = end + 1 - icon_table;
  }
  return 0;
}

static std::vector<int> decode(const std::string& s) {
  std::vector<int> v;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    int n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    int cp = n == 1 ? c : c & (0xFF >> (n + 1));
    for (int j = 1; j < n && i + j < s.size(); j++) cp = cp << 6 | (s[i + j] & 0x3F);
    v.push_back(cp);
    i += n;
  }
  return v;
}

namespace {
struct Canvas {
  int w, h;
  std::vector<uint8_t> px;
  Canvas(int w_, int h_, uint32_t bg) : w(w_), h(h_), px(w_ * h_ * 3) { rect(0, 0, w, h, bg); }
  void rect(int x0, int y0, int x1, int y1, uint32_t c) {
    for (int y = std::max(0, y0); y < std::min(h, y1); y++)
      for (int x = std::max(0, x0); x < std::min(w, x1); x++) put(x, y, c, 255);
  }
  void put(int x, int y, uint32_t c, int a) {
    uint8_t* p = &px[(y * w + x) * 3];
    for (int i = 0; i < 3; i++) {
      int v = c >> (16 - 8 * i) & 255;
      p[i] += (v - p[i]) * a / 255;
    }
  }
  void glyph(const stbtt_fontinfo& f, int g, float scale, float x, float baseline, uint32_t c) {
    int gw, gh, ox, oy;
    float fx = x - std::floor(x);
    uint8_t* bmp = stbtt_GetGlyphBitmapSubpixel(&f, scale, scale, fx, 0, g, &gw, &gh, &ox, &oy);
    if (!bmp) return;
    int bx = (int)std::floor(x) + ox, by = (int)std::lround(baseline) + oy;
    for (int r = 0; r < gh; r++)
      for (int q = 0; q < gw; q++) {
        int X = bx + q, Y = by + r, a = bmp[r * gw + q];
        if (a && X >= 0 && Y >= 0 && X < w && Y < h) put(X, Y, c, a);
      }
    stbtt_FreeBitmap(bmp, nullptr);
  }
  // Centres what is actually drawn. Many MDI glyphs have a stray point at the origin, so their
  // stated box is wider than the picture.
  void centred(const stbtt_fontinfo& f, int g, float scale, float cx, float cy, uint32_t c) {
    int gw, gh, ox, oy;
    uint8_t* bmp = stbtt_GetGlyphBitmap(&f, scale, scale, g, &gw, &gh, &ox, &oy);
    if (!bmp) return;
    int x0 = gw, x1 = -1, y0 = gh, y1 = -1;
    for (int r = 0; r < gh; r++)
      for (int q = 0; q < gw; q++)
        if (bmp[r * gw + q] > 32) x0 = std::min(x0, q), x1 = std::max(x1, q), y0 = std::min(y0, r), y1 = std::max(y1, r);
    const int bx = std::lround(cx - (x0 + x1 + 1) / 2.f), by = std::lround(cy - (y0 + y1 + 1) / 2.f);
    for (int r = 0; r < gh; r++)
      for (int q = 0; q < gw; q++) {
        int X = bx + q, Y = by + r, a = bmp[r * gw + q];
        if (a && X >= 0 && Y >= 0 && X < w && Y < h) put(X, Y, c, a);
      }
    stbtt_FreeBitmap(bmp, nullptr);
  }
  Jpeg jpeg() const {
    Jpeg out;
    out.reserve(w * h / 3);
    stbi_write_jpg_to_func([](void* ctx, void* d, int n) {
      auto* o = (Jpeg*)ctx;
      o->insert(o->end(), (uint8_t*)d, (uint8_t*)d + n);
    }, &out, w, h, 3, px.data(), 90);
    return out;
  }
};

float width(const std::vector<int>& t, float px) {
  float s = stbtt_ScaleForPixelHeight(&text_font, px), w = 0;
  for (int cp : t) {
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&text_font, cp, &adv, &lsb);
    w += adv * s;
  }
  return w;
}
void line(Canvas& c, std::vector<int> t, float px, float cx, float baseline, float max_w, uint32_t col) {
  if (width(t, px) > max_w) {
    while (!t.empty() && width(t, px) + width({0x2026}, px) > max_w) t.pop_back();
    while (!t.empty() && t.back() == ' ') t.pop_back();
    t.push_back(0x2026);
  }
  float s = stbtt_ScaleForPixelHeight(&text_font, px), x = cx - width(t, px) / 2;
  for (int cp : t) {
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&text_font, cp, &adv, &lsb);
    c.glyph(text_font, stbtt_FindGlyphIndex(&text_font, cp), s, x, baseline, col);
    x += adv * s;
  }
}
// One line if it fits, otherwise the most even split into two.
std::vector<std::vector<int>> wrap(const std::string& s, float px, float max_w) {
  auto t = decode(s);
  auto nl = std::find(t.begin(), t.end(), '\n');
  if (nl != t.end()) return {{t.begin(), nl}, {nl + 1, t.end()}};
  if (width(t, px) <= max_w) return {t};
  size_t best = 0;
  float best_w = 1e9f;
  for (size_t i = 1; i + 1 < t.size(); i++)
    if (t[i] == ' ') {
      float w = std::max(width({t.begin(), t.begin() + i}, px), width({t.begin() + i + 1, t.end()}, px));
      if (w < best_w) best_w = w, best = i;
    }
  if (!best) return {t};
  return {{t.begin(), t.begin() + best}, {t.begin() + best + 1, t.end()}};
}
}  // namespace

Jpeg render_key(const KeyLook& k) {
  Canvas c(120, 120, k.bg);
  float px = 22;
  auto lines = wrap(k.label, px, 112);
  auto widest = [&] { float w = 0; for (auto& l : lines) w = std::max(w, width(l, px)); return w; };
  while (px > 17 && widest() > 112) { px -= 1; lines = wrap(k.label, px, 112); }
  const bool icon = !k.icon.empty(), has_value = !k.value.empty(), label = !k.label.empty();
  const float lh = px * 0.95f, block = lh * lines.size();
  float base;
  if (icon || has_value) {
    base = 113 - block + lh * 0.8f;
    float room = label ? 113 - block : 120;              // space above the label
    if (has_value) {
      float vp = 34;
      auto v = decode(k.value);
      while (vp > 18 && width(v, vp) > 112) vp -= 2;
      line(c, v, vp, 60, room / 2 + vp * 0.3f, 112, k.icon_fg);
    } else if (int cp = icon_codepoint(k.icon)) {
      float size = std::min(room - 8, 76.f), s = stbtt_ScaleForPixelHeight(&icon_font, size);
      c.centred(icon_font, stbtt_FindGlyphIndex(&icon_font, cp), s, 60, room / 2 + 2, k.icon_fg);
    }
  } else {
    base = 60 - block / 2 + lh * 0.8f;
  }
  if (label)
    for (size_t i = 0; i < lines.size(); i++) line(c, lines[i], px, 60, base + lh * i, 114, k.fg);
  return c.jpeg();
}

uint32_t hue_rgb(int hue) {
  auto part = [&](int shift) {
    const int k = (hue + shift) % 360;     // distance around the circle
    return std::clamp(255 * (std::abs(k - 180) - 60) / 60, 0, 255);
  };
  return part(0) << 16 | part(240) << 8 | part(120);
}

uint32_t white_rgb(int p) {
  static constexpr int warm[] = {255, 138, 40}, mid[] = {255, 236, 214}, cool[] = {150, 195, 255};
  const bool low = p < 55;
  uint32_t r = 0;
  for (int c = 0; c < 3; c++) {
    const int a = low ? warm[c] : mid[c], b = low ? mid[c] : cool[c];
    r = r << 8 | (uint32_t)(a + (b - a) * (low ? p : p - 55) / (low ? 55 : 45));
  }
  return r;
}

Jpeg render_dial(const DialLook& d) {
  Canvas c(200, 100, 0);
  if (!d.label.empty()) {
    float px = 25;
    auto t = decode(d.label);
    while (px > 19 && width(t, px) > 188) px -= 1;
    line(c, t, px, 100, 32, 188, d.fg);
    line(c, decode(d.value), 28, 100, 64, 188, d.fg);
    if (d.rainbow || d.whites) {
      const bool live = d.whites ? d.white_at >= 0 : d.hue >= 0;
      for (int x = 20; x < 180; x++) {
        const uint32_t c0 = d.whites ? white_rgb((x - 20) * 100 / 159) : hue_rgb((x - 20) * 359 / 159);
        c.rect(x, 78, x + 1, 91, live ? c0 : c0 >> 2 & 0x3F3F3F);
      }
      if (live) {
        const int x = 20 + (d.whites ? d.white_at * 159 / 100 : d.hue * 159 / 359);
        c.rect(x - 5, 73, x + 6, 96, 0x000000);
        c.rect(x - 3, 75, x + 4, 94, 0xFFFFFF);
      }
    } else if (d.percent >= 0) {
      c.rect(24, 80, 176, 87, 0x303030);
      c.rect(24, 80, 24 + 152 * std::min(d.percent, 100) / 100, 87, d.fg);
    }
  }
  return c.jpeg();
}

// Embers rise from a warm glow while the heat runs, snow falls through a cold one while it cools.
Jpeg render_climate(const ClimateLook& d) {
  Canvas c(200, 100, 0);
  if (d.flow) {
    const bool heat = d.flow > 0;
    for (int y = 0; y < 100; y++) {
      const int a = heat ? y * y * 130 / 10000 : (99 - y) * (99 - y) * 130 / 10000;
      for (int x = 0; x < 200; x++) c.put(x, y, heat ? 0xE04A00 : 0x0A6CD8, a);
    }
    for (int i = 0; i < 24; i++) {
      const int speed = 3 + i * 7 % 5, along = (i * 37 + speed * (int)(d.frame % 11000)) % 110;   // 0 to 109 px travelled
      const int y = heat ? 102 - along : along - 5;
      const int x = (i * 53 + 11) % 196 + std::lround(3 * std::sin((along + i * 20) * 0.09f));
      const int a = 60 + 180 * (110 - along) / 110, r = 1 + i % 2;
      for (int v = -r; v <= r; v++)
        for (int u = -r; u <= r; u++)
          if (std::abs(u) + std::abs(v) <= r && x + u >= 0 && x + u < 200 && y + v >= 0 && y + v < 100)
            c.put(x + u, y + v, heat ? (i % 3 ? 0xFF8A1E : 0xFFD257) : 0xD8EEFF, u || v ? a * 2 / 3 : a);
    }
  }
  const auto status = decode(d.status);
  const int cp = icon_codepoint(d.icon);
  const float left = 100 - (width(status, 21) + (cp ? 24 : 0)) / 2;
  if (cp) c.centred(icon_font, stbtt_FindGlyphIndex(&icon_font, cp), stbtt_ScaleForPixelHeight(&icon_font, 21), left + 9, 14, d.color);
  line(c, status, 21, left + (cp ? 24 : 0) + width(status, 21) / 2, 21, 196, d.color);
  auto reading = [&](const std::string& s, const char* name, float x, uint32_t col) {
    line(c, decode(s.empty() ? "--" : s), 44, x, 59, 92, col);
    line(c, decode(name), 16, x, 75, 92, 0xC8C8C8);
  };
  reading(d.now, "Now", 52, 0xFFFFFF);
  reading(d.set, "Set", 148, d.set.empty() ? 0x9A9A9A : d.color);
  // The scale stays centred on the reading, so the coloured part is how far there is to go.
  c.rect(12, 86, 188, 91, 0x484848);
  auto at = [](float f) { return 12 + (int)std::lround(std::clamp(f, 0.f, 1.f) * 176); };
  if (d.now_at >= 0 && d.set_at >= 0) c.rect(std::min(at(d.now_at), at(d.set_at)), 86, std::max(at(d.now_at), at(d.set_at)), 91, d.color);
  if (d.now_at >= 0) c.rect(at(d.now_at) - 2, 82, at(d.now_at) + 2, 95, 0xFFFFFF);
  if (d.set_at >= 0)
    for (int v = -6; v <= 6; v++)
      for (int u = -6; u <= 6; u++)
        if (u * u + v * v <= 38) {
          const int x = at(d.set_at) + u, y = 88 + v;
          c.put(x, y, u * u + v * v <= 20 ? d.color : 0x000000, 255);
        }
  return c.jpeg();
}

static uint32_t mix(uint32_t a, uint32_t b, float t) {
  uint32_t r = 0;
  for (int s : {16, 8, 0}) {
    const int x = a >> s & 255, y = b >> s & 255;
    r |= (uint32_t)std::lround(x + (y - x) * std::clamp(t, 0.f, 1.f)) << s;
  }
  return r;
}
static constexpr uint32_t BOOT_BLUE = 0x1E8CFF, BOOT_AMBER = 0xFFB43C, BOOT_RED = 0xFF5340;

Jpeg render_boot_step(const BootStep& b, unsigned frame) {
  const bool active = b.state == BootStep::Active;
  const uint32_t col = b.state == BootStep::Done ? BOOT_AMBER : b.state == BootStep::Failed ? BOOT_RED : active ? BOOT_BLUE : 0x5A5A5A;
  Canvas c(120, 120, 0);
  // A glow behind the icon. It breathes on the step that is being worked on.
  const float glow = b.state == BootStep::Waiting ? 0 : active ? 0.34f + 0.2f * std::sin(frame * 1.2f) : 0.34f;
  if (glow > 0)
    for (int y = 0; y < 120; y++)
      for (int x = 0; x < 120; x++) {
        const float d2 = ((x - 60) * (x - 60) + (y - 48) * (y - 48)) / 4200.f;
        if (d2 < 1) c.put(x, y, col, 255 * glow * (1 - d2) * (1 - d2));
      }
  if (int cp = icon_codepoint(b.icon))
    c.centred(icon_font, stbtt_FindGlyphIndex(&icon_font, cp), stbtt_ScaleForPixelHeight(&icon_font, 62), 60, 48, b.state == BootStep::Waiting ? col : mix(col, 0xFFFFFF, 0.45f));
  float px = 18;
  const auto label = decode(b.label);
  while (px > 14 && width(label, px) > 116) px -= 0.5f;
  line(c, label, px, 60, 107, 117, b.state == BootStep::Waiting ? 0x8A8A8A : 0xFFFFFF);
  return c.jpeg();
}
Jpeg render_boot_wave(int key, float progress, bool failed, unsigned frame) {
  Canvas c(120, 120, 0);
  // One wave runs through all four keys. The gap between two keys is about two bars wide.
  for (int i = 0; i < 5; i++) {
    const int n = key * 7 + i;
    const float wave = 0.5f + 0.5f * std::sin(n * 0.52f - frame * 1.1f), swell = 0.5f + 0.5f * std::sin(n * 0.19f - frame * 0.45f + 1);
    const int half = failed ? 5 : 6 + std::lround(44 * wave * (0.45f + 0.55f * swell));
    const uint32_t col = failed ? mix(0x000000, BOOT_RED, 0.55f) : n / 26.f <= progress ? BOOT_AMBER : mix(0x0A3F9E, BOOT_BLUE, wave);
    const int x = 8 + i * 22;
    c.rect(x, 60 - half, x + 14, 60 + half, col);
    for (int y : {60 - half, 60 + half - 1}) for (int u : {x, x + 13}) c.rect(u, y, u + 1, y + 1, 0);   // softer corners
  }
  return c.jpeg();
}
Jpeg render_boot_strip(const std::string& title, const std::string& detail, float progress, bool failed) {
  Canvas c(800, 100, 0);
  line(c, decode(title), 32, 400, detail.empty() ? 54 : 37, 780, failed ? mix(BOOT_RED, 0xFFFFFF, 0.35f) : 0xFFFFFF);
  float px = 24;
  auto d = decode(detail);
  while (px > 18 && width(d, px) > 780) px -= 1;
  if (!detail.empty()) line(c, d, px, 400, 69, 780, 0xC8C8C8);
  c.rect(24, 86, 776, 92, 0x303030);
  c.rect(24, 86, 24 + std::lround(752 * std::clamp(progress, 0.f, 1.f)), 92, failed ? BOOT_RED : BOOT_AMBER);
  return c.jpeg();
}
Jpeg render_notice(const std::string& title, const std::string& detail) {
  Canvas c(800, 100, 0);
  line(c, decode(title), 32, 400, detail.empty() ? 60 : 42, 780, 0xFFFFFF);
  float px = 25;
  auto d = decode(detail);
  while (px > 18 && width(d, px) > 780) px -= 1;
  if (!detail.empty()) line(c, d, px, 400, 78, 780, 0xFFC45C);
  return c.jpeg();
}
