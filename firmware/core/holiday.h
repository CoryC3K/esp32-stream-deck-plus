// Holiday themes: small visitors that cross the deck now and then, and the egg hunt.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "proto.h"

// Something drawn on top of a key or a dial's part of the strip. In the tile's own units: a key is 120 wide, whatever its pixels.
struct Sprite {
  enum Kind : uint8_t { Bunny, Egg } kind;
  float x, y;                        // middle of an egg, the ground below the middle of a bunny
  float pose = 0;                    // Egg: turned by this many radians. Bunny: 0 to 1 through a hop, -1 = sitting, -2 = sitting, ears down
  int style = 0;                     // Egg: which of the patterns. Bunny: 1 = looks left
  float size = 1;
  bool operator==(const Sprite&) const = default;
};
using Sprites = std::vector<Sprite>;
constexpr int EGG_STYLES = 6;

enum class Theme : uint8_t { None, Auto, Easter };          // Auto: whichever holiday is near
bool parse_theme(const std::string& name, Theme& out);      // false = no such theme
int day_number(int year, int month, int day);               // counts days, for comparing dates
int easter(int year);                                       // as a day number
Theme theme_on(int year, int month, int day);               // None = no holiday is near

class Random {                                              // xorshift
 public:
  void seed(uint32_t s) { s_ = s * 2654435761u | 1; }
  uint32_t operator()(uint32_t lo, uint32_t hi);            // both included
 private:
  uint32_t s_ = 1;
};

// A bunny that crosses the touch strip, or eggs that fall over the keys.
class Visit {
 public:
  enum Kind : uint8_t { None, Bunny, Eggs };
  void start(Kind k, const proto::Model& m, uint32_t now, Random& r);
  void end() { kind_ = None; }
  Kind kind() const { return kind_; }
  bool over(uint32_t now) const;
  Sprites on_key(int key, uint32_t now) const;
  Sprites on_dial(int dial, uint32_t now) const;
  bool hit(int x, uint32_t now) const;                      // is the bunny here on the strip?
 private:
  struct Drop { uint32_t at; float x, turn, spin; int style; };
  struct Place { float x, hop; };
  Place bunny(uint32_t now) const;
  Kind kind_ = None;
  const proto::Model* m_ = nullptr;
  uint32_t at_ = 0;
  bool left_ = false;                                       // runs to the left
  float rest_ = 0;                                          // where it stops to look around
  std::vector<Drop> drops_;
};

// Eggs look out of the grass one at a time, and a press catches them before they hide.
class EggHunt {
 public:
  static constexpr int EGGS = 12;
  enum Tile : uint8_t { Grass, Egg, Caught, Nothing };      // Nothing: pressed, but there was no egg
  struct Look { Tile tile; int style; bool operator==(const Look&) const = default; };
  void start(int keys, uint32_t now, uint32_t wait, Random r);
  void press(int key, uint32_t now);
  void tick(uint32_t now);
  void end() { on_ = false; }
  bool running() const { return on_; }
  bool finished() const { return on_ && shown_ == EGGS && egg_ < 0 && !mark_until_; }
  int found() const { return found_; }
  Look at(int key) const;
  int basket(int i) const { return i < found_ ? styles_[i] : -1; }   // style of the i-th egg found
 private:
  bool on_ = false;
  int keys_ = 0, shown_ = 0, found_ = 0, egg_ = -1, style_ = 0, last_ = -1;
  int mark_ = -1;                                           // key that shows how the last press went
  bool good_ = false;
  uint32_t next_ = 0, mark_until_ = 0;
  int styles_[EGGS] = {};
  Random rnd_;
};
