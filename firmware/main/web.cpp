#include "web.h"
#include <algorithm>
#include <atomic>
#include <cJSON.h>
#include <cstring>
#include <vector>
#include <esp_app_desc.h>
#include <esp_attr.h>
#include <esp_app_format.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include "deck_usb.h"
#include "ha.h"
#include "net.h"
#include "store.h"

static const char* TAG = "web";
static WebHooks hooks;

#define FILE(sym) extern const uint8_t sym##_start[] asm("_binary_" #sym "_start"), sym##_end[] asm("_binary_" #sym "_end")
FILE(index_html_gz);
FILE(icons_txt_gz);
FILE(mdi_woff2);

// ---------------------------------------------------------------- recent log lines, for the web page
// Not cleared by a restart, so that the reason for one can still be read afterwards.
static constexpr size_t RING = 32768;
static constexpr uint32_t RING_MAGIC = 0x10660001;
__NOINIT_ATTR static char ring[RING];
__NOINIT_ATTR static size_t ring_pos;
__NOINIT_ATTR static uint32_t ring_full, ring_magic;
static portMUX_TYPE ring_mux = portMUX_INITIALIZER_UNLOCKED;
static int log_hook(const char* f, va_list v) {
  char line[200];
  va_list c;
  va_copy(c, v);
  int n = std::min<int>(vsnprintf(line, sizeof line, f, c), sizeof line - 1);
  va_end(c);
  if (n > 0) {
    portENTER_CRITICAL(&ring_mux);
    for (int i = 0; i < n; i++) {
      ring[ring_pos++] = line[i];
      if (ring_pos == RING) { ring_pos = 0; ring_full = 1; }
    }
    portEXIT_CRITICAL(&ring_mux);
  }
  return vprintf(f, v);
}
void log_capture_start() {
  if (ring_magic != RING_MAGIC || ring_pos >= RING || ring_full > 1 || esp_reset_reason() == ESP_RST_POWERON) {
    ring_magic = RING_MAGIC;
    ring_pos = ring_full = 0;
  } else {                                      // whatever a crash may have left behind
    for (size_t i = 0; i < (ring_full ? RING : ring_pos); i++)
      if ((unsigned char)ring[i] < 32 && !strchr("\r\n\t\033", ring[i] ? ring[i] : 'x')) ring[i] = '?';
  }
  esp_log_set_vprintf(log_hook);
  ESP_LOGW(TAG, "======== started, reason: %s ========", restart_reason().c_str());
}
std::string restart_reason() {
  switch (const int r = esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restarted by the firmware";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "power too low";
    default: return "code " + std::to_string(r);
  }
}
static std::atomic<bool> updating{false};
bool web_updating() { return updating; }

// ---------------------------------------------------------------- helpers
static esp_err_t fail(httpd_req_t* r, const char* status, const std::string& why) {
  httpd_resp_set_status(r, status);
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  return httpd_resp_send(r, why.data(), why.size());
}
static esp_err_t json(httpd_req_t* r, const std::string& s) {
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, s.data(), s.size());
}
static std::string header(httpd_req_t* r, const char* name) {
  size_t n = httpd_req_get_hdr_value_len(r, name);
  if (!n) return "";
  std::string s(n + 1, 0);
  if (httpd_req_get_hdr_value_str(r, name, s.data(), n + 1) != ESP_OK) return "";
  s.resize(n);
  return s;
}
static bool from_hotspot(httpd_req_t* r) {
  sockaddr_storage a;
  socklen_t n = sizeof a;
  if (getsockname(httpd_req_to_sockfd(r), (sockaddr*)&a, &n)) return false;
  if (a.ss_family == AF_INET) return ((sockaddr_in*)&a)->sin_addr.s_addr == SETUP_IP;
  uint32_t v4;
  memcpy(&v4, (uint8_t*)&((sockaddr_in6*)&a)->sin6_addr + 12, 4);
  return v4 == SETUP_IP;
}
// Only answer to names a home network would use, so an outside web page cannot reach in.
static bool local_name(httpd_req_t* r) {
  std::string h = header(r, "Host");
  h = h.substr(0, h.find(':'));
  if (h.find('.') == std::string::npos) return true;
  if (std::all_of(h.begin(), h.end(), [](char c) { return c == '.' || (c >= '0' && c <= '9'); })) return true;
  for (const char* s : {".local", ".lan", ".home", ".internal", ".home.arpa", ".localdomain"}) {
    size_t n = strlen(s);
    if (h.size() > n && !h.compare(h.size() - n, n, s)) return true;
  }
  return false;
}
static bool guard(httpd_req_t* r, bool setup_ok = false) {
  if (!local_name(r)) { fail(r, "403 Forbidden", "Open this page by its IP address or deck.local."); return false; }
  if (from_hotspot(r) && !setup_ok) { fail(r, "403 Forbidden", "Only Wi-Fi setup is available on this hotspot."); return false; }
  if (r->method != HTTP_GET && header(r, "X-Deck") != "1") { fail(r, "403 Forbidden", "Missing header."); return false; }
  return true;
}
static bool body(httpd_req_t* r, std::string& s, size_t max) {
  if (r->content_len > max) { fail(r, "413 Content Too Large", "That is too big to save."); return false; }
  s.resize(r->content_len);
  size_t got = 0;
  int idle = 0;
  while (got < s.size()) {
    int n = httpd_req_recv(r, s.data() + got, s.size() - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT && ++idle < 4) continue;
    if (n <= 0) return false;
    got += n;
  }
  return true;
}
static std::string field(const cJSON* o, const char* k) {
  const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
  return cJSON_IsString(v) ? v->valuestring : "";
}

// ---------------------------------------------------------------- pages
static esp_err_t asset(httpd_req_t* r, const char* type, bool gz, const uint8_t* a, const uint8_t* b, const char* cache) {
  httpd_resp_set_type(r, type);
  if (gz) httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(r, "Cache-Control", cache);
  return httpd_resp_send(r, (const char*)a, b - a);
}
static esp_err_t to_setup(httpd_req_t* r) {   // phones probing for a login page
  httpd_resp_set_status(r, "302 Found");
  httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
  return httpd_resp_send(r, nullptr, 0);
}
static esp_err_t get_index(httpd_req_t* r) {
  if (from_hotspot(r) && !local_name(r)) return to_setup(r);
  return guard(r, true) ? asset(r, "text/html; charset=utf-8", true, index_html_gz_start, index_html_gz_end, "no-cache") : ESP_OK;
}
static esp_err_t get_icons(httpd_req_t* r) { return asset(r, "text/plain", true, icons_txt_gz_start, icons_txt_gz_end, "max-age=604800"); }
static esp_err_t get_font(httpd_req_t* r) { return asset(r, "font/woff2", false, mdi_woff2_start, mdi_woff2_end, "max-age=604800"); }

static esp_err_t get_status(httpd_req_t* r) {
  if (!guard(r, true)) return ESP_OK;
  cJSON* o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "version", esp_app_get_description()->version);
  cJSON_AddBoolToObject(o, "setup", from_hotspot(r));
  cJSON_AddStringToObject(o, "restart_reason", restart_reason().c_str());
  if (!from_hotspot(r)) {
    DeckInfo d = deck_usb_info();
    cJSON_AddBoolToObject(o, "deck", d.attached);
    cJSON_AddStringToObject(o, "deck_text", d.text.c_str());
    cJSON_AddNumberToObject(o, "images", d.images);
    cJSON_AddNumberToObject(o, "usb_errors", d.errors);
    cJSON_AddStringToObject(o, "ip", net_ip().c_str());
    cJSON_AddNumberToObject(o, "rssi", net_rssi());
    cJSON_AddStringToObject(o, "ha_host", store_get("ha").c_str());
    cJSON_AddBoolToObject(o, "has_token", !store_get("token").empty());
    cJSON_AddNumberToObject(o, "uptime", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddNumberToObject(o, "free_internal", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(o, "free_psram", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    const WebHooks::Info l = hooks.layout_info();
    cJSON_AddNumberToObject(o, "layout_rev", l.rev);
    cJSON_AddBoolToObject(o, "filled", l.filled);
    cJSON_AddBoolToObject(o, "filling", l.filling);
    cJSON_AddItemToObject(o, "app", cJSON_Parse(hooks.app_status().c_str()));
  }
  char* p = cJSON_PrintUnformatted(o);
  std::string s = p ? p : "{}";
  cJSON_free(p);
  cJSON_Delete(o);
  return json(r, s);
}
static esp_err_t get_layout(httpd_req_t* r) { return guard(r) ? json(r, hooks.layout()) : ESP_OK; }
static esp_err_t put_layout(httpd_req_t* r) {
  std::string b;
  if (!guard(r) || !body(r, b, 40000)) return ESP_OK;
  std::string e = hooks.save_layout(b);
  return e.empty() ? json(r, "{\"ok\":true}") : fail(r, "400 Bad Request", e);
}
static esp_err_t get_scan(httpd_req_t* r) { return guard(r, true) ? json(r, net_scan()) : ESP_OK; }
static esp_err_t get_find(httpd_req_t* r) { return guard(r) ? json(r, net_find_ha()) : ESP_OK; }

static void restart_soon() {
  esp_timer_handle_t t;
  esp_timer_create_args_t a = {};
  a.callback = [](void*) { esp_restart(); };
  esp_timer_create(&a, &t);
  esp_timer_start_once(t, 1200000);
}
static esp_err_t post_wifi(httpd_req_t* r) {
  std::string b;
  if (!guard(r, true) || !body(r, b, 1000)) return ESP_OK;
  cJSON* o = cJSON_Parse(b.c_str());
  std::string ssid = field(o, "ssid"), pass = field(o, "pass");
  cJSON_Delete(o);
  if (ssid.empty() || ssid.size() > 32) return fail(r, "400 Bad Request", "Enter the name of your Wi-Fi network.");
  if (!pass.empty() && (pass.size() < 8 || pass.size() > 63)) return fail(r, "400 Bad Request", "A Wi-Fi password has 8 to 63 characters.");
  if (!store_set("ssid", ssid) || !store_set("pass", pass)) return fail(r, "500 Internal Server Error", "Could not save that.");
  json(r, "{\"ok\":true}");
  restart_soon();
  return ESP_OK;
}
static esp_err_t post_ha(httpd_req_t* r) {
  std::string b;
  if (!guard(r) || !body(r, b, 3000)) return ESP_OK;
  cJSON* o = cJSON_Parse(b.c_str());
  std::string e = hooks.save_ha(field(o, "host"), field(o, "token"));
  cJSON_Delete(o);
  return e.empty() ? json(r, "{\"ok\":true}") : fail(r, "400 Bad Request", e);
}

// Asks Home Assistant for a compact list of everything a key could use, and passes it straight on.
static const char ENTITY_TEMPLATE[] =
    "{%- set d = ['light','switch','cover','scene','script','button','input_button','input_boolean','fan','media_player',"
    "'lock','automation','climate','humidifier','siren','vacuum','valve','group','sensor','binary_sensor'] -%}"
    "[{%- for s in states if s.domain in d -%}"
    "{{ [s.entity_id, s.name, s.state[:24], area_name(s.entity_id) or ''] | to_json }}{{ ',' if not loop.last }}"
    "{%- endfor -%}]";
static esp_err_t get_entities(httpd_req_t* r) {
  if (!guard(r)) return ESP_OK;
  const HaAddress a = ha_parse(store_get("ha"));
  const std::string token = store_get("token");
  if (a.host.empty() || token.empty()) return fail(r, "409 Conflict", "Connect to Home Assistant first.");
  const std::string url = (a.tls ? "https://" : "http://") + a.host + "/api/template", auth = "Bearer " + token;
  cJSON* o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "template", ENTITY_TEMPLATE);
  char* p = cJSON_PrintUnformatted(o);
  std::string req = p ? p : "";
  cJSON_free(p);
  cJSON_Delete(o);
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.method = HTTP_METHOD_POST;
  c.timeout_ms = 15000;
  c.buffer_size_tx = 1024;
  if (a.tls) c.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t h = esp_http_client_init(&c);
  if (!h) return fail(r, "502 Bad Gateway", "The Home Assistant address does not look right.");
  esp_http_client_set_header(h, "Authorization", auth.c_str());
  esp_http_client_set_header(h, "Content-Type", "application/json");
  esp_err_t e = esp_http_client_open(h, req.size());
  int code = 0;
  if (e == ESP_OK && esp_http_client_write(h, req.data(), req.size()) == (int)req.size()) {
    esp_http_client_fetch_headers(h);
    code = esp_http_client_get_status_code(h);
  }
  if (code == 200) {
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    std::vector<char> b(4096);
    int n;
    while ((n = esp_http_client_read(h, b.data(), b.size())) > 0)
      if (httpd_resp_send_chunk(r, b.data(), n) != ESP_OK) break;
    if (n == 0) httpd_resp_send_chunk(r, nullptr, 0);
  } else if (code == 401) {
    fail(r, "502 Bad Gateway", "Home Assistant only lists its devices for a token from an administrator account.");
  } else {
    fail(r, "502 Bad Gateway", code ? "Home Assistant answered with error " + std::to_string(code) + "." : "Could not reach Home Assistant.");
  }
  esp_http_client_cleanup(h);
  return ESP_OK;
}

static esp_err_t post_update(httpd_req_t* r) {
  if (!guard(r)) return ESP_OK;
  struct Busy { Busy() { updating = true; } ~Busy() { updating = false; } } busy;
  const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
  esp_ota_handle_t h;
  if (!part || r->content_len < 100000 || r->content_len > part->size) return fail(r, "400 Bad Request", "That is not a firmware update file.");
  if (esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &h) != ESP_OK) return fail(r, "500 Internal Server Error", "Could not start the update.");
  std::vector<char> b(8192);
  size_t got = 0;
  int idle = 0;
  esp_err_t e = ESP_OK;
  while (got < r->content_len && e == ESP_OK) {
    int n = httpd_req_recv(r, b.data(), std::min(b.size(), r->content_len - got));
    if (n == HTTPD_SOCK_ERR_TIMEOUT && ++idle < 6) continue;
    if (n <= 0) { e = ESP_FAIL; break; }
    idle = 0;
    if (got == 0) {  // refuse the full first-install image and other projects early
      const size_t off = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
      auto* d = (const esp_app_desc_t*)(b.data() + off);
      if ((size_t)n < off + sizeof *d || d->magic_word != ESP_APP_DESC_MAGIC_WORD || strcmp(d->project_name, "streamdeck")) {
        esp_ota_abort(h);
        fail(r, "400 Bad Request", "That is not an update file for this deck. Use the streamdeck-update file.");
        return ESP_FAIL;                                // closes the connection, the rest is unread
      }
    }
    e = esp_ota_write(h, b.data(), n);
    got += n;
  }
  if (e != ESP_OK) { esp_ota_abort(h); return ESP_FAIL; }
  if (esp_ota_end(h) != ESP_OK || esp_ota_set_boot_partition(part) != ESP_OK)
    return fail(r, "400 Bad Request", "The file is damaged. The old firmware is still running.");
  ESP_LOGI(TAG, "update stored, restarting");
  json(r, "{\"ok\":true}");
  restart_soon();
  return ESP_OK;
}
static esp_err_t get_log(httpd_req_t* r) {
  if (!guard(r)) return ESP_OK;
  std::string s(RING, 0);
  portENTER_CRITICAL(&ring_mux);
  const size_t pos = ring_pos;
  const bool full = ring_full;
  portEXIT_CRITICAL(&ring_mux);
  if (full) { memcpy(s.data(), ring + pos, RING - pos); memcpy(s.data() + RING - pos, ring, pos); }
  else { memcpy(s.data(), ring, pos); s.resize(pos); }
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  return httpd_resp_send(r, s.data(), s.size());
}
static esp_err_t get_frame(httpd_req_t* r) {
  if (!guard(r)) return ESP_OK;
  Jpeg j = deck_usb_frame(atoi(r->uri + strlen("/api/frame/")));
  if (j.empty()) return fail(r, "404 Not Found", "Nothing drawn yet.");
  httpd_resp_set_type(r, j[0] == 'B' ? "image/bmp" : "image/jpeg");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, (const char*)j.data(), j.size());
}
// {"type":0,"index":3,"value":0,"x":0,"x2":0}: the same events the deck sends.
static esp_err_t post_input(httpd_req_t* r) {
  std::string b;
  if (!guard(r) || !body(r, b, 500)) return ESP_OK;
  cJSON* o = cJSON_Parse(b.c_str());
  auto num = [&](const char* k) { const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsNumber(v) ? v->valueint : 0; };
  const int t = num("type"), i = num("index");
  const bool ok = o && t >= 0 && t <= proto::Event::Swipe && i >= 0 && i < (t <= 1 ? proto::MAX_KEYS : proto::DIALS);
  if (ok) {
    proto::Event e{(proto::Event::Type)t};
    e.index = i; e.value = num("value"); e.x = num("x"); e.x2 = num("x2");
    hooks.input(e);
  }
  cJSON_Delete(o);
  return ok ? json(r, "{\"ok\":true}") : fail(r, "400 Bad Request", "Bad event.");
}
static esp_err_t not_found(httpd_req_t* r, httpd_err_code_t) {
  if (from_hotspot(r)) return to_setup(r);
  return fail(r, "404 Not Found", "Not found");
}

void web_start(WebHooks h) {
  hooks = std::move(h);
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.max_uri_handlers = 20;
  c.stack_size = 10240;
  c.lru_purge_enable = true;
  c.uri_match_fn = httpd_uri_match_wildcard;
  c.max_open_sockets = 7;
  httpd_handle_t s = nullptr;
  ESP_ERROR_CHECK(httpd_start(&s, &c));
  auto on = [&](httpd_method_t m, const char* uri, esp_err_t (*f)(httpd_req_t*)) {
    httpd_uri_t u = {};
    u.uri = uri; u.method = m; u.handler = f;
    ESP_ERROR_CHECK(httpd_register_uri_handler(s, &u));
  };
  on(HTTP_GET, "/", get_index);
  on(HTTP_GET, "/icons.txt", get_icons);
  on(HTTP_GET, "/mdi.woff2", get_font);
  on(HTTP_GET, "/api/status", get_status);
  on(HTTP_GET, "/api/layout", get_layout);
  on(HTTP_PUT, "/api/layout", put_layout);
  on(HTTP_GET, "/api/entities", get_entities);
  on(HTTP_GET, "/api/scan", get_scan);
  on(HTTP_GET, "/api/find", get_find);
  on(HTTP_POST, "/api/wifi", post_wifi);
  on(HTTP_POST, "/api/ha", post_ha);
  on(HTTP_POST, "/api/update", post_update);
  on(HTTP_POST, "/api/input", post_input);
  on(HTTP_GET, "/api/log", get_log);
  on(HTTP_GET, "/api/frame/*", get_frame);
  httpd_register_err_handler(s, HTTPD_404_NOT_FOUND, not_found);
}
