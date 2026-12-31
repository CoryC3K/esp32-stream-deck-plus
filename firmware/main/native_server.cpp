#include "native_server.h"
#include <list>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include "net.h"

static const char* TAG = "native";
static NativeServer server;
struct Client { int fd; NativeApi api; int64_t heard; };
static constexpr size_t MAX_CLIENTS = 3;       // one stays connected, setting it up again needs a second one
static constexpr int64_t SILENCE = 150 * 1000000LL;   // Home Assistant sends something every 20 s

static bool flush(int fd, const std::string& out) {   // never waits: these few bytes fit, or the other side is gone
  return out.empty() || send(fd, out.data(), out.size(), MSG_DONTWAIT) == (int)out.size();
}
static int listen_on(uint16_t port) {
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) return -1;
  const int on = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  if (bind(s, (sockaddr*)&a, sizeof a) || listen(s, 2)) { close(s); return -1; }
  return s;
}
static void native_task(void*) {
  int door;
  while ((door = listen_on(NativeApi::PORT)) < 0) vTaskDelay(pdMS_TO_TICKS(5000));
  std::list<Client> clients;
  for (;;) {
    fd_set r;
    FD_ZERO(&r);
    FD_SET(door, &r);
    int top = door;
    for (auto& c : clients) { FD_SET(c.fd, &r); top = std::max(top, c.fd); }
    timeval t = {.tv_sec = clients.empty() ? 60 : 0, .tv_usec = clients.empty() ? 0 : 250000};
    const int n = select(top + 1, &r, nullptr, nullptr, &t);
    if (n < 0) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
    const int64_t now = esp_timer_get_time();
    NativeApi::State state;
    bool asked = false;
    for (auto c = clients.begin(); c != clients.end();) {
      bool ok = now - c->heard < SILENCE;
      std::string out;
      if (n > 0 && FD_ISSET(c->fd, &r)) {
        char b[256];
        const int got = recv(c->fd, b, sizeof b, MSG_DONTWAIT);
        c->heard = now;
        ok = got > 0 && c->api.feed(b, got, out);
      }
      if (ok && c->api.subscribed()) {
        if (!asked) { state = server.state(); asked = true; }
        ok = c->api.update(state, now / 1000, out);
      }
      ok &= flush(c->fd, out);
      if (ok) { ++c; continue; }
      if (c->api.subscribed()) ESP_LOGI(TAG, "Home Assistant's device connection closed");
      close(c->fd);
      c = clients.erase(c);
    }
    if (n > 0 && FD_ISSET(door, &r)) {
      sockaddr_in own = {};
      socklen_t len = sizeof own;
      const int fd = accept(door, nullptr, nullptr);
      if (fd < 0) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
      // Not for the setup hotspot, whose password everybody knows.
      if (clients.size() >= MAX_CLIENTS || getsockname(fd, (sockaddr*)&own, &len) || own.sin_addr.s_addr == SETUP_IP) { close(fd); continue; }
      const int on = 1;
      setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
      clients.push_back({fd, NativeApi(server.info(), server.hooks), now});
    }
  }
}
void native_start(NativeServer s) {
  server = std::move(s);
  xTaskCreate(native_task, "native", 6144, nullptr, 3, nullptr);
}
