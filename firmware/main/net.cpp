#include "net.h"
#include <atomic>
#include <cJSON.h>
#include <cstring>
#include <set>
#include <vector>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <mdns.h>
#if CONFIG_DECK_EMULATED_ETHERNET
#include <esp_eth.h>
#include <esp_eth_mac_openeth.h>
#endif

static const char* TAG = "net";
static std::atomic<bool> online{false}, setup{false};
static std::atomic<uint32_t> ip{0};
static std::atomic<bool> have_ssid{false}, save_power{false};

void net_power_save_early(bool on) { save_power = on; }
bool net_online() { return online; }
bool net_setup_mode() { return setup; }
std::string net_ip() {
  char b[16];
  uint32_t a = ip;
  snprintf(b, sizeof b, IPSTR, (int)(a & 255), (int)(a >> 8 & 255), (int)(a >> 16 & 255), (int)(a >> 24));
  return b;
}

static std::atomic<int> trouble{0};   // last disconnect reason, -1 = joined but no address yet
static void got_ip(void*, esp_event_base_t, int32_t, void* d) {
  ip = ((ip_event_got_ip_t*)d)->ip_info.ip.addr;
  online = true;
  trouble = 0;
  ESP_LOGI(TAG, "online at %s", net_ip().c_str());
}
static void start_mdns() {
  ESP_ERROR_CHECK(mdns_init());
  mdns_hostname_set(HOSTNAME);
  mdns_instance_name_set("Stream Deck");
  mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0);
}

#if CONFIG_DECK_EMULATED_ETHERNET
void net_start(const std::string&, const std::string&) {
  esp_netif_config_t nc = ESP_NETIF_DEFAULT_ETH();
  esp_netif_t* n = esp_netif_new(&nc);
  eth_mac_config_t mc = ETH_MAC_DEFAULT_CONFIG();
  eth_phy_config_t pc = ETH_PHY_DEFAULT_CONFIG();
  pc.autonego_timeout_ms = 100;
  esp_eth_config_t ec = ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mc), esp_eth_phy_new_dp83848(&pc));
  esp_eth_handle_t h;
  ESP_ERROR_CHECK(esp_eth_driver_install(&ec, &h));
  ESP_ERROR_CHECK(esp_netif_attach(n, esp_eth_new_netif_glue(h)));
  esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip, nullptr);
  ESP_ERROR_CHECK(esp_eth_start(h));
  start_mdns();
}
int net_rssi() { return 0; }
std::string net_problem() { return ""; }
void net_power_save(bool) {}
std::string net_scan() { return "[]"; }
#else

// While the hotspot is on, every name leads to the setup page, so phones offer to open it.
static void dns_task(void*) {
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(53);
  a.sin_addr.s_addr = SETUP_IP;
  if (s < 0 || bind(s, (sockaddr*)&a, sizeof a) < 0) { ESP_LOGW(TAG, "no setup DNS"); if (s >= 0) close(s); vTaskDelete(nullptr); }
  uint8_t b[512];
  for (;;) {
    sockaddr_in from;
    socklen_t fl = sizeof from;
    int n = recvfrom(s, b, sizeof b - 16, 0, (sockaddr*)&from, &fl);
    if (n < 17 || (b[2] & 0x80) || b[4] || b[5] != 1) continue;
    int q = 12;
    while (q < n && b[q]) q += b[q] + 1;
    q += 5;                                             // end of the question
    if (q > n) continue;
    const bool is_a = b[q - 4] == 0 && b[q - 3] == 1;
    b[2] = 0x84; b[3] = 0;
    b[6] = 0; b[7] = is_a; memset(b + 8, 0, 4);
    if (is_a) {
      const uint8_t ans[12] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4};
      const uint32_t addr = SETUP_IP;
      memcpy(b + q, ans, 12);
      memcpy(b + q + 12, &addr, 4);
      q += 16;
    }
    sendto(s, b, q, 0, (sockaddr*)&from, fl);
  }
}
static void open_setup() {
  if (setup.exchange(true)) return;
  wifi_config_t c = {};
  strcpy((char*)c.ap.ssid, SETUP_SSID);
  strcpy((char*)c.ap.password, SETUP_PASS);
  c.ap.max_connection = 4;
  c.ap.authmode = WIFI_AUTH_WPA2_PSK;
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  esp_wifi_set_config(WIFI_IF_AP, &c);
  ESP_LOGI(TAG, "setup hotspot \"%s\" is on", SETUP_SSID);
  static bool dns = false;
  if (!dns) { dns = true; xTaskCreate(dns_task, "dns", 4096, nullptr, 3, nullptr); }
}
static int64_t offline_since;
static std::atomic<bool> may_connect{false};   // not while a connection or DHCP is under way
static void wifi_event(void*, esp_event_base_t, int32_t id, void* d) {
  if (id == WIFI_EVENT_STA_START && have_ssid) esp_wifi_connect();
  if (id == WIFI_EVENT_STA_CONNECTED) trouble = -1;
  if (id == WIFI_EVENT_STA_DISCONNECTED) {
    may_connect = true;
    trouble = ((wifi_event_sta_disconnected_t*)d)->reason;
    if (online.exchange(false)) offline_since = esp_timer_get_time();
    ESP_LOGW(TAG, "Wi-Fi disconnected, reason %d", ((wifi_event_sta_disconnected_t*)d)->reason);
  }
}
static void watch_task(void*) {
  offline_since = esp_timer_get_time();
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(5000));
    if (online) {
      if (setup.exchange(false)) { ESP_LOGI(TAG, "setup hotspot is off"); esp_wifi_set_mode(WIFI_MODE_STA); }
      continue;
    }
    if (!have_ssid) continue;
    // Retrying moves the radio to other channels and drops hotspot users, so pause while someone is there.
    wifi_sta_list_t l = {};
    if (setup) esp_wifi_ap_get_sta_list(&l);
    if (!l.num && may_connect.exchange(false)) esp_wifi_connect();
    if (esp_timer_get_time() - offline_since > 120 * 1000000LL) open_setup();
  }
}
void net_start(const std::string& ssid, const std::string& pass) {
  esp_netif_t* sta = esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();
  esp_netif_set_hostname(sta, "stream-deck");
  wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&ic));
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, got_ip, nullptr);
  have_ssid = !ssid.empty();
  esp_wifi_set_mode(WIFI_MODE_STA);
  if (have_ssid) {
    wifi_config_t c = {};
    memcpy(c.sta.ssid, ssid.data(), std::min(ssid.size(), sizeof c.sta.ssid));
    memcpy(c.sta.password, pass.data(), std::min(pass.size(), sizeof c.sta.password));
    c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;           // pick the strongest access point
    c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    c.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    c.sta.pmf_cfg.capable = true;
    esp_wifi_set_config(WIFI_IF_STA, &c);
  } else open_setup();
  ESP_ERROR_CHECK(esp_wifi_start());
  net_power_save(save_power);
  start_mdns();
  xTaskCreate(watch_task, "net_watch", 4096, nullptr, 3, nullptr);
}
int net_rssi() {
  wifi_ap_record_t r;
  return online && esp_wifi_sta_get_ap_info(&r) == ESP_OK ? r.rssi : 0;
}
std::string net_problem() {
  switch (const int r = trouble) {
    case 0: return "";
    case -1: return "The router gave no address";
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD: return "Can't find the Wi-Fi network";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD: return "The Wi-Fi network's security type doesn't work here";
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE: return "Wi-Fi refused to connect. Is the password right?";
    default: return "Can't connect to Wi-Fi (reason " + std::to_string(r) + ")";
  }
}
void net_power_save(bool on) {
  save_power = on;
  esp_wifi_set_ps(on ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
}
std::string net_scan() {
  cJSON* out = cJSON_CreateArray();
  if (esp_wifi_scan_start(nullptr, true) == ESP_OK) {
    uint16_t n = 30;
    std::vector<wifi_ap_record_t> r(n);
    esp_wifi_scan_get_ap_records(&n, r.data());
    std::set<std::string> seen;
    for (int i = 0; i < n; i++) {
      std::string s = (char*)r[i].ssid;
      if (!s.empty() && seen.insert(s).second) cJSON_AddItemToArray(out, cJSON_CreateString(s.c_str()));
    }
  }
  char* p = cJSON_PrintUnformatted(out);
  std::string s = p ? p : "[]";
  cJSON_free(p);
  cJSON_Delete(out);
  return s;
}
#endif
