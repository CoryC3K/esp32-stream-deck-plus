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

namespace {
struct Canvas {
  int w, h, quality = 90;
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
  // An ellipse with soft edges, turned by `turn` radians. `grow` widens it all around, for outlines.
  void ellipse(float cx, float cy, float rx, float ry, float turn, uint32_t c, float grow = 0) {
    rx += grow;
    ry += grow;
    const float r = std::max(rx, ry) + 1, co = std::cos(turn), si = std::sin(turn), soft = std::min(rx, ry);
    for (int y = std::max(0, (int)(cy - r)); y <= std::min(h - 1, (int)(cy + r) + 1); y++)
      for (int x = std::max(0, (int)(cx - r)); x <= std::min(w - 1, (int)(cx + r) + 1); x++) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, a = (dx * co + dy * si) / rx, b = (dy * co - dx * si) / ry;
        const float in = (1 - std::sqrt(a * a + b * b)) * soft + 0.5f;
        if (in > 0) put(x, y, c, in >= 1 ? 255 : (int)(in * 255));
      }
  }
  void egg(float cx, float cy, float size, float turn, int style) {       // style -1: only its shape, for a place that is still empty
    static constexpr uint32_t colors[EGG_STYLES][3] = {{0xFF9EC4, 0xFFF3B0, 0xFFFFFF}, {0x8FD3FF, 0xFFFFFF, 0xFFE066}, {0xFFE066, 0xFF7FAE, 0x7FD88F},
                                                       {0xC6A4FF, 0xFFF3B0, 0x8FD3FF}, {0x8FE3B0, 0xFFFFFF, 0xFF9EC4}, {0xFFB37A, 0xFFFFFF, 0xC6A4FF}};
    const float co = std::cos(turn), si = std::sin(turn), r = 33 * size;
    for (int y = std::max(0, (int)(cy - r)); y <= std::min(h - 1, (int)(cy + r) + 1); y++)
      for (int x = std::max(0, (int)(cx - r)); x <= std::min(w - 1, (int)(cx + r) + 1); x++) {
        const float dx = (x + 0.5f - cx) / size, dy = (y + 0.5f - cy) / size, a = dx * co + dy * si, b = dy * co - dx * si;
        const float wide = a / (1 + 0.006f * b), in = (1 - std::sqrt(wide * wide / 529 + b * b / 900)) * 23 * size;    // 46 x 60, wider below
        if (in <= -2) continue;
        if (style < 0) { if (in > 0) put(x, y, 0x3D6B48, in >= 1 ? 255 : (int)(in * 255)); continue; }
        const uint32_t* c = colors[style % EGG_STYLES];
        uint32_t col = c[0];
        const float zig = std::abs(a - 12 * std::floor(a / 12) - 6), wave = 3 * std::sin(a * 0.35f);
        switch (style % EGG_STYLES) {
          case 0: if (std::abs(b) < 5) col = c[2]; else if (std::abs(b) < 12) col = c[1]; break;
          case 1: case 5: {                       // dots, every other row moved
            const int row = std::floor((b + 40) / 12);
            const float u = a + 42 + (row % 2) * 6, v = b + 40 - row * 12 - 6, h = u - 12 * std::floor(u / 12) - 6;
            if (h * h + v * v < 11) col = c[1 + row % 2];
            break;
          }
          case 2: if (std::abs(b + zig - 3) < 3.5f) col = c[1]; else if (std::abs(b + zig - 16) < 3 || std::abs(b + zig + 11) < 3) col = c[2]; break;
          case 3: if (std::abs(b + wave) < 4.5f) col = c[1]; else if (std::abs(std::abs(b + wave) - 13) < 3) col = c[2]; break;
          case 4: if (std::abs(std::abs(b) - 9) < 2.5f) col = c[1]; else if (std::abs(b) < 6.5f && zig * zig + b * b < 16) col = c[2]; break;
        }
        put(x, y, 0x1A1420, in >= -1 ? 255 : (int)((in + 2) * 255));       // a dark rim, so it stands out on any key
        if (in > 0) put(x, y, col, in >= 1 ? 255 : (int)(in * 255));
        const float sx = dx + 8, sy = dy + 12, shine = 1 - (sx * sx + sy * sy) / 60;
        if (shine > 0 && in > 1) put(x, y, 0xFFFFFF, 170 * shine);
      }
  }
  void bunny(const Sprite& s, float u) {
    struct Part { float x, y, rx, ry, turn; uint32_t color; };
    const bool sits = s.pose < 0;
    const float air = sits ? 0 : std::sin(3.14159f * s.pose), lift = 20 * air, lean = sits ? 0 : 0.32f * std::cos(3.14159f * s.pose);
    const float ears = s.pose == -2 ? -0.75f : sits ? -0.08f : -0.45f - 0.35f * air;       // they trail behind
    static constexpr uint32_t FUR = 0xF7F1EA, SHADE = 0xD9CCC2, PINK = 0xFF9EB5, DARK = 0x2A2024;
    const float hx = 16 + 4 * air, hy = -39 + 8 * air;                // head
    auto ear = [&](float at, float turn, uint32_t c, float rx, float ry) {
      return Part{hx + at + 24 * std::sin(turn), hy - 6 - 20 * std::cos(turn), rx, ry, turn, c};
    };
    const Part parts[] = {
      ear(0, ears - 0.16f, SHADE, 5, 17),
      {-27, -18, 7, 7, 0, 0xFFFFFF},                                  // tail
      {14 + 9 * air, -5 - 2 * air, 7, 4, -0.5f * air, SHADE},         // front paw
      {-5, -21, 22 + 3 * air, 17 - 3 * air, -0.2f, FUR},
      {-11 - 4 * air, -12, 13, 10, 0.3f * air, SHADE},                // hind leg
      {-6 - 16 * air, -4 + 2 * air, 12, 4, 0.55f * air, FUR},         // and its foot
      ear(-5, ears, FUR, 5.5f, 18), ear(-5, ears, PINK, 2.5f, 13),
      {hx, hy, 14, 12, 0.1f, FUR},
      {hx + 5, hy + 4, 4, 2.5f, 0, 0xFFD3DC},
      {hx + 6, hy - 3, 2.3f, 3, 0, DARK}, {hx + 13, hy + 1, 2.2f, 1.8f, 0, PINK},
    };
    const float dir = s.style ? -1 : 1, co = std::cos(lean), si = std::sin(lean), k = s.size * u;
    auto draw = [&](const Part& p, uint32_t c, float grow) {
      const float y = p.y + 18, x = p.x * co + y * si;                // leans around its middle
      ellipse(s.x * u + dir * x * k, s.y * u + (y * co - p.x * si - 18 - lift) * k, p.rx * k, p.ry * k, dir * (p.turn - lean), c, grow);
    };
    for (auto& p : parts) if (p.color != PINK && p.color != DARK) draw(p, 0x1A1420, 2 * u);
    for (auto& p : parts) draw(p, p.color, 0);
  }
  void sprites(const Sprites& all, float u) {
    if (!all.empty()) quality = 62;       // gone in a moment, and smaller pictures make it move more smoothly
    for (auto& s : all)
      if (s.kind == Sprite::Bunny) bunny(s, u);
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
      c.centred(icon_font, stbtt_FindGlyphIndex(&icon_font, cp), s, 60 * u, mid + 2 * u, k.icon_fg);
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

Jpeg render_dial(const DialLook& d, const Sprites& sprites) {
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
  c.sprites(sprites, 1);
  return c.jpeg();
}

// Embers rise from a warm glow while the heat runs, snow falls through a cold one while it cools.
Jpeg render_climate(const ClimateLook& d, const Sprites& sprites) {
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
  c.sprites(sprites, 1);
  return c.jpeg();
}

// ---- the egg hunt
static constexpr uint32_t MEADOW = 0x1F5B2C;
static void grass(Canvas& c, float u, int from, uint32_t light, uint32_t dark) {   // blades that reach up to about `from`
  c.rect(0, std::lround((from + 26) * u), c.w, c.h, dark);
  for (int i = 0; i * 9 * u < c.w; i++) {
    const int tall = i * 7 % 5 * 4;
    const float x = (i * 9 + 4) * u, top = (from + tall) * u, lean = (i * 5 % 7 - 3) * u;
    for (int y = top; y < c.h; y++) {
      const float t = std::min(1.f, (y - top) / (40 * u)), half = 0.6f + 5 * u * t, mid = x + lean * (1 - t);
      c.rect(std::lround(mid - half), y, std::lround(mid + half), y + 1, i % 2 ? light : dark);
    }
  }
}
Jpeg render_hunt(const EggHunt::Look& l, const proto::Model& m) {
  const float u = m.px / 120.f;
  const bool caught = l.tile == EggHunt::Caught;
  Canvas c(m.px, m.px, caught ? 0xFFD84A : MEADOW);
  if (caught) {
    for (int i = 0; i < 8; i++) {                // sparkles around it
      const float a = i * 0.785f + 0.4f;
      c.ellipse((60 + 49 * std::cos(a)) * u, (60 + 49 * std::sin(a)) * u, 7 * u, 2.5f * u, a, 0xFFFFFF);
    }
    c.egg(60 * u, 60 * u, 1.25f * u, 0.2f, l.style);
  } else {
    if (l.tile == EggHunt::Egg) c.egg(60 * u, 52 * u, 1.3f * u, -0.12f, l.style);
    grass(c, u, 66, 0x4FB04A, 0x2F8038);
    if (l.tile == EggHunt::Nothing) line(c, decode("Nope"), 30 * u, 60 * u, 46 * u, 112 * u, 0xFFFFFF);
  }
  return c.encode(m);
}
Jpeg render_basket(const int* styles, int count) {
  Canvas c(200, 100, MEADOW);
  for (int i = 0; i < count; i++) c.egg(200 * (i + 0.5f) / count, 48, 1.05f, 0, styles[i]);
  grass(c, 1, 74, 0x4FB04A, 0x2F8038);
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
