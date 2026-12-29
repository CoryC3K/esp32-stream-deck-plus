// Picks a few lights from Home Assistant, to put on the keys of a new deck.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "proto.h"

struct cJSON;

class Suggester {
 public:
  enum State { Idle, Busy, Done };
  // ask sends a command, given without its id: "type":"...",... It returns the id the command got.
  explicit Suggester(std::function<int(const std::string&)> ask) : ask_(std::move(ask)) {}
  void start(uint32_t now);
  void lost() { if (state_ == Busy) state_ = Idle; }     // the connection
  void tick(uint32_t now);
  // An answer from Home Assistant. True if it was for this.
  bool result(int id, bool ok, const cJSON* r);
  bool event(int id, const cJSON* e);
  State state() const { return state_; }
  // `starter` with lights on the empty keys and dials of its first page, "" = no lights found
  std::string fill(const std::string& starter, const proto::Model&) const;

 private:
  struct Light {
    std::string id, name, area, icon;
    bool used = false, on = false, dimmable = false, group = false;
  };
  void ask_lights(const cJSON* used);
  void take(const cJSON* rows);
  std::function<int(const std::string&)> ask_;
  State state_ = Idle;
  int usage_ = 0, list_ = 0, registry_ = 0;              // ids of the three questions
  uint32_t since_ = 0;
  std::vector<Light> lights_;                            // best first
};
