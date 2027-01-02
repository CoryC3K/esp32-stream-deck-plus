// The hidden light shows: a list of timed commands for the colour lamps, then everything back as it was.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

class LightShow {
 public:
  using Lamps = std::vector<std::string>;
  struct Before { bool off; std::string look; };   // look: light.turn_on data that brings its colour back
  struct Hooks {
    std::function<int(const std::string& action, const Lamps&, const std::string& data)> call;   // returns its id
    std::function<int(const std::string& lamp)> state;   // 1 on, 0 off, -1 not known right now
  };
  enum class Kind : uint8_t { Colors, Storm, Pastel };
  explicit LightShow(Hooks h) : hooks_(std::move(h)) {}

  void start(Kind kind, std::map<std::string, Before> lamps, uint32_t now);
  void stop();                                // the lamps are still put back
  void lost();                                // connection gone: restore() once it is back
  void restore();
  void answered(int id);                      // Home Assistant finished this command
  void tick(uint32_t now);
  bool running() const { return !steps_.empty(); }
  bool unfinished() const { return !before_.empty(); }

 private:
  struct Step {
    enum Kind : uint8_t { On, Off, Wait } kind;
    Lamps lamps;
    std::string data;
    uint32_t pause = 0;                       // before the next step
    uint32_t patience = 1000;                 // how long to wait for the lamps' last command
    bool skip = false;                        // leave out lamps that are busy or were switched off by someone
  };
  uint32_t rnd(uint32_t lo, uint32_t hi);     // both included
  const std::string& pick(const Lamps& l) { return l[rnd(0, l.size() - 1)]; }
  void colors(const Lamps& all);
  void storm(const Lamps& all);
  void pastel(const Lamps& all);
  bool busy(const Lamps& l) const;
  bool switched_off(const std::string& lamp);

  Hooks hooks_;
  std::map<std::string, Before> before_;
  std::set<std::string> seen_on_;
  std::map<std::string, int> calls_;          // lamp: command still being worked on
  std::deque<Step> steps_;
  bool storm_ = false, putting_back_ = false, fresh_ = true;
  uint32_t due_ = 0, asked_ = 0, seed_ = 1;
};
