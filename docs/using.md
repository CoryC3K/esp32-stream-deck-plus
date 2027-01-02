# Using the deck

[Back to the main page](../README.md)

## Keys, dials and the touch strip

- **Top left and top right keys together, for two seconds:** the deck's address and status. Any key closes it.
- **Key:** on or off. Hold the key of a dimmable light for its color page.
- **Dial:** turn to change, push for on or off, or to play or pause a media player. A push can also [control another device](editing.md#set-up-a-dial). Turning a light down stops at 1%, and only a push switches it off.
- **Hold a light's dial** for about a second to go to its next mode. The strip shows the mode's name for a moment, and the light stays as it is.
  - **Brightness.**
  - **Color temperature:** left is warmer, right is cooler.
  - **Color:** around the rainbow and back to red.

  ![One dial, three modes: brightness, color temperature and color](images/dial-modes.png)

  Modes the light doesn't have are skipped, and each dial has its own. Turning in the two color modes also switches the light on.
  After a restart, or when you save a layout, a dial goes back to the mode chosen for it in the editor under **Turning changes**.
- **Touch strip:** tap above a dial to turn its light off, hold for 100%. Swipe to change pages.
- **Thermostat on a dial:** turn to set the temperature. It is sent when you stop turning. Pushing does nothing, so a bump can't
  switch the heat off.
- **Color page:** dial 1 is color temperature. Dials 2 to 4 mix red, green and blue. For brightness, use the 10% and 100% keys,
  or go back and turn the light's own dial. If a light has no color temperature, dial 1 is brightness.

  <img src="images/demo.webp" width="600" alt="A Stream Deck + running from a battery pack: a hand turns the red, green and blue dials, then presses the red, green, blue and warm keys">

- **Plus and minus keys:** in the editor, choose **Turn something up or down** to put brightness, volume, fan speed, a cover or a thermostat on keys.
  Hold the key to keep going.
- **Start-up:** the upper keys show four steps: deck, Wi-Fi, Home Assistant and lights. The first one also shows the firmware version. If one turns red, the strip says why.

## Decks with keys only

![Pages of a 15-key deck and a Mini, drawn by the simulator](images/deck-buttons.png)

- **Hold a light's key** for its own page: dimmer, brighter, colors and whites. On decks with 6 or 8 keys, press **Color** or **White** again for the next one.
- **Thermostat:** its key shows the temperature. Press it for a page with cooler and warmer. A press never switches the heat off.
- **Media players, fans and covers** that can be set to a level get such a page too. Hold their key. Keys set to **Only works when held** don't have one.
- **Pages:** use keys that open a page. The Neo's two touch keys also go to the previous and next page, and its small screen shows the page's name.
- **Messages** appear on the keys. If Home Assistant can't be reached, they cover the whole deck until it is back.

## Changing the layout

You choose what the keys and dials do in your browser. [Programming the keys and dials](editing.md) shows how, step by step.

## Hidden light shows

> **Photosensitivity warning:** both shows change lights suddenly, and the storm includes flashes. They can affect people with
> photosensitive epilepsy, so ask everyone in the room first.

They are off until you set them up. [Download your layout file](editing.md#keep-a-copy), replace `"shows": null` with something like this, and load it again:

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

## Holiday themes

<img src="images/easter.webp" width="600" alt="The demo home in the Easter theme">

In the editor, open **Settings** and choose a **Holiday theme**. Easter is the first one. It changes the whole deck:

- **Pastel keys.** Yellow with daisies and a glowing icon is on, pale green with a faded icon is off, purple opens a page, and red text still means a device is missing.
- **Its own icons**, such as flower lamps, a sofa with bunny ears and carrot arrows. Icons without an Easter version sit on a cream egg. Your layout isn't
  changed, so the normal icons are back when the theme ends. The editor keeps showing the normal ones.
- **Visitors.** Now and then a bunny skips across the touch strip, or painted eggs fall over the keys.

The color presets on a light's own page keep their real colors.

- **Holidays, when they are near** follows the date in Home Assistant. Easter runs from two weeks before until Easter Monday.
- **Easter, all the time** starts right away. After you save, the colors change at once, the bunny comes within seconds and the eggs follow. Later they come every 6 to 18 minutes.
- **They stay out of the way.** The first touch clears them and does what it always does. They don't come while the screen is off or a message is showing.
- Decks without a touch strip get the colors, icons and eggs. The Mini and the first Stream Deck get no eggs either, as their pictures take too long to send.

### Secret egg hunt

Eggs look out of the grass on the keys, one at a time. Press them before they hide. There are twelve, and they get quicker. A dial, or the touch strip, ends the game.

- **Tap the bunny** while it crosses the strip, or
- pick two keys for it under **Holiday theme**. On the first page, hold one and press the other. This works all year, on every deck.

If you set up [hidden light shows](#hidden-light-shows), their lamps then fade softly through Easter colors for 20 seconds and go back to how they were.
In the layout file the second key is `"eggs"` in `"shows"`, next to `"colors"` and `"storm"`.
