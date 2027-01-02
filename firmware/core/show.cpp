#include "show.h"
#include <algorithm>

struct Hs { int hue, sat; };
static constexpr int BEATS = 20, STRIKES = 7, SOFT_BEATS = 8;
static constexpr Hs LAMP{28, 75}, BLUE{240, 100}, LIGHTNING{220, 12}, RED{0, 100};

static std::string light(Hs c, int brightness, int fade_ms) {
  std::string s = "{\"hs_color\":[" + std::to_string(c.hue) + "," + std::to_string(c.sat) + "]";
  if (brightness) s += ",\"brightness\":" + std::to_string(brightness);
  return s + ",\"transition\":" + std::to_string(fade_ms / 1000) + "." + std::to_string(fade_ms % 1000 / 100) + "}";
}
static constexpr const char* DARK = R"({"transition":0})";

uint32_t LightShow::rnd(uint32_t lo, uint32_t hi) {      // xorshift, seeded by when the key was pressed
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return lo + seed_ % (hi - lo + 1);
}

void LightShow::start(Kind kind, std::map<std::string, Before> lamps, uint32_t now) {
  if (running() || unfinished() || lamps.empty()) return;
  before_ = std::move(lamps);
  storm_ = kind == Kind::Storm;
  putting_back_ = false;
  seen_on_.clear();
  calls_.clear();
  seed_ = now * 2654435761u | 1;
  Lamps all;
  for (auto& [lamp, _] : before_) all.push_back(lamp);
  due_ = now;
  fresh_ = true;
  if (storm_) storm(all);
  else if (kind == Kind::Pastel) pastel(all);
  else colors(all);
}

// Every lamp gets its own random colour each second.
void LightShow::colors(const Lamps& all) {
  std::vector<int> hue;
  for (size_t i = 0; i < all.size(); i++) hue.push_back(rnd(0, 359));
  for (int b = 0; b < BEATS; b++)
    for (size_t i = 0; i < all.size(); i++) {
      hue[i] = (hue[i] + rnd(75, 285)) % 360;
      steps_.push_back({Step::On, {all[i]}, light({hue[i], 100}, 0, 400), i + 1 == all.size() ? 1000u : 0u, 0, true});
    }
}

// Easter colours that flow into each other. Nothing flashes.
void LightShow::pastel(const Lamps& all) {
  static constexpr Hs soft[] = {{335, 45}, {48, 60}, {135, 45}, {195, 50}, {268, 45}};
  const int from = rnd(0, 4);
  for (int b = 0; b < SOFT_BEATS; b++)
    for (size_t i = 0; i < all.size(); i++)
      steps_.push_back({Step::On, {all[i]}, light(soft[(from + b + i) % 5], 190, 1800), i + 1 == all.size() ? 2500u : 0u, 0, true});
}

// Lamps fail one by one until it is dark, lightning strikes, then everything rises to red.
void LightShow::storm(const Lamps& all) {
  auto on = [&](const Lamps& l, Hs c, int brightness, int fade, uint32_t pause) {
    steps_.push_back({Step::On, l, light(c, brightness, fade), pause});
  };
  auto off = [&](const Lamps& l, uint32_t pause) { steps_.push_back({Step::Off, l, DARK, pause}); };

  // An ordinary evening, until the lamps start to fail.
  on(all, LAMP, 150, 1000, 2500);
  Lamps alive = all;
  for (size_t i = alive.size(); i > 1; i--) std::swap(alive[i - 1], alive[rnd(0, i - 1)]);
  const int flickers = std::max<int>(2, 12 / all.size());
  while (!alive.empty()) {
    const std::string dying = alive.back();
    for (int i = 0; i < flickers; i++) {
      const std::string lamp = rnd(0, alive.size() + 1) < 2 ? dying : pick(alive);
      on({lamp}, LAMP, rnd(8, 60), 0, rnd(120, 300));
      on({lamp}, LAMP, rnd(80, 150), 0, rnd(200, 700));
    }
    on({dying}, LAMP, 230, 0, 250);             // one last flare
    off({dying}, rnd(500, 1200));
    alive.pop_back();
  }
  off(all, 3500);                              // in case one missed its turn

  // A storm in the distance.
  on(all, BLUE, 25, 2000, 2500);
  auto other = [&](const std::string& not_this) {
    std::string l = pick(all);
    while (all.size() > 1 && l == not_this) l = pick(all);
    return l;
  };
  std::string last;
  for (int i = 0; i < STRIKES; i++) {
    const std::string lamp = last = other(last);
    on({lamp}, LIGHTNING, 255, 0, rnd(100, 200));
    const bool echo = rnd(0, 9) < 6;
    on({lamp}, BLUE, 10, 0, echo ? rnd(200, 350) : 300);
    if (echo) {                                // it comes from somewhere else, if there is another lamp
      const std::string second = other(lamp);
      on({second}, LIGHTNING, 130, 0, rnd(100, 200));
      on({second}, BLUE, 25, 500, 300);
    }
    on({lamp}, BLUE, 25, 1000, rnd(700, 2600));
  }

  // One strike right overhead, then nothing.
  on(all, LIGHTNING, 255, 0, 250);
  off(all, 3000);

  // In steps, because not every lamp can fade by itself.
  for (int b : {3, 12, 30, 65, 120, 190, 255}) on(all, RED, b, 800, b == 255 ? 4800 : 800);
}

void LightShow::stop() {
  if (running() && !putting_back_) restore();
}
void LightShow::lost() {
  steps_.clear();
  calls_.clear();
}
void LightShow::restore() {
  steps_.clear();
  putting_back_ = fresh_ = true;
  Lamps all, off;
  for (auto& [lamp, b] : before_) {
    if (switched_off(lamp)) continue;
    all.push_back(lamp);
    if (b.off) off.push_back(lamp);
  }
  // Let the last colours finish first, or a slow lamp could end up on one of them.
  steps_.push_back({Step::Wait, all, "", 500, 3000});
  for (auto& lamp : all) steps_.push_back({Step::On, {lamp}, before_[lamp].look, 0});
  if (!off.empty()) {
    // These got their old colour first, or they would come on in the show's colour next time.
    steps_.push_back({Step::Wait, all, "", 500, 3000});
    steps_.push_back({Step::Off, off, "", 0});
  }
}
void LightShow::answered(int id) {
  for (auto it = calls_.begin(); it != calls_.end();) it = it->second == id ? calls_.erase(it) : std::next(it);
}
bool LightShow::busy(const Lamps& l) const {
  return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return calls_.count(x); });
}
// Someone switched it off during the show, so it stays off. The storm does that itself, so there it can't tell.
bool LightShow::switched_off(const std::string& lamp) {
  const int s = hooks_.state(lamp);
  if (s == 1) seen_on_.insert(lamp);
  return !storm_ && s == 0 && seen_on_.count(lamp);
}

void LightShow::tick(uint32_t now) {
  if (fresh_) { fresh_ = false; due_ = asked_ = now; }
  while (!steps_.empty() && (int32_t)(now - due_) >= 0) {
    Step& s = steps_.front();
    const bool wait = busy(s.lamps);
    if (wait && !s.skip && now - asked_ < s.patience) return;
    if (s.kind != Step::Wait && !(s.skip && (wait || switched_off(s.lamps[0])))) {
      const int id = hooks_.call(s.kind == Step::On ? "light.turn_on" : "light.turn_off", s.lamps, s.data);
      if (id) for (auto& lamp : s.lamps) calls_[lamp] = id;
    }
    due_ = asked_ = now + s.pause;
    steps_.pop_front();
    if (!steps_.empty()) continue;
    if (putting_back_) before_.clear();
    else restore();
    return;
  }
}
