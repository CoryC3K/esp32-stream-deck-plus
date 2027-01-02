# Building from source

[Back to the main page](../README.md)

Install [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) **5.5.7** or a later 5.5, run its export script,
then `bash firmware/build.sh`. It also fills `docs/`, which is the installer page. `bash firmware/tests/run.sh` tests the deck logic on a PC.

| Folder | Contents |
|---|---|
| `firmware/core` | Deck logic and drawing. Knows nothing about the ESP32. |
| `firmware/main` | USB, Wi-Fi, Home Assistant connection and web server |
| `firmware/assets/art` | Draws the Easter pictures and packs them into `easter.bin`. Only needed to change them. |
| `firmware/web` | The layout editor |
| `firmware/default_layout.json` | What a new deck starts with |
| `firmware/tests` | Tests that run on a PC |
| `docs` | The installer page and the firmware it installs |
