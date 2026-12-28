#include "ha.h"
#include <atomic>
#include <esp_crt_bundle.h>
#include <esp_log.h>
#include <esp_websocket_client.h>

static const char* TAG = "ha";
static esp_websocket_client_handle_t ws;
static std::function<void(std::string&&)> text_cb;
static std::function<void()> drop_cb;
static std::string buf;
static bool skipping;

HaAddress ha_parse(std::string s) {
  HaAddress a;
  auto cut = [&](const char* p) {
    if (s.rfind(p, 0) != 0) return false;
    s.erase(0, strlen(p));
    return true;
  };
  while (!s.empty() && isspace((unsigned char)s.front())) s.erase(0, 1);
  if (cut("https://") || cut("wss://")) a.tls = true;
  else if (!cut("http://")) cut("ws://");
  s.erase(std::min(s.find_first_of("/ \t\r\n?#"), s.size()));
  if (!s.empty() && s.find(':') == std::string::npos) s += a.tls ? ":443" : ":8123";
  a.host = s;
  return a;
}

static void handler(void*, esp_event_base_t, int32_t id, void* data) {
  auto* d = (esp_websocket_event_data_t*)data;
  switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
      ESP_LOGI(TAG, "connected");
      buf.clear();
      skipping = false;
      break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_ERROR:
      drop_cb();
      break;
    case WEBSOCKET_EVENT_DATA:
      if (d->op_code > 2) break;                         // ping, pong, close
      if (d->op_code != 0 && d->payload_offset == 0) { buf.clear(); skipping = false; }
      if (buf.size() + d->data_len > 1024 * 1024) skipping = true;
      if (skipping) break;
      buf.append(d->data_ptr, d->data_len);
      if (d->fin && d->payload_offset + d->data_len >= d->payload_len && !buf.empty()) {
        text_cb(std::move(buf));
        buf = {};
      }
      break;
  }
}
void ha_start(const HaAddress& a, std::function<void(std::string&&)> t, std::function<void()> drop) {
  ha_stop();
  text_cb = std::move(t);
  drop_cb = std::move(drop);
  const std::string uri = (a.tls ? "wss://" : "ws://") + a.host + "/api/websocket";
  ESP_LOGI(TAG, "connecting to %s", uri.c_str());
  esp_websocket_client_config_t c = {};
  c.uri = uri.c_str();
  c.buffer_size = 4096;
  c.task_stack = 8192;
  c.reconnect_timeout_ms = 5000;
  c.enable_close_reconnect = true;                       // Home Assistant closes politely when it restarts
  c.network_timeout_ms = 8000;
  c.ping_interval_sec = 15;
  c.pingpong_timeout_sec = 40;
  if (a.tls) c.crt_bundle_attach = esp_crt_bundle_attach;
  ws = esp_websocket_client_init(&c);
  if (!ws) { ESP_LOGE(TAG, "bad address"); return; }
  esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, handler, nullptr);
  esp_websocket_client_start(ws);
}
void ha_stop() {
  if (!ws) return;
  esp_websocket_client_stop(ws);
  esp_websocket_client_destroy(ws);
  ws = nullptr;
}
void ha_send(const std::string& s) {
  if (!ws || esp_websocket_client_send_text(ws, s.data(), s.size(), pdMS_TO_TICKS(2000)) < 0) ESP_LOGW(TAG, "send failed");
}
