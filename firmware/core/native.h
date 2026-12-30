// The deck's side of ESPHome's native API, so that Home Assistant finds the deck by itself and adds it like an
// ESPHome device, with nothing to install. Unencrypted. One object for each connection.
// Protocol: github.com/esphome/esphome, components/api/api.proto
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

class NativeApi {
 public:
  static constexpr uint16_t PORT = 6053;
  struct Info {
    std::string name;                // unique on the network
    std::string mac;                 // AA:BB:CC:DD:EE:FF, this is what Home Assistant knows the deck by
    std::string version, model;
  };
  struct State { int brightness = 0; bool deck = false; bool operator==(const State&) const = default; };
  struct Hooks { std::function<void(int percent)> brightness; std::function<void()> restart; };

  NativeApi(Info i, Hooks h) : info_(std::move(i)), hooks_(std::move(h)) {}
  // What was received. Appends the answers to out. False: send out, then hang up.
  bool feed(const char* d, size_t n, std::string& out);
  // Call a few times a second. Reports a change once it has settled, so a turning dial doesn't flood the history.
  void update(const State& s, std::string& out);
  bool subscribed() const { return subscribed_; }

 private:
  bool message(uint32_t type, std::string_view body, std::string& out);
  Info info_;
  Hooks hooks_;
  std::string in_;
  bool greeted_ = false, subscribed_ = false, sent_any_ = false;
  State last_, sent_;
};
