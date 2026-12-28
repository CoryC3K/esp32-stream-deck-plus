# Third-party software

The license in [LICENSE](LICENSE) covers this project's own code. These parts belong to others and keep their own licenses.
The texts are in [LICENSES](LICENSES).

## In this repository

| Part | Where | License |
|---|---|---|
| DeckKit by Joe Angell: the method for oversized USB endpoints | `firmware/core/proto.h`, `proto.cpp` | MIT |
| Material Design Icons by Pictogrammers | `firmware/assets/mdi.*`, `icons.txt` | Apache 2.0 and the Pictogrammers Free License |
| Roboto Medium, a subset, by Google | `firmware/assets/roboto.ttf` | Apache 2.0 |
| stb_truetype and stb_image_write by Sean Barrett | `firmware/core/stb_*.h` | MIT or public domain, text in the files |
| mDNS 1.16.1 by Espressif, with later upstream fixes | `firmware/components/mdns` | Apache 2.0 |
| WebSocket client 1.9.0 by Espressif, with one local change marked "Local change" | `firmware/components/esp_websocket_client` | Apache 2.0 |
| ESP Web Tools 10.5.2 by the Open Home Foundation. Includes esptool-js, Improv Wi-Fi SDK and Material Web (Apache 2.0), Lit (BSD 3-Clause), pako (MIT and zlib) and tslib (0BSD) | `docs/esp-web-tools` | Apache 2.0 |

## In the built firmware (`docs/firmware`)

The firmware also contains ESP-IDF 5.5.7 by Espressif (Apache 2.0) and what comes with it:

| Part | License |
|---|---|
| ESP-IDF, including Espressif's precompiled Wi-Fi libraries | Apache 2.0, see `ESP-IDF-copyrights.rst` |
| FreeRTOS | MIT |
| lwIP | BSD |
| Mbed TLS | Apache 2.0 |
| wpa_supplicant | BSD |
| cJSON | MIT |
| http_parser | MIT |
| newlib | Several BSD-style licenses |
| GCC runtime libraries | GPL 3 with the GCC Runtime Library Exception, which allows this use |

Stream Deck is a trademark of Elgato (Corsair). Home Assistant and ESPHome are trademarks of the Open Home Foundation. They are named here only
to say what this works with.
