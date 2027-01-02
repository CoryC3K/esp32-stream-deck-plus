idf_component_register(SRCS "main.cpp" "deck_usb.cpp" "net.cpp" "ha.cpp" "web.cpp" "store.cpp" "native_server.cpp"
  INCLUDE_DIRS "."
  REQUIRES core usb esp_wifi esp_eth esp_netif nvs_flash esp_http_server esp_http_client app_update
           esp_websocket_client mdns esp_timer driver mbedtls json esp_app_format esp_psram
  EMBED_FILES ../assets/mdi.ttf ../assets/roboto.ttf ../assets/icons.txt ../assets/easter.bin ../assets/mdi.woff2
              ../build_web/index.html.gz ../build_web/icons.txt.gz
  EMBED_TXTFILES ../default_layout.json)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
