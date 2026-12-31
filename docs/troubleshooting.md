# Updating and troubleshooting

[Back to the main page](../README.md)

## Updating

The [installer page](https://CoryC3K.github.io/esp32-stream-deck-plus/) always has the newest version. To update over Wi-Fi instead, download `streamdeck-update.bin` from the releases, then open `http://deck.local` or [the deck's IP address](setup.md#finding-the-ip-address), and go to **Settings**, **Firmware**. Your Wi-Fi, token and layout stay.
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
