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
};
void web_start(WebHooks h);
void log_capture_start();
