#include "store.h"
#include <nvs.h>
#include <nvs_flash.h>

static nvs_handle_t h;
void store_init() {
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    e = nvs_flash_init();
  }
  ESP_ERROR_CHECK(e);
  ESP_ERROR_CHECK(nvs_open("deck", NVS_READWRITE, &h));
}
std::string store_get(const char* key) {
  size_t n = 0;
  if (nvs_get_blob(h, key, nullptr, &n) != ESP_OK) return "";
  std::string s(n, 0);
  return nvs_get_blob(h, key, s.data(), &n) == ESP_OK ? s : "";
}
bool store_set(const char* key, const std::string& v) {
  esp_err_t e = v.empty() ? nvs_erase_key(h, key) : nvs_set_blob(h, key, v.data(), v.size());
  if (v.empty() && e == ESP_ERR_NVS_NOT_FOUND) return true;
  return e == ESP_OK && nvs_commit(h) == ESP_OK;
}
