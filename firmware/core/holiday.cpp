#include "holiday.h"
#include <algorithm>
#include <cmath>

static constexpr float GAP = 44;                 // between two keys, in units of 120 to a key, so eggs fall behind the frame
static constexpr float SPEED = 150;              // of the bunny, pixels a second
static constexpr float REACH = 50;               // how far it has to go past the edge to be out of sight
static constexpr uint32_t REST = 2700, HOP = 900;
static constexpr float FALL = 190, EGG_R = 42;   // units a second, and from its middle to where it can't be seen

bool parse_theme(const std::string& s, Theme& out) {
  if (s.empty() || s == "none") out = Theme::None;
  else if (s == "auto") out = Theme::Auto;
  else if (s == "easter") out = Theme::Easter;
  else return false;
  return true;
}
int day_number(int y, int m, int d) {            // days since 1970, Howard Hinnant's days_from_civil
  y -= m <= 2;
  const int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
int easter(int y) {                              // Western churches, by the anonymous Gregorian method
  const int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, g = (8 * b + 13) / 25, h = (19 * a + b - d - g + 15) % 30;
  const int i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451;
  const int n = h + l - 7 * m + 114;
  return day_number(y, n / 31, n % 31 + 1);
}
Theme theme_on(int y, int m, int d) {
  const int away = day_number(y, m, d) - easter(y);
  return away >= -14 && away <= 1 ? Theme::Easter : Theme::None;      // two weeks before, until Easter Monday
}

uint32_t Random::operator()(uint32_t lo, uint32_t hi) {
  s_ ^= s_ << 13;
  s_ ^= s_ >> 17;
  s_ ^= s_ << 5;
  return lo + s_ % (hi - lo + 1);
}

// ---------------------------------------------------------------- visitors

void Visit::start(Kind k, const proto::Model& m, uint32_t now, Random& r) {
  kind_ = k;
  m_ = &m;
  at_ = now;
  drops_.clear();
  if (k == Bunny) {
    left_ = r(0, 1);
    rest_ = r(200, 600);
  } else if (k == Eggs) {
    uint32_t at = now;
    for (int i = 0, last = -1; i < 7; i++) {
      int col = r(0, m.cols - 1);
      if (col == last) col = (col + 1) % m.cols;
      last = col;
      drops_.push_back({at, col * (120 + GAP) + r(35, 85), r(0, 62) / 10.f, (int)r(0, EGG_STYLES - 1)});
      at += r(600, 1000);
    }
  }
}
Visit::Place Visit::bunny(uint32_t now) const {
  const float start = left_ ? 800 + REACH : -REACH, way = left_ ? -1 : 1;
  const uint32_t t = now - at_, there = std::abs(rest_ - start) / SPEED * 1000;
  if (t >= there && t < there + REST) {
    static constexpr float wave[] = {-1, -2, -1, -2, -1, -3, -1, -2, -1};      // 300 ms each
    return {rest_, wave[(t - there) * std::size(wave) / REST]};
  }
  const uint32_t run = t < there ? t : t - REST;
  return {start + way * run * SPEED / 1000, run % HOP / (float)HOP};
}
bool Visit::over(uint32_t now) const {
  if (kind_ == None) return true;
  if (kind_ == Bunny) return now - at_ > (800 + 2 * REACH) / SPEED * 1000 + REST;
  const float way = m_->rows * (120 + GAP) + 2 * EGG_R;
  return std::all_of(drops_.begin(), drops_.end(), [&](const Drop& d) { return (int32_t)(now - d.at) > way / FALL * 1000; });
}
Sprites Visit::on_key(int key, uint32_t now) const {
  Sprites v;
  if (kind_ != Eggs) return v;
  const float left = key % m_->cols * (120 + GAP), top = key / m_->cols * (120 + GAP);
  for (auto& d : drops_) {
    const int32_t t = now - d.at;
    if (t < 0) continue;
    const float x = d.x - left, y = t * FALL / 1000 - EGG_R - top;
    if (x > -EGG_R && x < 120 + EGG_R && y > -EGG_R && y < 120 + EGG_R) v.push_back({Sprite::Egg, x, y, 0.5f * std::sin(d.turn + t / 450.f), d.style});
  }
  return v;
}
Sprites Visit::on_dial(int dial, uint32_t now) const {
  if (kind_ != Bunny) return {};
  const Place p = bunny(now);
  const float x = p.x - dial * 200;
  if (x < -REACH || x > 200 + REACH) return {};
  return {{Sprite::Bunny, x, 97, p.hop, left_}};
}
bool Visit::hit(int x, uint32_t now) const { return kind_ == Bunny && std::abs(bunny(now).x - x) < 55; }

// ---------------------------------------------------------------- egg hunt

void EggHunt::start(int keys, uint32_t now, uint32_t wait, Random r) {
  *this = EggHunt();
  on_ = true;
  keys_ = keys;
  rnd_ = r;
  next_ = now + wait;
}
void EggHunt::press(int key, uint32_t now) {
  if (!on_ || (!shown_ && egg_ < 0)) return;     // it hasn't begun
  good_ = key == egg_;
  mark_ = key;
  mark_until_ = (now + 450) | 1;
  if (!good_) return;
  styles_[found_++] = style_;
  egg_ = -1;
  next_ = now + 600;
}
void EggHunt::tick(uint32_t now) {
  if (!on_) return;
  if (mark_until_ && (int32_t)(now - mark_until_) >= 0) { mark_ = -1; mark_until_ = 0; }
  if ((int32_t)(now - next_) < 0) return;
  if (egg_ >= 0) {                               // too late, it hides again
    egg_ = -1;
    next_ = now + 400;
  } else if (shown_ < EGGS) {
    do egg_ = rnd_(0, keys_ - 1); while (egg_ == last_ || egg_ == mark_);
    last_ = egg_;
    style_ = rnd_(0, EGG_STYLES - 1);
    next_ = now + 2400 - 100 * shown_++;         // they get quicker
  }
}
EggHunt::Look EggHunt::at(int key) const {
  if (key == mark_) return {good_ ? Caught : Nothing, good_ ? styles_[found_ - 1] : 0};
  if (key == egg_) return {Egg, style_};
  return {Grass, 0};
}
