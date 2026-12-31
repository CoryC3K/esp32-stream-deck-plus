// The deck's side of ESPHome's native API, so that Home Assistant finds the deck by itself and adds it like an
// ESPHome device, with nothing to install. Unencrypted. One object for each connection.
// Protocol: github.com/esphome/esphome, components/api/api.proto
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class NativeApi {
 public:
  static constexpr uint16_t PORT = 6053;
  struct Info {
    std::string name;                // unique on the network
    std::string mac;                 // AA:BB:CC:DD:EE:FF, this is what Home Assistant knows the deck by
    std::string version, model;
    std::vector<std::string> pages;  // names, each one different
    int pages_rev = 0;
  };
  struct State {
    int brightness = 0;
    bool deck = false, screen = true;
    int page = 0, pages_rev = 0;     // a different rev than in Info: the names have changed
    int rssi = 0;                    // dBm, 0 = unknown
    unsigned usb_errors = 0;
    uint32_t started = 0;            // in seconds since 1970, 0 = unknown
    bool operator==(const State&) const = default;
  };
  struct Hooks {
    std::function<void(int percent)> brightness;
    std::function<void()> restart;
    std::function<void(bool on)> screen;
    std::function<void(int index)> page;
    std::function<void(uint32_t now)> clock;   // the board has none, so it asks Home Assistant
  };

  NativeApi(Info i, Hooks h) : info_(std::move(i)), hooks_(std::move(h)) {}
  // What was received. Appends the answers to out. False: send out, then hang up.
  bool feed(const char* d, size_t n, std::string& out);
  // Call a few times a second. Reports a change once it has settled, so a turning dial doesn't flood the history.
  // The signal and the errors go out once a minute at most. now: in ms.
  // False: hang up. Home Assistant only asks for the names of the pages when it connects.
  bool update(const State& s, uint32_t now, std::string& out);
  bool subscribed() const { return subscribed_; }

 private:
  bool message(uint32_t type, std::string_view body, std::string& out);
  Info info_;
  Hooks hooks_;
  std::string in_;
  bool greeted_ = false, subscribed_ = false, sent_any_ = false;
  State last_, sent_;
  uint32_t slow_at_ = 0;
};
