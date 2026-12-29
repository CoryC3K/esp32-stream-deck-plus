#pragma once
#include <functional>
#include <string>
#include "proto.h"
struct WebHooks {
  std::function<std::string()> app_status;                       // JSON object
  std::function<std::string()> layout;                           // JSON as saved
  std::function<std::string(const std::string&)> save_layout;    // "" or what is wrong
  std::function<std::string(const std::string& host, const std::string& token)> save_ha;
  std::function<void(const proto::Event&)> input;
  struct Info { int rev; bool filled, filling; };       // rev counts changes, filled: not by a person
  std::function<Info()> layout_info;
};
void web_start(WebHooks h);
void log_capture_start();            // keeps what was logged before a restart, but not through a power cycle
bool web_updating();                 // a firmware update is being received
std::string restart_reason();
