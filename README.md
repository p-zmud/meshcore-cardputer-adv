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
| Clock | A wrong date stays, even the phone cannot turn it back | Corrected by the stations around you: three that agree are enough. GPS, phone and web page set it too. Until then it shows `--:--`, and `-` instead of a guessed "last heard" |

## Guide

**Contents:** [First steps](#first-steps) · [Keys](#keys) · [Legend](#legend) · [Chats](#chats) · [Channels](#channels) · [Removing](#removing-channels-chats-and-contacts) · [Nodes](#nodes) · [Heard](#heard) · [Live](#live) · [Status and settings](#status-and-settings) · [Web page](#web-page)

### First steps

1. Screw the antenna on, put the SD card in and switch the Cardputer on.
2. Press `Opt`, choose **Settings**, go to **Country** under *Radio* and press `Enter`. Everybody around you must use the same one.
3. In the same place, set your **Name** and the **Time zone**.
4. Press `Esc` to go back, then `Opt` → **Announce me to everyone**. Others can now find you.
5. Open **Public** with `Enter`, type something and press `Enter` again. A green `↑` with a number means that repeaters passed it on.

<img src="images/guide/country.png" width="380" alt="List of countries with their radio settings"> <img src="images/guide/chats.png" width="380" alt="The list of chats">

### Keys

There are five screens: **Chats, Nodes, Heard, Live, Status**. The small squares in the top bar show which one you are on.

| Key | What it does |
|---|---|
| `Tab`, `←` `→` | Next or previous screen |
| `↑` `↓` | Choose, scroll. With `Fn` a whole page in lists |
| `Enter` | Open, send, confirm |
| `Esc` | Back |
| `Opt` | Menu for the screen you are on |
| `h` | Explains the screen and its signs. While you type, in a chat or a search, it is `Ctrl` + `H` |
| `↑` in a chat | Chooses a message, `Enter` shows its details, reply or send again |
| `Fn` + arrows in a chat | Moves when you have already typed something |
| Letters in Nodes | Search. To begin with an h, press `Shift` + `H` |
| `Ctrl` + `T` | Stops sending to this contact |
| `Ctrl` + `↑` | Brings the last sent text back |
| `Alt` + a c e l n o s x z | ą ć ę ł ń ó ś ź ż, with `Shift` the capitals |
| `Ctrl` + `Space` | Second keyboard layout, if there is one on the card |

### Legend

Press `h` to see this on the device. It opens at the part about the screen you came from, `↑` `↓` scroll. It is in the menu too: `Opt` → **Legend and keys**.

<img src="images/guide/legend_0.png" width="380" alt="The legend on the device">

**Who or what it is**

| Sign | Meaning |
|---|---|
| <img src="images/legend/channel.png" alt="channel"> | Channel: a group chat, everybody with its key can read it |
| <img src="images/legend/person.png" alt="person"> | Person |
| <img src="images/legend/room.png" alt="room"> | Room: a shared board on a server that keeps messages. You join it, sometimes with a password |
| <img src="images/legend/repeater.png" alt="repeater"> | Repeater: passes packets on, you cannot write to it |
| <img src="images/legend/sensor.png" alt="sensor"> | Sensor |
| <img src="images/legend/star.png" alt="star"> | Your favourite, stays near the top when sorted by last heard |

The **colour** of these signs has no meaning. It comes from the name and helps to tell entries apart.

**Chats and messages**

| Sign | Meaning |
|---|---|
| <img src="images/legend/unread.png" alt="unread"> | Number of unread messages |
| <img src="images/legend/unread_named.png" alt="unread named"> | Unread, and one of them calls you by name |
| <img src="images/legend/names_you.png" alt="names you"> | Frame around a message that calls you by name |
| <img src="images/legend/mute.png" alt="mute"> | Next to a channel: muted, no sound and no pop-up |
| <img src="images/legend/try.png" alt="try"> | Being sent, second try. In the list of chats: <img src="images/legend/sending.png" alt="sending"> |
| <img src="images/legend/delivered.png" alt="delivered"> | Delivered, the other device confirmed it |
| <img src="images/legend/failed.png" alt="failed"> | No confirmation came back. It may have arrived all the same |
| <img src="images/legend/sent.png" alt="sent"> | Sent, but no station was heard passing it on yet |
| <img src="images/legend/relayed.png" alt="relayed"> | Sent, and three stations were heard passing it on |

Only messages to one person or room are confirmed. In a channel `↑` with a number is the best sign you can get.

**Signal**

| Sign | Meaning |
|---|---|
| <img src="images/legend/bars.png" alt="bars"> | Signal of a station heard directly. Green: good, orange: weak, red: at the limit |
| <img src="images/legend/bars_old.png" alt="bars old"> | Grey: nothing heard from it for half an hour |
| `-95 dBm` | Strength. Closer to zero is stronger: -80 is better than -110 |
| `SNR 5.5` | Signal above the noise. More is better, LoRa still works a little below zero |
| `12x` | Packets received from it |
| `hears you` | It answered, so the way back works too |
| `direct`, `2 hops` | No repeater in between, or two of them |

**Top bar**

| Sign | Meaning |
|---|---|
| <img src="images/legend/tab.png" alt="tab"> | The screen you are on |
| <img src="images/legend/tab_unread.png" alt="tab unread"> | Unread messages in Chats |
| <img src="images/legend/gps.png" alt="gps"> <img src="images/legend/gps_searching.png" alt="gps searching"> | GPS: position known, still searching |
| <img src="images/legend/mute.png" alt="mute"> | Sound is off |
| <img src="images/legend/moon.png" alt="moon"> | Sleeps while the screen is off and no phone is connected, to save the battery |
| <img src="images/legend/phone.png" alt="phone"> | A phone is connected over Bluetooth |
| <img src="images/legend/wifi.png" alt="wifi"> | Wi-Fi or the hotspot is ready |
| <img src="images/legend/wifi_app.png" alt="wifi app"> | An app is connected over it |
| <img src="images/legend/wifi_waiting.png" alt="wifi waiting"> | Not connected to Wi-Fi yet |
| <img src="images/legend/battery.png" alt="battery"> <img src="images/legend/battery_low.png" alt="battery low"> | Battery. Orange from 25%, red from 10% |
| <img src="images/legend/battery_usb.png" alt="battery usb"> | On the USB cable of a computer. A plain charger charges as well but shows no bolt: the board has no way to tell the program about it |

### Chats

<img src="images/guide/channel.png" width="380" alt="An open channel"> <img src="images/guide/direct_sending.png" width="380" alt="A message to one person being sent">

`Enter` opens a chat. Type and press `Enter` to send. You can go on writing while a message is on its way, and a text you have not sent waits until you come back.

Press `↑` to choose a message and `Enter` for its details: when, how strong, over which stations. **Reply**, **Send again** and **Copy to message** are at the bottom, `←` `→` choose between them.

<img src="images/guide/message_sent.png" width="380" alt="Details of a sent message with the stations that relayed it"> <img src="images/guide/message_received.png" width="380" alt="Details of a received message with signal and route">

To write to somebody for the first time, find them in **Nodes**, press `Enter` and choose **Message**.

### Channels

`Opt` → **Add a channel**:

- `#name` joins a public topic. Everybody who types the same name is in it.
- Any other name makes a private channel. Enter its key, or leave the key empty to make a new one.

Inside a channel, `Opt` offers **Mute**, **Share this channel (QR)**, **Clear this history** and **Remove this channel**.

<img src="images/guide/add_channel.png" width="380" alt="Adding a channel"> <img src="images/guide/menu_channel.png" width="380" alt="Menu of a channel">

### Removing channels, chats and contacts

There are two ways, both ask before anything happens:

- **From the list:** choose the entry in Chats, press `Opt`, the first line is **Remove** with its name.
- **From inside:** open it, press `Opt` and choose **Remove this channel** or **Remove this chat**, right below **Clear this history**.

<img src="images/guide/menu_chats.png" width="380" alt="Menu of the list of chats with Remove on top"> <img src="images/guide/menu_direct.png" width="380" alt="Menu of a chat with a person">

| What | Messages | Afterwards |
|---|---|---|
| **Remove** a channel | Stay on the card | You receive nothing from it. For a `#topic` type its name to come back. A private channel needs its key, so save it with **Share this channel (QR)** first |
| **Remove** a chat with a person or room | Deleted | The contact stays in Nodes, the chat is back when a new message comes |
| **Clear this history** | Deleted | A channel stays in the list. A chat with a person or room leaves it, as with **Remove** |
| **Delete** on the page of a contact in Nodes | Stay | The contact is back after its next announcement |

To get rid of a channel together with its messages, use **Clear this history** first and then **Remove**.

**Public** has a key everybody knows. To come back, add a channel named `Public` with the key `8b3387e9c5cdea6ac9e5edbaa115cd72`.

### Nodes

<img src="images/guide/nodes_distance.png" width="380" alt="Stations sorted by distance"> <img src="images/guide/node.png" width="380" alt="Details of a person">

Everybody whose announcement has reached you, also from far away over repeaters. On the right you see how long ago that was. Type to search, `Opt` sorts by last heard, name or distance and shows only people, repeaters or rooms. `Enter` opens the details with these actions:

- **Message**: write to a person or room. **Join**: enter a room.
- **Ping**: asks a repeater or room to answer and shows the signal of every hop.
- **Star**, **Forget route** (the next message looks for a new way), **Delete**.

<img src="images/guide/node_ping_done.png" width="380" alt="Result of a ping"> <img src="images/guide/help_nodes.png" width="380" alt="Explanation after pressing h in Nodes">

### Heard

<img src="images/guide/heard.png" width="380" alt="Stations heard directly with signal bars"> <img src="images/guide/help_heard.png" width="380" alt="Explanation after pressing h in Heard">

Stations your own radio receives, without a repeater in between. The number in the title is how many there are.

**Heard 0** means nobody has been received since the Cardputer was switched on: the list starts empty every time. That is normal at first, stations announce themselves only now and then, often hours apart. To ask right away, press `Opt` → **Find repeaters nearby**, or `Enter` while the list is empty. Those that answer are marked `hears you`. Still nothing? Check the antenna and the **Country** in the settings, then try a window or a higher place.

### Live

<img src="images/guide/live.png" width="380" alt="Packets as they arrive"> <img src="images/guide/help_live.png" width="380" alt="Explanation after pressing h in Live">

Everything your radio receives, as it arrives, also packets that are not meant for you. It shows whether there is any traffic around you and who carries it. Nothing needs to be done here.

Each row is one packet: how long ago, its kind, the station you received it from, hops and SNR. The bars on top are packets per minute for the last half hour.

| Kind | What it is |
|---|---|
| Channel | Message in a channel, also one you are not in |
| Message | Message to one person. Only the recipient can read it |
| Ack | Confirmation of a message |
| Advert | A station announces itself |
| Path | A station tells which way messages reach it |
| Trace | A ping |
| Control | Question who is nearby, or an answer to it |

### Status and settings

<img src="images/guide/status.png" width="380" alt="Radio, packets, phone, GPS and battery">

**Status** shows radio, packets, Bluetooth PIN or address, GPS and battery. `Enter` shows your contact as a QR code for the MeshCore app.

**Settings** are in every menu. `←` `→` change a value, `Enter` lets you type or choose it.

**Refresh receiver** is for places with a strong transmitter nearby. It can leave the receiver deaf: nothing arrives any more, although stations are in reach. Switched on, the receiver starts anew every 4 seconds, as MeshCore advises for repeaters. It does not reach further than a receiver that works well, so it is off at first. Together with **Sleep with screen off** the Cardputer wakes up every 4 seconds for it, which takes more battery.

### Radio log

To compare places, antennas or settings, switch on **Settings** → **Radio log on the card**. It is off at first. Every day gets a CSV file in `/meshcore_custom/log`, which a spreadsheet opens. The web page lists the files under **Settings** and downloads them.

| Event | What it tells |
| --- | --- |
| `start` | The log was switched on, the device started or the radio was set differently, with the radio settings and the number of the reset reason |
| `rx` | A packet arrived: type, signal, hops, size and the station that sent it to you, as the first bytes of its key |
| `bad` | A packet arrived damaged, with the number of them since the start |
| `tx`, `tx-failed` | A packet was sent, or the radio could not send it |
| `repeated` | A station passed your message on |
| `hears` | A station answered **Find repeaters nearby**, `snr` is how well it hears you |
| `status` | Once a minute: background noise, battery, position from GPS, packets since the start, free memory, signal of the Wi-Fi (0: not connected) |
| `wifi` | The Wi-Fi was lost, with the reason number of the ESP32, or is back |

Times are in UTC, `up` counts seconds since the start. Until the clock is set, the lines go to `no-clock.csv`. New lines are written once a minute, so switch off with **Power off** or lose the last one. The log never has the text of messages, but it shows **where you were and when**. To delete it, delete the folder on the card.

### Letters and emoji

The screen has the letters of Western Europe and 600 emoji in colour, with 35 flags among them. Other letters with accents are drawn without them (ż as z), other alphabets as a small box, and rare emoji are left out. Messages are sent, stored and shown on the web page as they are.

For other alphabets put a layout file on the card: ready ones are in [keyboard_layouts](keyboard_layouts), and MultiMote has a [layout editor](https://github.com/MultiMote/cardputer-adv-layout-editor).

## Web page

![The web page with a list of chats and an open channel](images/web.png)

There are two ways to it. Bluetooth is off in the meantime, because the memory is only enough for one of them.

**Over a Wi-Fi network**, at home or on the hotspot of your phone:

1. `Opt` → **Connect to Wi-Fi**. The Cardputer restarts and shows the networks around you, the strongest first.
2. Choose one with `Enter`, type its password and press `Enter` again. Capital letters count.
3. Scan the QR code, or open the address next to it. The phone or computer must be on the same network. The page asks for the password shown there.

<img src="images/guide/wifi_list.png" width="380" alt="Wi-Fi networks with their signal"> <img src="images/guide/wifi_password.png" width="380" alt="Typing the password of a network">

The network is saved once the connection works, and used again after the next start. **Hidden network** at the end of the list lets you type a name. Only 2.4 GHz networks can be found, the device has no 5 GHz radio. Networks of hotels and cafes often keep their guests apart or ask for a login page; use the own hotspot there.

**Without any network**: `Opt` → **Open on phone or computer** starts an own hotspot and shows a QR code to join it. If a network is saved, the same entry uses that one.

To go back to Bluetooth: **Settings** → **Connection**.

Chats, stations, signals, live packets and all settings are there. The page comes from the device itself and loads nothing from the internet.

![QR code of the hotspot, connection settings and the light colours](images/more.png)

**Who can get in**

- Nothing is reachable until you switch Wi-Fi or the hotspot on.
- The password is random and made on the first start. You see it next to the QR code and can change it in the settings. A new one works at once: everybody else has to log in again, and on the hotspot join it again. After five wrong tries that visitor has to wait half a minute.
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
/meshcore_custom/log/                     radio log, one CSV file per day
```

## Thanks and licences

- [MultiMote](https://github.com/MultiMote) for the original Cardputer ADV port, and everybody who contributed to it
- [MeshCore](https://github.com/meshcore-dev/MeshCore) and its contributors
- [LovyanGFX](https://github.com/lovyan03/LovyanGFX) for drawing

The code is under the [MIT licence](LICENSE), like the original. The letters on the screen come from the [ThingPulse OLED library](https://github.com/ThingPulse/esp8266-oled-ssd1306) ([licence](variants/cardputer_adv/ui/LICENSE-ThingPulse)), the arrows and ticks from DejaVu Sans ([licence](variants/cardputer_adv/ui/LICENSE-DejaVu)), the emoji from [Twemoji](https://github.com/jdecked/twemoji) by Twitter and other contributors, CC-BY 4.0, scaled down ([licence](variants/cardputer_adv/ui/LICENSE-Twemoji)).
