# MeshCore Plus for the Cardputer ADV

[MeshCore](https://github.com/meshcore-dev/MeshCore) companion firmware for the **M5Stack Cardputer ADV** with the **Cap LoRa-1262** and an SD card. Chat over LoRa from the keyboard, see who your radio really hears, and open the same chats in a browser.

It is a fork of [MultiMote/meshcore-cardputer-adv](https://github.com/MultiMote/meshcore-cardputer-adv), whose work on the board, keyboard, sound and power saving it is built on. The screens, message storage and web page are new.

![Nine screens: chats, a channel, a direct message being sent, details of a sent message, stations by distance, one station, stations heard directly, live packets and the result of a ping](images/screens.png)

<sub>All names and positions in the pictures are made up.</sub>

> [!WARNING]
> **Version 1.0.0 is not released yet.** It runs on a real Cardputer ADV: radio, screens, GPS, history of the original firmware and the start of the hotspot are checked. The web page and the phone apps have only been tried on a computer so far. Until that is done there is no download, but you can build it.

## What is different from the original

| | Original | Plus |
|---|---|---|
| Sent message | "Delivered" for a moment | The state stays with the message: try 2 of 6, delivered in how many seconds, who relayed it |
| Received message | Text | Also signal, number of hops and the stations it came through |
| While sending | Keyboard blocked | Write on, up to 4 messages wait their turn |
| Late confirmation | Ignored, message sent again | Accepted |
| Who is there | Contacts and recent adverts | **Heard**: stations your radio receives directly, with signal, count and whether they hear you. **Live**: every packet as it arrives |
| Contacts | List with search | Also sorting by distance, filters, stars, routes with names, delete |
| Channels | List | Also add, join `#topics`, share by QR code, mute, remove |
| New message | Takes over the screen | A note at the top, you stay where you are |
| Phone | Bluetooth or Wi-Fi | Also its **own hotspot** and a **web page** |
| Settings | Several need the phone | All on the device: country, brightness, light colours, volume, screen time |
| No SD card or cap | Stops until you restart it | Says what to do and goes on when it is there |
| Emoji | An empty square | Small colour pictures in chats and names |
| Clock | A wrong date stays, even the phone cannot turn it back | Corrected by the stations around you: three that agree are enough. GPS, phone and web page set it too |

## Using it

`Tab` goes through the five screens: **Chats, Nodes, Heard, Live, Status**. `Enter` opens, `Esc` goes back, `Opt` opens the menu for the screen you are on.

| Key | What it does |
|---|---|
| `Opt` | Menu |
| `Fn` + arrows | Arrows. In a chat with text already typed, too |
| `↑` in a chat | Chooses a message, `Enter` shows its details, reply or send again |
| Letters in Nodes | Search |
| `Ctrl` + `T` | Stops sending |
| `Ctrl` + `↑` | Brings the last sent text back |
| `Alt` + a c e l n o s x z | ą ć ę ł ń ó ś ź ż, with `Shift` the capitals |
| `Ctrl` + `Space` | Second keyboard layout, if there is one on the card |

Marks next to a sent message: `✓` delivered, `✗` not delivered, `↑3` three stations passed it on.

The screen has the letters of Western Europe and 600 emoji in colour, with 35 flags among them. Other letters with accents are drawn without them (ż as z), other alphabets as a small box, and rare emoji are left out. Messages are sent, stored and shown on the web page as they are.

For other alphabets put a layout file on the card: ready ones are in [keyboard_layouts](keyboard_layouts), and MultiMote has a [layout editor](https://github.com/MultiMote/cardputer-adv-layout-editor).

## Web page

![The web page with a list of chats and an open channel](images/web.png)

`Opt` → **Open on phone or computer**. The Cardputer restarts with its own hotspot, or with your Wi-Fi if you have entered a network in the settings, and shows a QR code to scan. Bluetooth is off in the meantime, because the memory is only enough for one of them.

Chats, stations, signals, live packets and all settings are there. The page comes from the device itself and loads nothing from the internet.

![QR code of the hotspot, connection settings and the light colours](images/more.png)

**Who can get in**

- Nothing is reachable until you switch Wi-Fi or the hotspot on.
- The password is random and made on the first start. You see it next to the QR code and can change it in the settings. After five wrong tries that visitor has to wait half a minute.
- The page uses plain HTTP, like most devices at home. Somebody who can listen in on your Wi-Fi can read along, so use the hotspot or a network you trust, and never forward the port to the internet.
- **Apps over Wi-Fi** lets MeshCore apps connect to port 5000. They have no way to send a password, so on your Wi-Fi it is off until you switch it on. On the hotspot it is always on.
- Wi-Fi passwords, messages and your private key are on the SD card without encryption.

## Installing

You need a Cardputer ADV, the Cap LoRa-1262 **with its antenna attached** and an SD card formatted as FAT32.

1. Copy the SD card to a computer first if you have used MeshCore on this device.
2. Build and flash, see below.
3. Choose your country in **Settings → Radio**. The radio settings must match the network around you.

Coming from the original firmware: identity, contacts, channels, settings and chat history stay on the card and are used as they are. New messages go into the same files, their details in extra lines that the original ignores. So you can go back as well, but keep the copy.

One thing changes: if you use a MeshCore app over **your Wi-Fi**, switch on **Settings → Phone and web → Apps over Wi-Fi**. It is off at first, see above. Bluetooth works as before.

## Building

```bash
git clone --recurse-submodules https://github.com/p-zmud/meshcore-cardputer-adv.git
cd meshcore-cardputer-adv
pio run -e cardputer_adv_companion_radio_ble                  # build
pio run -e cardputer_adv_companion_radio_ble -t upload        # build and flash
```

The program needs 2 MB. With a launcher, give it a partition of at least 2.25 MB.

Tests run on macOS or Linux after one build, with the SDL2 headers installed. They check the logic, press keys in every screen and draw all of them with made-up data:

```bash
test/host/run.sh out          # tests, then pictures in out/img
out/web_server 8080           # the web page with made-up data, password k7mw-2xpt
```

| Where | What |
|---|---|
| `variants/cardputer_adv/core` | Messages, history, sending, stations heard. No hardware |
| `variants/cardputer_adv/ui` | Screens. `Backend.h` is all they know about the device |
| `variants/cardputer_adv/web` | Web page and its API. Run `tools/make_page.py` after changing `page.html` |
| `variants/cardputer_adv/companion_radio` | Joins them with MeshCore, Wi-Fi and the server |
| `variants/cardputer_adv/hw` | Display, keyboard, speaker |
| `MeshCore` | MeshCore 1.18.0, unchanged |

`tools/usb.py` takes screenshots and presses keys over USB.

## On the card

```
/prefs.json, /identity, /contacts3 ...    MeshCore's own files
/meshcore_custom/ui.txt                   brightness, volume, muted channels, page password
/meshcore_custom/history/                 one text file per chat
/meshcore_custom/keyboard_alt.txt         second keyboard layout
```

## Thanks and licences

- [MultiMote](https://github.com/MultiMote) for the original Cardputer ADV port, and everybody who contributed to it
- [MeshCore](https://github.com/meshcore-dev/MeshCore) and its contributors
- [LovyanGFX](https://github.com/lovyan03/LovyanGFX) for drawing

The code is under the [MIT licence](LICENSE), like the original. The letters on the screen come from the [ThingPulse OLED library](https://github.com/ThingPulse/esp8266-oled-ssd1306) ([licence](variants/cardputer_adv/ui/LICENSE-ThingPulse)), the arrows and ticks from DejaVu Sans ([licence](variants/cardputer_adv/ui/LICENSE-DejaVu)), the emoji from [Twemoji](https://github.com/jdecked/twemoji) by Twitter and other contributors, CC-BY 4.0, scaled down ([licence](variants/cardputer_adv/ui/LICENSE-Twemoji)).
