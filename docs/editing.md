# Programming the keys and dials

[Back to the main page](../README.md)

You choose what every key and dial does on the deck's own page, in the browser of any computer or phone on your network.
Nothing changes on the deck until you press **Save to deck**, so you can try things freely.

## Open the editor

Once the deck is running, there are three ways in. They all open the same page:

- **In your browser:** open `http://deck.local`, or [the deck's IP address](setup.md#finding-the-ip-address) if that doesn't open.
  To see the address, hold the deck's top left and top right keys for two seconds.
- **From Home Assistant:** [add the deck](home-assistant.md#add-the-deck-to-home-assistant), then press **Visit** on its device page.
- **Inside Home Assistant:** [put the editor in the left menu](home-assistant.md#the-key-editor-in-home-assistants-menu). This works only while you open Home
  Assistant itself with an `http://` address at home.

The keys on the page are the keys on your deck, and the tabs above them are its pages.

## Set up a key

As an example, this puts a desk lamp on an empty key.

![The editor with an empty key selected, and the search showing two desk devices](images/edit-pick-device.png)

1. **Click a key.** Its settings open next to the deck, or below it on a phone.
2. Under **What it does**, choose **Control or show a device**.
3. **Search for the device** by its name or room, and click it in the list.

![The same key, now with a lamp icon and the label Desk lamp](images/edit-key-done.png)

4. **Change the label and icon** if you like. The label is filled in for you. For the icon, search for a word such as `lamp`.
5. Press **Save to deck**. The deck shows the new key right away.

## What a key can do

| Choose | What it does |
|---|---|
| **Control or show a device** | Switches a light, plug or fan, opens a cover, runs a scene or script, plays or pauses music, or shows a sensor's value. |
| **Open a page** | Goes to another page of keys. |
| **Turn something up or down** | Changes brightness, volume, fan speed, a cover or a thermostat, one step per press. Hold the key to keep going. |
| **Run an action on several devices** | Does one thing to everything you pick, such as switching off five lamps. See [the example](#one-key-for-several-devices). |
| **Nothing** | Empties the key. |

Tick **Only works when held, to prevent accidents** for anything you don't want to bump, such as a garage door. The key then has to be held for
about a second. It's ticked for you when you pick a cover or a lock.

## Set up a dial

Click one of the four fields below the keys, then pick a light, media player, fan, cover or thermostat. **Deck brightness** is in the list too.

<img src="images/edit-dial.png" width="420" alt="The settings of a dial: the device list, what turning changes, the label, the speed and what pushing controls">

- **Turning changes** is what the dial does after the deck starts: brightness, color or color temperature. You can also
  [switch between them on the deck](using.md#keys-dials-and-the-touch-strip) by holding the dial.
- **Speed** is how much changes per click of the dial.
- **Pushing controls** is normally the same device. Pick **Another device** to let a push do something else than turning does,
  for example to switch on a fan with the dial that dims a light.
- **Clear this dial** empties it.

**The volume of a PC, with play and pause.** Home Assistant's System Bridge integration splits a PC into two media players. Pick the one whose name ends in
*Audio* for the dial, because it sets the PC's own volume. Then set **Pushing controls** to **Another device** and pick the PC's other media player,
the one that can play and pause.

Decks without dials don't show this part.

## Add a page

1. Press **+** next to the page tabs. The new page has a **Back** key.
2. Give it a **Name**, and fill its keys.
3. Go back to your first page, click a free key, choose **Open a page** and pick the new page.

On a Stream Deck +, swiping the touch strip changes pages too. To rename, move or delete a page, click its tab. The first page is the one shown when the deck starts.

## Move, undo and clear

- **Move a key:** drag it onto another one, and they swap places.
- **Undo:** **Discard changes** goes back to what was last saved.
- **Clear a key:** choose **Nothing** under **What it does**.

## One key for several devices

<img src="images/edit-action.png" width="420" alt="The settings of a key that sets two lights to 30 percent">

This key sets two lights to 30%:

1. Under **What it does**, choose **Run an action on several devices**.
2. **Action** is what should happen. It has the same name as in Home Assistant, such as `homeassistant.turn_off`, `homeassistant.toggle` or `light.turn_on`.
3. Click each device in the list. Click it again above the list to remove it.
4. **Extra data** is optional. For `light.turn_on`, `{"brightness_pct": 30}` sets the brightness.
5. Pick a color, a label and an icon, and save.

For anything more complicated, make a scene or script in Home Assistant and put that on a key.

## If something doesn't look right

- **A red question mark on a key:** its device was renamed or removed in Home Assistant, or you haven't picked one yet. The page lists the missing ones. Click one to choose its replacement.
- **The list of devices stays empty:** the access token has to come from an [administrator account](setup.md#setting-it-up).
- **Some keys are missing:** a layout made for a larger deck keeps the keys that don't fit, but doesn't show them.

## Keep a copy

Under **Settings**, **Layout file**, press **Download** to save your whole layout as a file, and **Load a file** to put it back. Do that before big changes.
[examples/demo-layout.json](../examples/demo-layout.json) is a layout to start from. It uses the devices of Home Assistant's `demo` integration.

**Settings** also has the deck's brightness, and can dim the deck when nobody has used it for a while.
