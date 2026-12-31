# The deck in Home Assistant

[Back to the main page](../README.md)

This part is optional. It adds the deck to Home Assistant's devices, with nothing to install.

## Add the deck to Home Assistant

1. In Home Assistant, open **Settings**, **Devices & services**.
2. Under **Discovered**, find **Stream Deck** and press **Add**, then **Submit**.

<img src="images/home-assistant-discovered.png" width="345" alt="Home Assistant's Discovered list with a card named Stream Deck, ESPHome, and the buttons Ignore and Add">

## What you can do with it

Its device page then has:

- **Visit:** opens the deck's own page, where you choose what the keys do.
- **Screen:** turns the deck dark. Touching the deck lights it again, and that first touch does nothing else.
- **Page:** shows another page of the deck.
- **Brightness:** the deck's own brightness. It goes back to the one in the layout when the deck restarts or you save a layout.
- **Restart:** restarts the board.
- **Deck, Wi-Fi signal, Last restart and USB errors:** for finding out what's wrong when something is. **Deck** is whether the Stream Deck is plugged into the board.
  The signal and the errors are updated once a minute at most.

You can use all of these in automations, for example to switch the screen off at bedtime, or to open the page with your media controls when the TV turns on.

**You still need the access token** from [the setup](setup.md#setting-it-up). The keys and dials use it to control your home, and this doesn't replace it.

The deck is listed under ESPHome because it speaks the same language, but its firmware isn't made with ESPHome. You can't edit or update it from the ESPHome dashboard.
Use [Updating](troubleshooting.md#updating) instead.

## If it isn't found

Press **Add integration**, choose **ESPHome**, and enter [the board's IP address](setup.md#finding-the-ip-address). Discovery doesn't
reach across separate networks, such as a guest network or a VLAN.

## The key editor in Home Assistant's menu

![The deck's key editor inside Home Assistant, opened from the left menu](images/home-assistant-editor.png)

1. Open **Settings**, **Dashboards**, press **Add dashboard** and choose **Webpage**.
2. Enter `http://` followed by [the board's IP address](setup.md#finding-the-ip-address), for example `http://192.168.1.50`. Reserve that address in your router, so that it stays the same.
3. Give it a name, such as Stream Deck.

This only works while you open Home Assistant itself with an `http://` address at home. Browsers don't show an `http://` page inside an `https://` one,
so it stays empty through Nabu Casa or another `https://` address.

## Privacy and security

- Everything stays on your network. The firmware contacts only your Home Assistant.
- Anyone on your network can open the deck's page and change the layout. It has no password. The connection that Home Assistant discovers has none either:
  it can switch the screen off, change the page, set the brightness and restart the board.
- The Home Assistant token is stored unencrypted on the board and gives broad access. The page never shows it, but delete it in Home Assistant
  before you sell or give the board away.
- With a plain `http` address, the token crosses your network unencrypted. Use an `https://` address if that matters to you.
