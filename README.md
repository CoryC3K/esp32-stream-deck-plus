# Stream Deck for Home Assistant, on an ESP32-S3

Plug an Elgato Stream Deck into an ESP32-S3 board and it becomes a wireless control panel for Home Assistant.
There is no computer in between: the board is the USB host, joins your Wi-Fi and talks to Home Assistant directly.

## New: Home Assistant finds the deck by itself

Once the board is on your Wi-Fi, Home Assistant lists it as a discovered ESPHome device, and you can add it with two clicks. There's no add-on, no HACS
and no YAML. You can also put the deck's key editor in Home Assistant's own menu. See [The deck in Home Assistant](#the-deck-in-home-assistant).

## More Stream Decks, and testers wanted

The firmware now has support for the **MK.2, V2, XL, Neo, Mini and the first Stream Deck**, not only the Stream Deck +.
It should work, but so far it has **hardly run on real ones**, mostly in a simulator, because I only have a Stream Deck +.

**Do you have one of them? Please try it and [tell me how it went](https://github.com/CoryC3K/esp32-stream-deck-plus/issues/new?title=Tested%20on%3A%20&body=%2A%2AWhich%20Stream%20Deck%3F%2A%2A%20%28model%2C%20and%20the%20USB%20ID%20from%20the%20log%20if%20you%20have%20it%29%0A%0A%2A%2AWhat%20works%3F%2A%2A%20%28pictures%2C%20right%20way%20up%2C%20every%20key%20does%20its%20own%20thing%2C%20brightness%2C%20unplugging%20and%20plugging%20back%20in%29%0A%0A%2A%2AWhat%20doesn%27t%3F%2A%2A%0A%0A%2A%2ALines%20from%20Settings%2C%20Log%20that%20start%20with%20%60deck%60%3A%2A%2A%20%28remove%20your%20network%20name%20and%20addresses%20first%29%0A)**, whether it works or not.
See [which decks work](#which-decks-work) and [how a deck without dials is used](#decks-with-keys-only).

Also new: keys that turn something up or down, the version number on the start-up screen, and a deck that loses its USB connection
should now come back by itself.

![The deck with a demo home](docs/images/deck-home.png)

- **Keys** switch lights, plugs, fans, scenes, locks, covers and more, and show their state live.
- **Dials** dim lights and set volume, fan speed, covers or a thermostat, with the value on the touch strip.
- **Hold a light's dial** to switch what it turns: brightness, warm to cool white, or the whole rainbow.
- **Hold a light's key** for colors, whites and brightness, with red, green and blue on the dials.
- **Home Assistant discovers it** and can switch its screen off, change its page and set its brightness, also in automations.
- **Change the layout in your browser** at `http://deck.local`. No YAML and no reflashing. OTA updates.

<img src="docs/images/demo.webp" width="600" alt="A Stream Deck + running from a battery pack: a hand turns the red, green and blue dials, then presses the red, green, blue and warm keys">

![One dial, three modes: brightness, color temperature and color](docs/images/dial-modes.png)

![The layout editor](docs/images/editor.png)

**[Install it from your browser](https://CoryC3K.github.io/esp32-stream-deck-plus/)**

This is a hobby project. It is not made or endorsed by Elgato, Corsair, Espressif or Home Assistant.

## Which decks work

| Deck | Status |
|---|---|
| Stream Deck + | Works, tested on a real one |
| MK.2 (also with scissor keys), V2, 15-key module | **Not tried on a real one yet** |
| XL, XL V2, 32-key module | **Not tried on a real one yet** |
| Neo | **Not tried on a real one yet** |
| Mini (all versions), 6-key module | **Not tried on a real one yet.** Pictures take about a third of a second per key. |
| The first Stream Deck (USB ID 0fd9:0060) | Needs 1.12.2 or later. One person got a real one going with the fix this is based on, **this version itself is not tried yet**. |
| Stream Deck + XL, Studio, Pedal | Not supported. The firmware refuses them. |

The untested ones were only checked in a simulator, against two open source Stream Deck libraries. If you have one, please
[report how it went](https://github.com/CoryC3K/esp32-stream-deck-plus/issues/new?title=Tested%20on%3A%20&body=%2A%2AWhich%20Stream%20Deck%3F%2A%2A%20%28model%2C%20and%20the%20USB%20ID%20from%20the%20log%20if%20you%20have%20it%29%0A%0A%2A%2AWhat%20works%3F%2A%2A%20%28pictures%2C%20right%20way%20up%2C%20every%20key%20does%20its%20own%20thing%2C%20brightness%2C%20unplugging%20and%20plugging%20back%20in%29%0A%0A%2A%2AWhat%20doesn%27t%3F%2A%2A%0A%0A%2A%2ALines%20from%20Settings%2C%20Log%20that%20start%20with%20%60deck%60%3A%2A%2A%20%28remove%20your%20network%20name%20and%20addresses%20first%29%0A). Include the lines that start with `deck` from **Settings**, **Log**, without your network name and addresses.

## What it has been tested with

| Part | Tested | Not tested |
|---|---|---|
| Board | Two ESP32-S3-DevKitC-1-N16R8 style boards with USB-OTG pads | Everything else |
| Deck | One Stream Deck + (USB ID 0fd9:0084) | [Every other model](#which-decks-work) |
| Home Assistant | 2026.12.3 | Older versions |
| Browser installer | One full install on a real board, following this guide | Other browsers and computers |

## What you need

- A **Stream Deck**, see [which decks work](#which-decks-work).
- An **ESP32-S3 board with 16 MB of flash and 8 MB of octal PSRAM**, usually sold as **N16R8**, with two USB-C ports
  labeled **COM** (or UART) and **USB**, and a pair of solder pads on the back labeled **USB-OTG**.
  Look at the photos before you buy: boards sold under the same name differ, and Espressif's own DevKitC-1 can't power a deck
  from its USB port.

  ![Front of the board: USB port on top, COM port below it, module marked N16R8](docs/images/board-front.jpg)

- A soldering iron, and a multimeter to check the result.
- A USB cable that carries data, from the board's USB port to the deck.
- A 5 V, 2 A USB power supply and a cable for the COM port.
- A 2.4 GHz Wi-Fi network. The ESP32-S3 doesn't do 5 GHz.

## Before you solder: read this

The USB port on these boards normally only takes power in. The deck needs power **out**, and bridging the USB-OTG pads does that
by joining the 5 V lines of the two USB-C ports.

> **Warning: once the pads are bridged, never plug the port labeled USB into a computer, charger or power bank.**
> Two power sources would feed each other, which can damage the board, the computer or the charger, or cause overheating.
> From then on, the USB port is only for the deck, and the COM port is for power and flashing. Put a label on it.

![Back of the board, with the USB-OTG pads bridged](docs/images/board-back.jpg)

- Solder with everything unplugged, the deck included.
- Bridge **only** the two pads marked USB-OTG, on the back: heat both and let one blob of solder join them, as in the photo.
  Leave IN-OUT and any other pads alone.
- Before powering it, set a multimeter to continuity. Between the solder blob and a pin marked GND it must **not** beep steadily.
  If it does, there is a short: don't plug it in until you've found it.
- If your board has no such pads, stop there. A USB-C OTG adapter with its own power input might work, but nobody has tried it.

You do this at your own risk.

## Setting it up

A first install took about 15 minutes. Do the software first. It works without the pads, so you know the board is good before you solder.
Leave the deck unplugged until step 6.

**Already have one of these decks on your network?** Unplug it until the new one is set up. See [Two decks](#two-decks).

1. **Install.** Plug the **COM** port into your computer and open the
   [installer page](https://CoryC3K.github.io/esp32-stream-deck-plus/) in Chrome, Edge or Firefox. Press **Install** and pick the board's port. On a new board, tick **Erase device** when it asks.
   - Not sure which port it is? Unplug the board and see which one disappears from the list.
   - No port at all? Try another cable, since some only carry power. Your computer may also need the driver for the board's USB chip.
   - Can't connect? Hold **BOOT**, tap **RST** (RESET on some boards), let go of BOOT and try again.
2. **Wi-Fi.** On your phone, join the network `StreamDeck-Setup` with the password `streamdeck`. Open `http://192.168.4.1` if it doesn't
   open by itself, and enter your Wi-Fi details. The hotspot turns off once the board has joined. If the hotspot never shows up, tap **RST** once.
3. **Home Assistant.** Back on your normal network, open `http://deck.local`
   (or [the board's IP address](#finding-the-ip-address)). The page looks for Home Assistant on your network and fills in its address.
   If it finds nothing, enter Home Assistant's **IP address** (not 'homeassistant.local').
   - `deck.local` doesn't open? Let Home Assistant take you there: [add the deck](#the-deck-in-home-assistant), then press **Visit** on its device page.
4. **Access token.** This is how the deck gets into your Home Assistant securely. The same page has a button that opens the right place:
   - Press **Open Home Assistant's Security page**. By hand: your name at the bottom of Home Assistant's left menu, then **Security**.
   - At the very bottom, under **Long-lived access tokens**, press **Create token** and name it after this deck.
   - Copy the token, which is shown only once. Paste it into the deck's page and press **Connect**.

   Use an administrator account, or the editor can't list your devices.
5. **Solder** the USB-OTG pads, with everything unplugged, and check them with the multimeter. See [above](#before-you-solder-read-this).
6. **Connect.** Plug the deck into the USB port, then power the COM port. The keys light up within a few seconds.

The deck then puts up to six of your lights on its first page, so there is something to press right away. Lights you've used
lately in Home Assistant's own app or web page come first, then one from each room, with light groups before single lamps. On a deck with dials, the
first three that can be dimmed are also on dials 1 to 3. Only lights are picked, never switches, locks or covers. To choose everything yourself, press
**Start with empty keys** in the editor and save. Once you have saved a layout, the deck never changes it by itself.

"Used lately" needs Home Assistant 2025.10 or later and counts what the owner of the token did, at around the same time of day.

**All lights off** turns off every light in Home Assistant, so it only works when you hold it.
Dial 4 sets the deck's own brightness.

**A deck without dials** also has a **More** key, with the deck's brightness behind it. Connect the deck before you edit the layout, because
the editor shows the keys of the deck that was connected last.

### Finding the IP address

- **On the deck:** hold the **top left and top right keys** together for two seconds. The deck shows its address, Wi-Fi, connection to
  Home Assistant and firmware version. Any key closes it. This works without Wi-Fi or Home Assistant too.
- Or, with the board on your computer's COM port, open the installer page, press **Install**, pick the port and choose **Logs & Console**.
  Tap **RST** and look for the line `online at`, followed by the address.
- Or look for the board in your router's list of devices.

### Two decks

Every deck asks for the name `deck.local`. With two on the network, that name can open either one, or the newer one may end up as
`deck-2.local`. This can change after a restart. So you don't change the wrong deck:

1. Unplug the first deck while you set up the second.
2. Note each deck's IP address, and reserve it in your router so that it stays the same.
3. From then on, open each deck by its IP address, for example `http://192.168.1.50`.

Each deck keeps its own layout, Wi-Fi details and token.

## Using it

- **Top left and top right keys together, for two seconds:** the deck's address and status. Any key closes it.
- **Key:** on or off. Hold the key of a dimmable light for its color page.
- **Dial:** turn to change, push for on or off. Turning a light down stops at 1%, and only a push switches it off.
- **Hold a light's dial** for about a second to go to its next mode. The strip shows the mode's name for a moment, and the light stays as it is.
  - **Brightness.**
  - **Color temperature:** left is warmer, right is cooler.
  - **Color:** around the rainbow and back to red.

  Modes the light doesn't have are skipped, and each dial has its own. Turning in the two color modes also switches the light on.
  After a restart, or when you save a layout, a dial goes back to the mode chosen for it in the editor under **Turning changes**.
- **Touch strip:** tap above a dial to turn its light off, hold for 100%. Swipe to change pages.
- **Thermostat on a dial:** turn to set the temperature. It is sent when you stop turning. Pushing does nothing, so a bump can't
  switch the heat off.
- **Color page:** dial 1 is brightness. Dials 2 to 4 mix red, green and blue.
- **Plus and minus keys:** in the editor, choose **Turn something up or down** to put brightness, volume, fan speed, a cover or a thermostat on keys.
  Hold the key to keep going.
- **Start-up:** the upper keys show four steps: deck, Wi-Fi, Home Assistant and lights. The first one also shows the firmware version. If one turns red, the strip says why.

### Decks with keys only

![Pages of a 15-key deck and a Mini, drawn by the simulator](docs/images/deck-buttons.png)

- **Hold a light's key** for its own page: dimmer, brighter, colors and whites. On decks with 6 or 8 keys, press **Color** or **White** again for the next one.
- **Thermostat:** its key shows the temperature. Press it for a page with cooler and warmer. A press never switches the heat off.
- **Media players, fans and covers** that can be set to a level get such a page too. Hold their key. Keys set to **Only works when held** don't have one.
- **Pages:** use keys that open a page. The Neo's two touch keys also go to the previous and next page, and its small screen shows the page's name.
- **Messages** appear on the keys. If Home Assistant can't be reached, they cover the whole deck until it is back.

### Changing the layout

Open `http://deck.local`, click a key or dial, pick a device, and press **Save to deck**. Drag a key onto another to swap them.
If a device is renamed or removed in Home Assistant, its key shows a red question mark and the page lists it.
A layout made for a larger deck keeps the keys that don't fit, but doesn't show them.
Under **Settings** you can download the layout as a file and load it again. [examples/demo-layout.json](examples/demo-layout.json) is
the one in the pictures. It uses the devices of Home Assistant's `demo` integration.

### The deck in Home Assistant

This part is optional. It adds the deck to Home Assistant's devices, with nothing to install.

1. In Home Assistant, open **Settings**, **Devices & services**.
2. Under **Discovered**, find **Stream Deck** and press **Add**, then **Submit**.

<img src="docs/images/home-assistant-discovered.png" width="345" alt="Home Assistant's Discovered list with a card named Stream Deck, ESPHome, and the buttons Ignore and Add">

Its device page then has:

- **Visit:** opens the deck's own page, where you choose what the keys do.
- **Screen:** turns the deck dark. Touching the deck lights it again, and that first touch does nothing else.
- **Page:** shows another page of the deck.
- **Brightness:** the deck's own brightness. It goes back to the one in the layout when the deck restarts or you save a layout.
- **Restart:** restarts the board.
- **Deck, Wi-Fi signal, Last restart and USB errors:** for finding out what's wrong when something is. **Deck** is whether the Stream Deck is plugged into the board.
  The signal and the errors are updated once a minute at most.

You can use all of these in automations, for example to switch the screen off at bedtime, or to open the page with your media controls when the TV turns on.

**You still need the access token** from [the setup](#setting-it-up). The keys and dials use it to control your home, and this doesn't replace it.

The deck is listed under ESPHome because it speaks the same language, but its firmware isn't made with ESPHome. You can't edit or update it from the ESPHome dashboard.
Use [Updating](#updating) instead.

**Not found?** Press **Add integration**, choose **ESPHome**, and enter [the board's IP address](#finding-the-ip-address). Discovery doesn't
reach across separate networks, such as a guest network or a VLAN.

**Who can use it:** like the deck's own page, this connection has no password. Anyone on your network can use it.

#### The key editor in Home Assistant's menu

![The deck's key editor inside Home Assistant, opened from the left menu](docs/images/home-assistant-editor.png)

1. Open **Settings**, **Dashboards**, press **Add dashboard** and choose **Webpage**.
2. Enter `http://` followed by [the board's IP address](#finding-the-ip-address), for example `http://192.168.1.50`. Reserve that address in your router, so that it stays the same.
3. Give it a name, such as Stream Deck.

This only works while you open Home Assistant itself with an `http://` address at home. Browsers don't show an `http://` page inside an `https://` one,
so it stays empty through Nabu Casa or another `https://` address.

### Hidden light shows

> **Photosensitivity warning:** both shows change lights suddenly, and the storm includes flashes. They can affect people with
> photosensitive epilepsy, so ask everyone in the room first.

They are off until you set them up. Download your layout file, replace `"shows": null` with something like this, and load it again:

```json
"shows": {
  "hold": 8,
  "colors": 5,
  "storm": 6,
  "lights": ["light.living_room", "light.desk"],
  "groups": ["light.all_lamps"]
}
```

`hold`, `colors` and `storm` are key numbers on the first page, counted from 1 at the top left. Hold the first and press one of the others for random colors
(20 seconds) or a haunted house storm (about 50 seconds). `lights` are the color lamps that take part, and `groups` stand for their members.
Any key or dial stops the show, and the lamps go back to how they were.

## Updating

The installer page always has the newest version. To update over Wi-Fi instead, download `streamdeck-update.bin` from the releases, then open `http://deck.local`, **Settings**, **Firmware**. Your Wi-Fi, token and layout stay.
On the installer page, leave **Erase device** unticked to keep your settings.

## If something is wrong

- **`deck.local` doesn't open, or opens another deck:** hold the top left and top right keys for two seconds, then open the address
  that the deck shows.
- **Start over with Wi-Fi:** hold the board's **BOOT** button for 5 seconds.
- **The deck stays dark:** check the bridge and the cable, then look at **Settings**, **Log**.
- **The board restarts after you unplug the deck:** that's intended. When a deck has been gone for about a minute, the board restarts up to
  three times to get it back. You can plug the deck in again at any time.
- **The deck froze or restarted:** read **Settings**, **Log** before you unplug the board. The log survives a restart, but not a power cut.
- **Reporting a problem:** include the log, but remove your network name and addresses first.

## Privacy and security

- Everything stays on your network. The firmware contacts only your Home Assistant.
- Anyone on your network can open the deck's page and change the layout. It has no password. The connection that Home Assistant discovers has none either:
  it can switch the screen off, change the page, set the brightness and restart the board.
- The Home Assistant token is stored unencrypted on the board and gives broad access. The page never shows it, but delete it in Home Assistant
  before you sell or give the board away.
- With a plain `http` address, the token crosses your network unencrypted. Use an `https://` address if that matters to you.

## Building it yourself

Install [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) **5.5.7** or a later 5.5, run its export script,
then `bash firmware/build.sh`. It also fills `docs/`, which is the installer page. `bash firmware/tests/run.sh` tests the deck logic on a PC.

| Folder | Contents |
|---|---|
| `firmware/core` | Deck logic and drawing. Knows nothing about the ESP32. |
| `firmware/main` | USB, Wi-Fi, Home Assistant connection and web server |
| `firmware/web` | The layout editor |
| `firmware/default_layout.json` | What a new deck starts with |
| `firmware/tests` | Tests that run on a PC |
| `docs` | The installer page and the firmware it installs |

## Credits and license

The firmware was written with Claude, Anthropic's AI, and tried out on real hardware.

The way it handles the deck's oversized USB endpoints follows Joe Angell's DeckKit (MIT).
Retsamel found what the first Stream Deck needs, with the start sequence from dochevviktor's esp-deck. Icons are Material Design Icons by Pictogrammers and
the text is Roboto. The installer is [ESP Web Tools](https://esphome.github.io/esp-web-tools/) by the Open Home Foundation.
The full list is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The project's own code is under the [MIT license](LICENSE).
