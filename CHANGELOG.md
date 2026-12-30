# Plus 1.0.0 (not released yet)

First version of the fork, based on MultiMote's 2026.10.1 with MeshCore 1.18.0.

* New screens: Chats, Nodes, Heard, Live and Status, one menu on `Opt`, dark and light colours, no flicker
* Messages keep their state, signal, route and the stations that relayed them, also after a restart
* Writing goes on while a message is being sent, up to 4 wait their turn
* A confirmation that comes late counts, the message is not sent again
* A message that was on its way when the Cardputer went off is shown as not delivered
* A warning when the card is full or pulled out and messages cannot be saved
* Heard: stations received directly, with signal and whether they hear you
* Ping shows the signal of every hop and works with 1, 2 and 3 byte path hashes
* Contacts: sorting by distance, filters, stars, delete, route with names
* Channels: add, join `#topics`, share by QR code, mute, remove
* Remove any channel or chat from the list of chats, or next to "Clear this history"
* `h` explains the signs on the screen, `Ctrl` + `H` where letters are text. In Nodes, Heard and Live it also tells what the screen is for
* A bolt on the battery while a computer powers the Cardputer over USB
* Settings on the device: country, radio, brightness, colours, screen time, volume
* `Opt` → **Connect to Wi-Fi** shows the networks around you to choose from, and a wrong password is not saved
* No made-up "heard just now" after switching on: until the clock is set, times are shown as `-`, and wrong ones are repaired
* A correct clock survives a restart
* The web page no longer uses up the memory, which could cut the Cardputer off from the Wi-Fi until it was switched off. If it happens anyway, the Wi-Fi comes back by itself
* The web page loads the long list of stations only when it is needed
* Up to 64 messages wait for a phone instead of 128. All of them are on the card anyway
* A new web password works at once, without a restart
* Radio log on the card, off at first: every packet with its signal, noise, battery and position, as a CSV file per day that the web page can download
* **Refresh receiver** in the settings, off at first, against a receiver that strong signals nearby made deaf
* Own hotspot, and a web page with chats, stations, packets and settings
* Apps over Wi-Fi (TCP port 5000) have to be switched on, they need no password
* Polish letters on `Alt`, without a layout file
* A missing SD card or LoRa cap no longer needs a restart
* Tests on a computer

# 2026.10.1

* Fix contact hop count display.
* Fix direct message ACK handling.
* Other small fixes.

# 2026.10.0

* Update MeshCore to 1.17.1
* Fix tools actions order
* `Ctrl+R` to reset path (instead of `R`)
* Block keys if message is sending

# 2026.7.3

* Add default scope (region) option to the settings
* Add search box to the contacts page
* Move layout icon to the status bar

# 2026.7.2

* Remove messages preview screen
* Add "New message" screen that appears when a new message is received when screen is off or current page is main
* Move unsynced messages count to the stats page
* After selecting chat and pressing `Esc`, current page is restored to the previous one

# 2026.7.1

* Multiple direct message sending attempts
* Press `Ctrl+T` to break resending
* Press `Ctrl+Up` to insert last sent message into the text field
* Add arrows to font
* Fix screen not updated on new message

# 2026.7.0

* Add versioning
* **Cardputer hardware abstraction rework**
  - Remove M5Unified, M5GFX, and M5Cardputer
  - Replace M5GFX with "LovyanGFX"
  - Replace M5Cardputer with "Adafruit TCA8418"
* **[BREAKING] Keyboard layout rework**
  - Support keyboard layers based on key modifiers (`Fn`, `OPT`, `Ctrl`, `Alt`, `Shift`)
  - Allow overriding the base layout
  - Layout file format changed (check the Wiki for details)
  - Improve chat page `Fn` + `Arrows` logic (an empty input line does not require pressing `Fn`; the logic is reversed when typing)
* **Power consumption reduced**
  - Sleep mode (power saving): from ~52mA to ~22mA
* Remove G0 button handling
* Add more Unicode blocks to font
* Move shutdown and reset to the tools menu
* Move node name to the settings menu and make it editable
* Move status icons to the left side
* Add unread icon
* Fix chat input line truncated at the wrong side
* Do not pop up the message preview in the chat page
