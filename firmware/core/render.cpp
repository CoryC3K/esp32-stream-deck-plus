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
bool has_icon(const std::string& name) { return icon_codepoint(name); }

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

static uint32_t mix(uint32_t a, uint32_t b, float t) {
  uint32_t r = 0;
  for (int s : {16, 8, 0}) {
    const int x = a >> s & 255, y = b >> s & 255;
    r |= (uint32_t)std::lround(x + (y - x) * std::clamp(t, 0.f, 1.f)) << s;
  }
  return r;
}

// The theme's pictures, drawn and packed by assets/art. They stay in flash.
struct Art { int w, h; const uint8_t *colors, *pixels; };      // colors: 256 times red, green, blue, alpha
static std::vector<Art> arts;
static constexpr int WAVE_ART = 8, EGG_ART = 11, GRASS_ART = 17, MEADOW_ART = 18, DAISY_ART = 19, ICON_ART = 20, ARTS = 35;
static constexpr float EGG_SIZE = 0.75f;                        // the picture of an egg is larger than most places need
static const Art* art(int i) { return i >= 0 && i < (int)arts.size() ? &arts[i] : nullptr; }
bool render_art(const uint8_t* d, size_t n) {
  arts.clear();
  size_t at = 4;
  while (at + 4 <= n) {
    const int w = d[at] | d[at + 1] << 8, h = d[at + 2] | d[at + 3] << 8;
    if (at + 4 + 1024 + w * h > n) break;
    arts.push_back({w, h, d + at + 4, d + at + 4 + 1024});
    at += 4 + 1024 + w * h;
  }
  return arts.size() == ARTS;
}

// The theme's own icon for one of the usual ones. Without one, the usual symbol goes on an egg.
struct SpringIcon { int art; bool flip; };
static SpringIcon spring_icon(const std::string& name) {
  static constexpr struct { const char* start; int icon; bool flip; } list[] = {      // the first that fits
    {"floor-lamp", 1}, {"desk-lamp", 2}, {"ceiling-light", 2}, {"chandelier", 2}, {"sofa", 3}, {"image", 4}, {"outdoor-lamp", 5}, {"coach-lamp", 5},
    {"post-lamp", 5}, {"garage-open", 7}, {"garage", 6}, {"arrow-left", 9}, {"arrow-right", 9, true}, {"string-lights", 11}, {"led-strip", 11},
    {"light-strip", 11}, {"lightbulb", 10}, {"lamp", 0}, {"lava-lamp", 0}, {"piano", 12}};
  if (name == "power" || name == "power-standby") return {ICON_ART + 8, false};
  if (name == "fan") return {ICON_ART + 13, false};
  for (auto& l : list) if (name.rfind(l.start, 0) == 0 && name.find("-off") == std::string::npos) return {ICON_ART + l.icon, l.flip};
  return {-1, false};
}

namespace {
struct Canvas {
  int w, h, quality = 90;
  bool pastel = false;                       // soft colours need a better picture, or they visibly change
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
  // One of the theme's pictures, its middle at cx, cy. Mixes the four nearest pixels, so it can be any size and turned.
  void stamp(const Art* a, float cx, float cy, float size, float turn = 0, bool flip = false, uint32_t mute = 0) {   // mute: a colour that it fades towards, 0 = none
    if (!a) return;
    const float co = std::cos(turn) / size, si = std::sin(turn) / size, r = turn ? std::hypot(a->w, a->h) / 2 * size + 1 : 0;
    const float rx = turn ? r : a->w * size / 2 + 1, ry = turn ? r : a->h * size / 2 + 1;
    for (int y = std::max(0, (int)(cy - ry)); y <= std::min(h - 1, (int)(cy + ry)); y++)
      for (int x = std::max(0, (int)(cx - rx)); x <= std::min(w - 1, (int)(cx + rx)); x++) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        float u = dx * co + dy * si, v = dy * co - dx * si + a->h / 2.f - 0.5f;
        u = (flip ? -u : u) + a->w / 2.f - 0.5f;
        const int U = std::floor(u), V = std::floor(v), fu = (u - U) * 16, fv = (v - V) * 16;
        if (U < -1 || V < -1 || U >= a->w || V >= a->h) continue;
        int sum[3] = {}, alpha = 0;
        for (int i = 0; i < 4; i++) {
          const int px_ = U + (i & 1), py = V + (i >> 1);
          if (px_ < 0 || py < 0 || px_ >= a->w || py >= a->h) continue;
          const uint8_t* c = a->colors + 4 * a->pixels[py * a->w + px_];
          const int k = (i & 1 ? fu : 16 - fu) * (i >> 1 ? fv : 16 - fv) * c[3];
          alpha += k;
          for (int j = 0; j < 3; j++) sum[j] += c[j] * (k >> 4);
        }
        if (alpha < 256) continue;
        if (mute) {                          // half the way to grey, then half the way to that colour
          const int grey = (sum[0] + sum[1] + sum[2]) / 3;
          for (int j = 0; j < 3; j++) sum[j] = ((sum[j] + grey) / 2 + (int)(mute >> (16 - 8 * j) & 255) * (alpha >> 4)) / 2;
        }
        uint8_t* p = &px[(y * w + x) * 3];
        const int left = 255 - (alpha >> 8);
        for (int j = 0; j < 3; j++) p[j] = std::min(255, (p[j] * left + (sum[j] >> 4)) / 255);
      }
  }
  void glow(float cx, float cy, float r) {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        const float d = ((x - cx) * (x - cx) + (y - cy) * (y - cy)) / (r * r);
        if (d < 1) put(x, y, 0xFFFFF0, 230 * (1 - d) * (1 - d));
      }
  }
  void fade(uint32_t top, uint32_t bottom) {  // from top to bottom
    for (int y = 0; y < h; y++) rect(0, y, w, y + 1, mix(top, bottom, y / (h - 1.f)));
  }
  void egg(float cx, float cy, float size, float turn, int style) { stamp(art(EGG_ART + style % EGG_STYLES), cx, cy, size * EGG_SIZE, turn); }
  void sprites(const Sprites& all, float u) {
    if (!all.empty()) quality = pastel ? 76 : 62;       // gone in a moment, and smaller pictures make it move more smoothly
    for (auto& s : all)
      if (s.kind == Sprite::Bunny) {
        const Art* a = art(s.pose < 0 ? WAVE_ART - 1 - (int)s.pose : (int)(s.pose * WAVE_ART) % WAVE_ART);
        if (a) stamp(a, std::round(s.x * u), s.y * u - (a->h / 2.f - 4), s.size * u, 0, s.style);
      }
      else egg(s.x * u, s.y * u, s.size * u, s.pose, s.style);
  }
  Jpeg jpeg() const {
    Jpeg out;
    out.reserve(w * h / 3);
    stbi_write_jpg_to_func([](void* ctx, void* d, int n) {
      auto* o = (Jpeg*)ctx;
      o->insert(o->end(), (uint8_t*)d, (uint8_t*)d + n);
    }, &out, w, h, 3, px.data(), quality);
    return out;
  }
  // Uncompressed, blue first. rows(y, x) says which pixel comes next, in the order it is sent.
  template <class F> Jpeg bmp(F source) const {
    const uint32_t size = w * h * 3;
    Jpeg out(54 + size);
    auto u32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) out[at + i] = v >> (8 * i); };
    out[0] = 'B'; out[1] = 'M';
    u32(2, out.size()); u32(10, 54); u32(14, 40); u32(18, w); u32(22, h);
    out[26] = 1; out[28] = 24;
    u32(34, size); u32(38, 3780); u32(42, 3780);
    uint8_t* p = &out[54];
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++, p += 3) {
        const uint8_t* s = &px[source(x, y) * 3];
        p[0] = s[2]; p[1] = s[1]; p[2] = s[0];
      }
    return out;
  }
  // As the deck wants it: only the Stream Deck + takes pictures the right way up.
  Jpeg encode(const proto::Model& m) {
    if (m.wire == proto::Model::Mini) return bmp([this](int x, int y) { return x * w + w - 1 - y; });
    if (m.wire == proto::Model::First) return bmp([this](int x, int y) { return y * w + w - 1 - x; });
    if (!m.dials)
      for (int i = 0, j = w * h - 1; i < j; i++, j--) std::swap_ranges(&px[i * 3], &px[i * 3] + 3, &px[j * 3]);
    return jpeg();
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

// Keys are laid out on 120 x 120 units, whatever their size in pixels.
Jpeg render_key(const KeyLook& k, const proto::Model& m, const Sprites& sprites) {
  const float u = m.px / 120.f;
  // Letters below about 12 pixels are hard to read, so small keys get larger ones and less room for the icon.
  const float most = (m.px < 90 ? 24 : 22) * u, least = (m.px < 90 ? 19 : 17) * u, room_w = 112 * u;
  Canvas c(m.px, m.px, k.bg);
  if (k.pastel) {
    c.pastel = true;
    c.fade(mix(k.bg, 0xFFFFFF, 0.55f), k.bg);
    if (k.lit) for (int x : {14, 106}) c.stamp(art(DAISY_ART), x * u, 15 * u, 0.85f * u, x);
  }
  float px = most;
  auto lines = wrap(k.label, px, room_w);
  auto widest = [&] { float w = 0; for (auto& l : lines) w = std::max(w, width(l, px)); return w; };
  while (px > least && widest() > room_w) { px -= u; lines = wrap(k.label, px, room_w); }
  const bool icon = !k.icon.empty(), has_value = !k.value.empty(), label = !k.label.empty();
  const float lh = px * 0.95f, block = lh * lines.size();
  // The deck leans back, and the rim hides the lowest edge of a key from above. So labels, and what is above them, sit a bit high.
  const float bottom = 107 * u, lift = 6 * u;
  float base;
  if (icon || has_value) {
    base = bottom - block + lh * 0.8f;
    const float room = label ? bottom + lift - block : 120 * u;      // space above the label, before it was raised
    const float mid = label ? room / 2 - lift : room / 2;
    if (has_value) {
      float vp = 34 * u;
      auto v = decode(k.value);
      while (vp > 18 * u && width(v, vp) > room_w) vp -= 2 * u;
      line(c, v, vp, 60 * u, mid + vp * 0.3f, room_w, k.icon_fg);
    } else if (int cp = icon_codepoint(k.icon)) {
      float size = std::min(room - 8 * u, 76.f * u), s = stbtt_ScaleForPixelHeight(&icon_font, size);
      const int g = stbtt_FindGlyphIndex(&icon_font, cp);
      if (!k.pastel) c.centred(icon_font, g, s, 60 * u, mid + 2 * u, k.icon_fg);
      else {
        const SpringIcon own = spring_icon(k.icon);
        const float fit = std::min(room - 2 * u, 82.f * u) / 84;
        if (k.lit) c.glow(60 * u, mid + 2 * u, 50 * u);
        c.stamp(art(own.art < 0 ? ARTS - 1 : own.art), 60 * u, mid + 3 * u, fit, 0, own.flip, k.muted ? k.bg : 0);
        if (own.art < 0) c.centred(icon_font, g, s * 0.6f, 60 * u, mid + 7 * u, k.icon_fg);
      }
    }
  } else {
    base = 60 * u - block / 2 + lh * 0.8f;
  }
  if (label)
    for (size_t i = 0; i < lines.size(); i++) line(c, lines[i], px, 60 * u, base + lh * i, 114 * u, k.fg);
  c.sprites(sprites, u);
  return c.encode(m);
}

// ---- messages on keys
// Breaks long words after - / . : and, only if told to, anywhere.
static std::vector<std::string> pieces(const std::string& word, float px, float max_w, bool anywhere) {
  std::vector<std::string> v{""};
  for (size_t i = 0, from = 0; i < word.size(); i++)
    if (i + 1 == word.size() || strchr("-/.:", word[i])) {
      const std::string part = word.substr(from, i + 1 - from);
      if (!v.back().empty() && width(decode(v.back() + part), px) > max_w) v.push_back("");
      if (!anywhere || width(decode(v.back() + part), px) <= max_w) v.back() += part;
      else
        for (size_t c = 0; c < part.size();) {
          size_t n = 1;
          while (c + n < part.size() && (part[c + n] & 0xC0) == 0x80) n++;   // the rest of one UTF-8 letter
          if (width(decode(v.back() + part.substr(c, n)), px) > max_w) v.push_back("");
          v.back() += part.substr(c, n);
          c += n;
        }
      from = i + 1;
    }
  return v;
}
Message fit_message(const std::string& title, const std::string& detail, int keys) {
  Message m;
  for (float px = 26;; px -= 2) {
    m.px = px;
    m.cells.clear();
    const bool last = px <= 18;              // smaller is too hard to read
    bool cut = false;
    const size_t most = 116 / px;            // lines on a key
    for (const std::string* text : {&title, &detail}) {
      const bool first = text == &title;
      std::vector<std::vector<std::string>> words;     // each in the pieces it has to be broken into
      for (size_t i = 0; i < text->size();) {
        const size_t end = std::min(text->find(' ', i), text->size());
        if (end > i) words.push_back(pieces(text->substr(i, end - i), px, 112, last));
        i = end + 1;
      }
      bool fresh = true;                     // the detail starts on its own key
      for (auto& w : words) {
        auto* lines = fresh ? nullptr : &m.cells.back().lines;
        if (lines && w.size() == 1 && width(decode(lines->back() + " " + w[0]), px) <= 112) { lines->back() += " " + w[0]; continue; }
        if (!lines || lines->size() + w.size() > most) { m.cells.push_back({{}, first}); lines = &m.cells.back().lines; }
        lines->insert(lines->end(), w.begin(), w.end());
        fresh = false;
      }
    }
    for (auto& c : m.cells) for (auto& l : c.lines) cut |= width(decode(l), px) > 112;
    if (last || (!cut && (int)m.cells.size() <= keys)) return m;
  }
}
Jpeg render_message(const Message& t, int cell, const proto::Model& m, uint32_t bg) {
  Canvas c(m.px, m.px, bg);
  if (cell >= 0 && cell < (int)t.cells.size()) {
    const float u = m.px / 120.f, px = t.px * u;
    const auto& l = t.cells[cell].lines;
    for (size_t i = 0; i < l.size(); i++)
      line(c, decode(l[i]), px, 60 * u, 60 * u + px * (i + 0.8f - l.size() / 2.f), 116 * u, t.cells[cell].title ? 0xFFFFFF : 0xFFC45C);
  }
  return c.encode(m);
}
Jpeg render_info(const InfoLook& t, const proto::Model& m) {
  const float u = m.px / 120.f, top = t.caption.empty() ? 6 : 32;
  Canvas c(m.px, m.px, t.caption.empty() && t.value.empty() ? 0 : 0x12202E);
  const auto caption = decode(t.caption);
  float cp = m.px < 90 ? 22 : 20;
  while (cp > 16 && width(caption, cp) > 114) cp -= 0.5f;
  line(c, caption, cp * u, 60 * u, 23 * u, 117 * u, 0x9CC9FF);
  // The largest size at which the words fit. Lines break between words, or else after - / . and :
  std::vector<std::string> lines;
  float px = 36;
  for (;; px -= 1) {
    const bool last = px <= 18;
    bool fits = true;
    lines.clear();
    for (size_t i = 0; i < t.value.size();) {
      const size_t end = std::min(t.value.find_first_of(" \n", i), t.value.size());
      const bool fresh = !i || t.value[i - 1] == '\n';
      auto w = pieces(t.value.substr(i, end - i), px, 112, last);
      if (!fresh && w.size() == 1 && width(decode(lines.back() + " " + w[0]), px) <= 112) lines.back() += " " + w[0];
      else lines.insert(lines.end(), w.begin(), w.end());
      i = end + 1;
    }
    for (auto& l : lines) fits &= width(decode(l), px) <= 112;
    if (last || (fits && lines.size() * px <= 116 - top)) break;
  }
  const size_t room = (118 - top) / px;
  if (lines.size() > room) { lines.resize(room); lines.back() += "\u2026"; }
  for (size_t i = 0; i < lines.size(); i++)
    line(c, decode(lines[i]), px * u, 60 * u, ((top + 118) / 2 + px * (i + 0.8f - lines.size() / 2.f)) * u, 116 * u, t.color);
  return c.encode(m);
}
Jpeg render_bar(const std::string& text, const proto::Model& m) {
  Canvas c(m.bar_w, m.bar_h, 0);
  float px = 30;
  const auto t = decode(text);
  while (px > 18 && width(t, px) > m.bar_w - 12) px -= 1;
  line(c, t, px, m.bar_w / 2.f, m.bar_h / 2.f + px * 0.3f, m.bar_w - 12, 0xFFFFFF);
  return c.encode(m);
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

// The strip's background: each dial's part goes on where the one before ended.
static constexpr uint32_t STRIP_TINTS[] = {0xE3D3FF, 0xFFD3E4, 0xFFE3C2, 0xD3F2DA, 0xCDE8FF};
static void strip_back(Canvas& c, int place) {
  c.pastel = true;
  const uint32_t a = STRIP_TINTS[place & 3], b = STRIP_TINTS[(place & 3) + 1];
  for (int x = 0; x < c.w; x++) {
    const uint32_t col = mix(a, b, x / (float)c.w);
    for (int y = 0; y < c.h; y += 10) c.rect(x, y, x + 1, y + 10, mix(0xFFFFFF, col, 0.35f + y / 138.f));
  }
}
Jpeg render_dial(const DialLook& d, const Sprites& sprites) {
  Canvas c(200, 100, 0);
  const bool pastel = d.place >= 0;
  const uint32_t empty = pastel ? 0xFFFFFF : 0x303030;
  if (pastel) strip_back(c, d.place);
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
        c.rect(x, 78, x + 1, 91, live ? c0 : pastel ? mix(c0, 0xFFFFFF, 0.7f) : c0 >> 2 & 0x3F3F3F);
      }
      if (live) {
        const int x = 20 + (d.whites ? d.white_at * 159 / 100 : d.hue * 159 / 359);
        c.rect(x - 5, 73, x + 6, 96, 0x000000);
        c.rect(x - 3, 75, x + 4, 94, 0xFFFFFF);
      }
    } else if (d.percent >= 0) {
      c.rect(24, 80, 176, 87 + pastel, empty);
      c.rect(24, 80, 24 + 152 * std::min(d.percent, 100) / 100, 87 + pastel, pastel ? d.bar : d.fg);
    }
  }
  c.sprites(sprites, 1);
  return c.jpeg();
}

// Embers rise from a warm glow while the heat runs, snow falls through a cold one while it cools.
Jpeg render_climate(const ClimateLook& d, const Sprites& sprites) {
  Canvas c(200, 100, 0);
  const bool pastel = d.place >= 0;
  if (pastel) strip_back(c, d.place);
  const uint32_t strong = pastel ? 0x4A3560 : 0xFFFFFF, soft = pastel ? 0x6E5A86 : 0xC8C8C8, none = pastel ? 0x8A7A9C : 0x9A9A9A;
  if (d.flow) {
    const bool heat = d.flow > 0;
    for (int y = 0; y < 100; y++) {
      const int a = heat ? y * y * 130 / 10000 : (99 - y) * (99 - y) * 130 / 10000;
      for (int x = 0; x < 200; x++) c.put(x, y, pastel ? heat ? 0xFF9A6B : 0x7EC3FF : heat ? 0xE04A00 : 0x0A6CD8, a);
    }
    for (int i = 0; i < 24; i++) {
      const int speed = 3 + i * 7 % 5, along = (i * 37 + speed * (int)(d.frame % 11000)) % 110;   // 0 to 109 px travelled
      const int y = heat ? 102 - along : along - 5;
      const int x = (i * 53 + 11) % 196 + std::lround(3 * std::sin((along + i * 20) * 0.09f));
      const int a = 60 + 180 * (110 - along) / 110, r = 1 + i % 2;
      for (int v = -r; v <= r; v++)
        for (int u = -r; u <= r; u++)
          if (std::abs(u) + std::abs(v) <= r && x + u >= 0 && x + u < 200 && y + v >= 0 && y + v < 100)
            c.put(x + u, y + v, heat ? (i % 3 ? 0xFF8A1E : 0xFFD257) : pastel ? 0xFFFFFF : 0xD8EEFF, u || v ? a * 2 / 3 : a);
    }
  }
  const auto status = decode(d.status);
  const int cp = icon_codepoint(d.icon);
  const float left = 100 - (width(status, 21) + (cp ? 24 : 0)) / 2;
  if (cp) c.centred(icon_font, stbtt_FindGlyphIndex(&icon_font, cp), stbtt_ScaleForPixelHeight(&icon_font, 21), left + 9, 14, d.color);
  line(c, status, 21, left + (cp ? 24 : 0) + width(status, 21) / 2, 21, 196, d.color);
  auto reading = [&](const std::string& s, const char* name, float x, uint32_t col) {
    line(c, decode(s.empty() ? "--" : s), 44, x, 59, 92, col);
    line(c, decode(name), 16, x, 75, 92, soft);
  };
  reading(d.now, "Now", 52, strong);
  reading(d.set, "Set", 148, d.set.empty() ? none : d.color);
  // The scale stays centred on the reading, so the coloured part is how far there is to go.
  c.rect(12, 86, 188, 91, pastel ? 0xFFFFFF : 0x484848);
  auto at = [](float f) { return 12 + (int)std::lround(std::clamp(f, 0.f, 1.f) * 176); };
  if (d.now_at >= 0 && d.set_at >= 0) c.rect(std::min(at(d.now_at), at(d.set_at)), 86, std::max(at(d.now_at), at(d.set_at)), 91, d.color);
  if (d.now_at >= 0) c.rect(at(d.now_at) - 2, 82, at(d.now_at) + 2, 95, strong);
  if (d.set_at >= 0)
    for (int v = -6; v <= 6; v++)
      for (int u = -6; u <= 6; u++)
        if (u * u + v * v <= 38) {
          const int x = at(d.set_at) + u, y = 88 + v;
          c.put(x, y, u * u + v * v <= 20 ? d.color : pastel ? 0xFFFFFF : 0x000000, 255);
        }
  c.sprites(sprites, 1);
  return c.jpeg();
}

// ---- the egg hunt
static constexpr uint32_t CAUGHT_TOP = 0xFFF7C2, CAUGHT = 0xFFD257;
Jpeg render_hunt(const EggHunt::Look& l, const proto::Model& m) {
  const float u = m.px / 120.f;
  Canvas c(m.px, m.px, 0xBFE6F5);
  if (l.tile == EggHunt::Caught) {
    c.fade(CAUGHT_TOP, CAUGHT);
    for (int i = 0; i < 4; i++) c.stamp(art(DAISY_ART), (i % 2 ? 103 : 17) * u, (i / 2 ? 103 : 17) * u, 1.1f * u, i);
    c.egg(60 * u, 60 * u, 1.5f * u, 0.15f, l.style);
  } else {
    c.stamp(art(MEADOW_ART), 60 * u, 60 * u, 1.02f * u);
    if (l.tile == EggHunt::Egg) c.egg(60 * u, 54 * u, 1.35f * u, -0.1f, l.style);
    c.stamp(art(GRASS_ART), 60 * u, 90 * u, 1.02f * u);
    if (l.tile == EggHunt::Nothing) line(c, decode("Nope"), 32 * u, 60 * u, 46 * u, 112 * u, 0x6A3FA0);
  }
  return c.encode(m);
}
Jpeg render_basket(const int* styles, int count) {
  Canvas c(200, 100, 0);
  c.fade(0xCDEBFC, 0xDDF3C4);
  for (int i = 0; i < count; i++) {
    const float x = 200 * (i + 0.5f) / count;
    if (styles[i] >= 0) c.egg(x, 42, 1.15f, 0, styles[i]);
    else line(c, decode("?"), 44, x, 60, 60, 0x9CC7C9);
  }
  for (int x : {50, 150}) c.stamp(art(GRASS_ART), x, 96, 1);
  return c.jpeg();
}

static constexpr uint32_t BOOT_BLUE = 0x1E8CFF, BOOT_AMBER = 0xFFB43C, BOOT_RED = 0xFF5340;

Jpeg render_boot_step(const BootStep& b, unsigned frame, const proto::Model& m) {
  const bool active = b.state == BootStep::Active;
  const uint32_t col = b.state == BootStep::Done ? BOOT_AMBER : b.state == BootStep::Failed ? BOOT_RED : active ? BOOT_BLUE : 0x5A5A5A;
  const float u = m.px / 120.f;
  Canvas c(m.px, m.px, 0);
  // A glow behind the icon. It breathes on the step that is being worked on.
  const float glow = b.state == BootStep::Waiting ? 0 : active ? 0.34f + 0.2f * std::sin(frame * 1.2f) : 0.34f;
  if (glow > 0)
    for (int y = 0; y < m.px; y++)
      for (int x = 0; x < m.px; x++) {
        const float dx = x / u - 60, dy = y / u - 48, d2 = (dx * dx + dy * dy) / 4200.f;
        if (d2 < 1) c.put(x, y, col, 255 * glow * (1 - d2) * (1 - d2));
      }
  if (int cp = icon_codepoint(b.icon))
    c.centred(icon_font, stbtt_FindGlyphIndex(&icon_font, cp), stbtt_ScaleForPixelHeight(&icon_font, 62 * u), 60 * u, 48 * u, b.state == BootStep::Waiting ? col : mix(col, 0xFFFFFF, 0.45f));
  float px = (m.px < 90 ? 22 : 18) * u;
  const auto label = decode(b.label);
  while (px > 14 * u && width(label, px) > 116 * u) px -= 0.5f * u;
  line(c, label, px, 60 * u, 107 * u, 117 * u, b.state == BootStep::Waiting ? 0x8A8A8A : 0xFFFFFF);
  return c.encode(m);
}
Jpeg render_boot_wave(int key, int count, float progress, bool failed, unsigned frame, const proto::Model& m) {
  const float u = m.px / 120.f;
  auto at = [&](int v) { return (int)std::lround(v * u); };
  Canvas c(m.px, m.px, 0);
  // The gap between two keys is about two bars wide.
  for (int i = 0; i < 5; i++) {
    const int n = key * 7 + i;
    const float wave = 0.5f + 0.5f * std::sin(n * 0.52f - frame * 1.1f), swell = 0.5f + 0.5f * std::sin(n * 0.19f - frame * 0.45f + 1);
    const int half = failed ? 5 : 6 + std::lround(44 * wave * (0.45f + 0.55f * swell));
    const uint32_t col = failed ? mix(0x000000, BOOT_RED, 0.55f) : n / (count * 7 - 2.f) <= progress ? BOOT_AMBER : mix(0x0A3F9E, BOOT_BLUE, wave);
    const int x0 = at(8 + i * 22), x1 = at(22 + i * 22), y0 = at(60 - half), y1 = at(60 + half);
    c.rect(x0, y0, x1, y1, col);
    for (int y : {y0, y1 - 1}) for (int x : {x0, x1 - 1}) c.rect(x, y, x + 1, y + 1, 0);   // softer corners
  }
  return c.encode(m);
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
