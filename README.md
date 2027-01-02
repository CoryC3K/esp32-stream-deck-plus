# Stream Deck for Home Assistant, on an ESP32-S3

Plug an Elgato Stream Deck into an ESP32-S3 board and it becomes a wireless control panel for Home Assistant.
There is no computer in between: the board is the USB host, joins your Wi-Fi and talks to Home Assistant directly.
It boots in seconds and runs from almost any USB-C phone charger, plugged into the board's **COM** port.

<a href="https://CoryC3K.github.io/esp32-stream-deck-plus/"><img src="docs/images/install-button.png" width="411" alt="Install it from your browser"></a>

<img src="docs/images/deck-photo.jpg" width="800" alt="A Stream Deck + running from a battery pack, with its main page: keys for lights, lamps, the garage and all off, and three dimmers and a thermostat on the touch strip">

- **Keys** switch lights, plugs, fans, scenes, locks, covers and more, and show their state live.
- **Dials** dim lights, change their color, and set volume, fan speed, covers or a thermostat.
- **[Change the layout in your browser](docs/editing.md).** No YAML and no reflashing.
- **Home Assistant discovers it** and can switch its screen off, change its page and set its brightness, also in automations.

![The deck with a demo home](docs/images/deck-home.png)

## New

- **An Easter theme.** Pastel keys with their own icons, a bunny on the touch strip, falling eggs and a secret egg hunt. Turn it on under **Settings**,
  all the time or only when Easter is near. See [Holiday themes](docs/using.md#holiday-themes).

  <img src="docs/images/easter.webp" width="600" alt="The demo home in the Easter theme: pastel keys with flower lamps and eggs, a bunny crossing the touch strip, falling eggs, then the egg hunt">

- **A dial's push can control another device** than turning it does, and a light's color page now has a dial for color temperature.
- **Home Assistant finds the deck by itself.** Add it with two clicks, without an add-on, HACS or YAML. See [The deck in Home Assistant](docs/home-assistant.md).
- **More Stream Decks, and testers wanted.** There is now support for the MK.2, V2, XL, Neo, Mini and the first Stream Deck, but it has hardly run on
  real ones, because I only have a Stream Deck +. Do you have one? Please try it and [tell me how it went](https://github.com/CoryC3K/esp32-stream-deck-plus/issues/new?title=Tested%20on%3A%20&body=%2A%2AWhich%20Stream%20Deck%3F%2A%2A%20%28model%2C%20and%20the%20USB%20ID%20from%20the%20log%20if%20you%20have%20it%29%0A%0A%2A%2AWhat%20works%3F%2A%2A%20%28pictures%2C%20right%20way%20up%2C%20every%20key%20does%20its%20own%20thing%2C%20brightness%2C%20unplugging%20and%20plugging%20back%20in%29%0A%0A%2A%2AWhat%20doesn%27t%3F%2A%2A%0A%0A%2A%2ALines%20from%20Settings%2C%20Log%20that%20start%20with%20%60deck%60%3A%2A%2A%20%28remove%20your%20network%20name%20and%20addresses%20first%29%0A). See [Supported decks](docs/supported-decks.md).

## What you need

- A **Stream Deck**. The Stream Deck + is [tested on a real one](docs/supported-decks.md), and one person got the first Stream Deck working with their own build.
- An **ESP32-S3 board, N16R8** (16 MB of flash, 8 MB of octal PSRAM), with two USB-C ports and solder pads on the back labeled **USB-OTG**.
  Boards sold under the same name differ, so [compare the photos](docs/setup.md#what-you-need) before you buy.
- A soldering iron and a multimeter.
- A USB data cable from the board to the deck.
- Power for the board: a USB-C phone charger or another USB supply that gives 5 V and at least 2 A, with a cable. It goes into **COM**, never into the port labeled USB.
- A 2.4 GHz Wi-Fi network.

## Quick install

It takes about 15 minutes. [Setup](docs/setup.md) has every step in detail, with photos and what to do when something doesn't work.

1. **Install** the firmware from the [installer page](https://CoryC3K.github.io/esp32-stream-deck-plus/), with the board's **COM** port plugged into your computer.
   Leave the deck unplugged.
2. **Wi-Fi:** on your phone, join `StreamDeck-Setup` with the password `streamdeck`, and enter your Wi-Fi details.
3. **Home Assistant:** open `http://deck.local`, or [the board's IP address](docs/setup.md#finding-the-ip-address) if that doesn't open, and follow the page. It finds Home Assistant and shows you how to make an access token.
4. **Solder** the two USB-OTG pads together, with everything unplugged, and check for a short. [Read this first](docs/setup.md#before-you-solder-read-this).
5. **Connect** the deck to the **USB** port, then power to the **COM** port.
6. **Choose what the keys do** on the same page as in step 3. See [Programming the keys and dials](docs/editing.md).

> **Warning: once the pads are bridged, never plug the port labeled USB into a computer, charger or power bank.**
> It can damage them or cause overheating. From then on, USB is only for the deck, and COM is for power and flashing.

## Guide

| Page | What's in it |
|---|---|
| [Setup](docs/setup.md) | The board, soldering, Wi-Fi, the access token, finding the deck's address, two decks |
| [Programming the keys and dials](docs/editing.md) | The editor in your browser, step by step, with pictures |
| [Using the deck](docs/using.md) | Keys, dials, decks with keys only, holiday themes, light shows |
| [The deck in Home Assistant](docs/home-assistant.md) | Discovery, controls for automations, the key editor in the menu, privacy and security |
| [Supported decks](docs/supported-decks.md) | Which models work, and what has been tested |
| [Updating and troubleshooting](docs/troubleshooting.md) | New versions, and what to do if something is wrong |
| [Building from source](docs/building.md) | ESP-IDF, the tests and the folders |

Everything stays on your network, but the deck's page has no password, so anyone on your network can open it. See [Privacy and security](docs/home-assistant.md#privacy-and-security).

## Credits and license

The firmware was written with Claude, Anthropic's AI, and tried out on real hardware.

The way it handles the deck's oversized USB endpoints follows Joe Angell's DeckKit (MIT).
[Retsamel](https://github.com/CoryC3K/esp32-stream-deck-plus/issues/4) found what the first Stream Deck needs, with the start sequence from dochevviktor's esp-deck. Icons are Material Design Icons by Pictogrammers and
the text is Roboto. The installer is [ESP Web Tools](https://esphome.github.io/esp-web-tools/) by the Open Home Foundation.
The full list is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The project's own code is under the [MIT license](LICENSE).

This is a hobby project. It is not made or endorsed by Elgato, Corsair, Espressif or Home Assistant.
