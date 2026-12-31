# Supported decks

[Back to the main page](../README.md)

## Which decks work

| Deck | Status |
|---|---|
| Stream Deck + | Works, tested on a real one |
| MK.2 (also with scissor keys), V2, 15-key module | **Not tried on a real one yet** |
| XL, XL V2, 32-key module | **Not tried on a real one yet** |
| Neo | **Not tried on a real one yet** |
| Mini (all versions), 6-key module | **Not tried on a real one yet.** Pictures take about a third of a second per key. |
| The first Stream Deck (USB ID 0fd9:0060) | **Reported working** on a real one by [Retsamel](https://github.com/CoryC3K/esp32-stream-deck-plus/issues/4), who found the fix and ran it in their own build. The adjusted fix in 1.12.2 and later has **not been confirmed on a real one yet**. |
| Stream Deck + XL, Studio, Pedal | Not supported. The firmware refuses them. |

Thank you, Retsamel, for finding out what the first Stream Deck needs!

The ones not tried yet were only checked in a simulator, against two open source Stream Deck libraries. If you have one, please
[report how it went](https://github.com/CoryC3K/esp32-stream-deck-plus/issues/new?title=Tested%20on%3A%20&body=%2A%2AWhich%20Stream%20Deck%3F%2A%2A%20%28model%2C%20and%20the%20USB%20ID%20from%20the%20log%20if%20you%20have%20it%29%0A%0A%2A%2AWhat%20works%3F%2A%2A%20%28pictures%2C%20right%20way%20up%2C%20every%20key%20does%20its%20own%20thing%2C%20brightness%2C%20unplugging%20and%20plugging%20back%20in%29%0A%0A%2A%2AWhat%20doesn%27t%3F%2A%2A%0A%0A%2A%2ALines%20from%20Settings%2C%20Log%20that%20start%20with%20%60deck%60%3A%2A%2A%20%28remove%20your%20network%20name%20and%20addresses%20first%29%0A). Include the lines that start with `deck` from **Settings**, **Log**, without your network name and addresses.

## What it has been tested with

| Part | Tested | Not tested |
|---|---|---|
| Board | Two ESP32-S3-DevKitC-1-N16R8 style boards with USB-OTG pads | Everything else |
| Deck | One Stream Deck + (USB ID 0fd9:0084). One first Stream Deck, by Retsamel with their own build | [Every other model](#which-decks-work) |
| Home Assistant | 2026.12.3 | Older versions |
| Browser installer | One full install on a real board, following this guide | Other browsers and computers |
