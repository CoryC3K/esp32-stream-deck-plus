#pragma once
#include <cstdint>
#include <string>
constexpr const char* SETUP_SSID = "StreamDeck-Setup";
constexpr const char* SETUP_PASS = "streamdeck";
constexpr const char* HOSTNAME = "deck";
constexpr uint32_t SETUP_IP = 0x0104A8C0;   // 192.168.4.1, as lwIP stores it

void net_start(const std::string& ssid, const std::string& pass);
bool net_online();
bool net_setup_mode();          // the setup hotspot is on
std::string net_ip();
std::string net_mac();          // aa:bb:cc:dd:ee:ff
std::string net_name();         // unique for each board, for Home Assistant's device list
std::string net_problem();      // why Wi-Fi does not connect, in words, "" = nothing known
int net_rssi();
void net_power_save_early(bool on);   // before net_start
void net_power_save(bool on);
std::string net_scan();         // JSON array of names
std::string net_find_ha();      // JSON array of {"name", "host"}, takes a few seconds
