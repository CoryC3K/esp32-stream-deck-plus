#pragma once
#include <functional>
#include <string>
struct HaAddress { std::string host; bool tls = false; };   // host includes the port
HaAddress ha_parse(std::string typed);
void ha_start(const HaAddress& a, std::function<void(std::string&&)> on_text, std::function<void()> on_drop);
void ha_stop();
void ha_send(const std::string& s);
