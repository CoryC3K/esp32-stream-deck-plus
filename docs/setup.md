# Setup

[Back to the main page](../README.md)

The software first, then the soldering. A first install took about 15 minutes.

## What you need

- A **Stream Deck**, see [which decks work](supported-decks.md#which-decks-work).
- An **ESP32-S3 board with 16 MB of flash and 8 MB of octal PSRAM**, usually sold as **N16R8**, with two USB-C ports
  labeled **COM** (or UART) and **USB**, and a pair of solder pads on the back labeled **USB-OTG**.
  Look at the photos before you buy: boards sold under the same name differ, and Espressif's own DevKitC-1 can't power a deck
  from its USB port.

  ![Front of the board: USB port on top, COM port below it, module marked N16R8](images/board-front.jpg)

- A soldering iron, and a multimeter to check the result.
- A USB cable that carries data, from the board's USB port to the deck.
- A USB-C phone charger or another USB supply that gives 5 V and at least 2 A, and a cable. It goes into the **COM** port, never into the one labeled USB.
- A 2.4 GHz Wi-Fi network. The ESP32-S3 doesn't do 5 GHz.

## Before you solder: read this

The USB port on these boards normally only takes power in. The deck needs power **out**, and bridging the USB-OTG pads does that
by joining the 5 V lines of the two USB-C ports.

> **Warning: once the pads are bridged, never plug the port labeled USB into a computer, charger or power bank.**
> Two power sources would feed each other, which can damage the board, the computer or the charger, or cause overheating.
> From then on, the USB port is only for the deck, and the COM port is for power and flashing. Put a label on it.

![Back of the board, with the USB-OTG pads bridged](images/board-back.jpg)

- Solder with everything unplugged, the deck included.
- Bridge **only** the two pads marked USB-OTG, on the back: heat both and let one blob of solder join them, as in the photo.
  Leave IN-OUT and any other pads alone.
- Before powering it, set a multimeter to continuity. Between the solder blob and a pin marked GND it must **not** beep steadily.
  If it does, there is a short: don't plug it in until you've found it.
- If your board has no such pads, stop there. A USB-C OTG adapter with its own power input might work, but nobody has tried it.

You do this at your own risk.

## Setting it up

Do the software first. It works without the pads, so you know the board is good before you solder.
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
   - `deck.local` doesn't open? Let Home Assistant take you there: [add the deck](home-assistant.md#add-the-deck-to-home-assistant), then press **Visit** on its device page.
4. **Access token.** This is how the deck gets into your Home Assistant securely. The same page has a button that opens the right place:
   - Press **Open Home Assistant's Security page**. By hand: your name at the bottom of Home Assistant's left menu, then **Security**.
   - At the very bottom, under **Long-lived access tokens**, press **Create token** and name it after this deck.
   - Copy the token, which is shown only once. Paste it into the deck's page and press **Connect**.

   Use an administrator account, or the editor can't list your devices.
5. **Solder** the USB-OTG pads, with everything unplugged, and check them with the multimeter. See [above](#before-you-solder-read-this).
6. **Connect.** Plug the deck into the USB port, then power the COM port. The keys light up within a few seconds.

## What a new deck shows

A new deck puts up to six of your lights on its first page, so there is something to press right away. Lights you've used
lately in Home Assistant's own app or web page come first, then one from each room, with light groups before single lamps. On a deck with dials, the
first three that can be dimmed are also on dials 1 to 3. Only lights are picked, never switches, locks or covers. To choose everything yourself, press
**Start with empty keys** in the editor and save. Once you have saved a layout, the deck never changes it by itself.

"Used lately" needs Home Assistant 2025.10 or later and counts what the owner of the token did, at around the same time of day.

**All lights off** turns off every light in Home Assistant, so it only works when you hold it.
Dial 4 sets the deck's own brightness.

**A deck without dials** also has a **More** key, with the deck's brightness behind it. Connect the deck before you edit the layout, because
the editor shows the keys of the deck that was connected last.

## Finding the IP address

- **On the deck**, once it's plugged into the board: hold the **top left and top right keys** together for two seconds. The deck shows its address, Wi-Fi, connection to
  Home Assistant and firmware version. Any key closes it. This works without Wi-Fi or Home Assistant too.
- Or, with the board on your computer's COM port, open the installer page, press **Install**, pick the port and choose **Logs & Console**.
  Tap **RST** and look for the line `online at`, followed by the address.
- Or look for the board in your router's list of devices.

## Two decks

Every deck asks for the name `deck.local`. With two on the network, that name can open either one, or the newer one may end up as
`deck-2.local`. This can change after a restart. So you don't change the wrong deck:

1. Unplug the first deck while you set up the second.
2. Note each deck's IP address, and reserve it in your router so that it stays the same.
3. From then on, open each deck by its IP address, for example `http://192.168.1.50`.

Each deck keeps its own layout, Wi-Fi details and token.
