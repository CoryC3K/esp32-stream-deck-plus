#!/usr/bin/env bash
# Builds the firmware and puts it in ../docs, where the browser installer reads it.
# Needs ESP-IDF 5.5.7 or a later 5.5 (run its export script first).
set -euo pipefail
cd "$(dirname "$0")"
# Up to 5.5.2 at least, the first message from Home Assistant can get stuck, and connecting takes many seconds.
if ! grep -A8 "^static int ws_poll_read" "$IDF_PATH/components/tcp_transport/transport_ws.c" | grep -q buffer_len; then
  echo "This ESP-IDF is too old. Use 5.5.7 or a later 5.5." >&2; exit 1
fi
mkdir -p build_web dist ../docs/firmware
gzip -9nc web/index.html > build_web/index.html.gz
gzip -9nc assets/icons.txt > build_web/icons.txt.gz
idf.py build
grep -q "^CONFIG_SPIRAM_MODE_OCT=y" sdkconfig || { echo "PSRAM is off in sdkconfig. Delete sdkconfig and build again." >&2; exit 1; }

# For the web page of a deck that is already set up: Settings, Firmware. Keeps its settings.
cp build/streamdeck.bin dist/streamdeck-update.bin
# Everything in one file, for esptool at address 0x0. Erases settings.
(cd build && python -m esptool --chip esp32s3 merge-bin -o ../dist/streamdeck-first-install.bin @flash_args)

# For the browser installer, in parts, so that installing again can keep the settings.
F=../docs/firmware
cp build/bootloader/bootloader.bin "$F/bootloader.bin"
cp build/partition_table/partition-table.bin "$F/partition-table.bin"
cp build/ota_data_initial.bin "$F/ota-data.bin"
cp build/streamdeck.bin "$F/streamdeck.bin"
cat > ../docs/manifest.json <<JSON
{
  "name": "Stream Deck + for Home Assistant",
  "version": "$(cat version.txt)",
  "new_install_prompt_erase": true,
  "new_install_improv_wait_time": 0,
  "builds": [
    {
      "chipFamily": "ESP32-S3",
      "parts": [
        { "path": "firmware/bootloader.bin", "offset": 0 },
        { "path": "firmware/partition-table.bin", "offset": 32768 },
        { "path": "firmware/ota-data.bin", "offset": 167936 },
        { "path": "firmware/streamdeck.bin", "offset": 196608 }
      ]
    }
  ]
}
JSON
ls -la dist "$F"
