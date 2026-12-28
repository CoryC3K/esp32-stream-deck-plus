// Stream Deck + USB reports. See docs.elgato.com/streamdeck/hid/stream-deck-plus
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace proto {
constexpr uint16_t VID = 0x0FD9, PID_PLUS = 0x0084;
constexpr size_t OUT_REPORT = 1024, FEATURE_REPORT = 32;
constexpr int KEYS = 8, DIALS = 4, KEY_PX = 120, STRIP_W = 800, STRIP_H = 100;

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
  void reset() { keys_ = dials_ = 0; }
 private:
  uint8_t keys_ = 0, dials_ = 0;
};

// Fill one 1024-byte report with page `page` of a JPEG. Returns false past the last page.
bool key_page(uint8_t* out, int key, const uint8_t* jpg, size_t len, unsigned page);
bool strip_page(uint8_t* out, int x, int w, const uint8_t* jpg, size_t len, unsigned page);
void brightness(uint8_t* out32, int percent);

// The host can only send 64-byte interrupt packets at full speed, but many Stream Decks keep
// advertising their high-speed sizes. Fixes the host's copy of the config descriptor.
// (Method from Joe Angell's DeckKit, MIT.)
struct Pipes { uint8_t iface = 0, in = 0, out = 0; uint16_t in_mps = 0, out_mps = 0; };
bool find_pipes(uint8_t* config, size_t len, Pipes& p);
}  // namespace proto
