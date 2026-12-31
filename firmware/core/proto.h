// Stream Deck models and their USB reports. See docs.elgato.com/streamdeck/hid
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace proto {
constexpr uint16_t VID = 0x0FD9, PID_PLUS = 0x0084;
constexpr size_t OUT_REPORT = 1024, MAX_REPORT = 8191, FEATURE_REPORT = 32;
constexpr int MAX_KEYS = 32, DIALS = 4, STRIP_W = 800, STRIP_H = 100;

struct Model {
  // How key images travel: most decks, the Mini, and the very first Stream Deck.
  enum Wire : uint8_t { Main, Mini, First };
  uint16_t pid;
  const char* name;
  int cols, rows, px;                // px: width and height of a key image
  Wire wire = Main;
  int dials = 0;                     // with dials comes the touch strip
  int touch = 0;                     // touch keys without a picture, they change pages (Neo)
  int bar_w = 0, bar_h = 0;          // small screen between them (Neo)
  int keys() const { return cols * rows; }
  bool bmp() const { return wire != Main; }          // instead of JPEG, so about ten times the data
};
const Model* find_model(uint16_t pid);               // nullptr = not supported
const Model& plus();

struct Event {
  enum Type : uint8_t { KeyDown, KeyUp, DialTurn, DialDown, DialUp, Tap, LongTap, Swipe } type;
  int index = 0;     // key or dial
  int value = 0;     // dial ticks, clockwise positive
  int x = 0, x2 = 0; // touch position; x2 is where a swipe ended
};

// Turns input reports into events. Keeps the last key/dial state to find edges.
class Decoder {
 public:
  void feed(const uint8_t* d, size_t n, std::vector<Event>& out);
  void reset(const Model& m) { model_ = &m; keys_ = dials_ = 0; }
 private:
  const Model* model_ = &plus();
  uint64_t keys_ = 0, dials_ = 0;
};

// Fill one report (up to MAX_REPORT bytes) with page `page` of an image. Returns its size, 0 past the last page.
size_t key_page(const Model& m, uint8_t* out, int key, const uint8_t* img, size_t len, unsigned page);
size_t strip_page(uint8_t* out, int x, int w, const uint8_t* jpg, size_t len, unsigned page);
size_t bar_page(uint8_t* out, const uint8_t* jpg, size_t len, unsigned page);
size_t brightness(const Model& m, uint8_t* out32, int percent);     // feature report, returns its size

// The host can only send 64-byte interrupt packets at full speed, but many Stream Decks keep
// advertising their high-speed sizes. Fixes the host's copy of the config descriptor.
// (Method from Joe Angell's DeckKit, MIT.)
// The first Stream Deck is the other way around: it does take the 512-byte packets it asks for, and only
// shows pictures that come that way. Found by Retsamel on a real one.
struct Pipes { uint8_t iface = 0, in = 0, out = 0; uint16_t in_mps = 0, out_mps = 0; };
bool find_pipes(uint8_t* config, size_t len, Pipes& p, bool first = false);
}  // namespace proto
