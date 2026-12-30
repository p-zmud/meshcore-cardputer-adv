#!/usr/bin/env python3
"""Pictures for the README, from the screens that test/host/run.sh draws with made-up data.

    test/host/run.sh out && python3 tools/make_images.py out/img        (needs Pillow)
"""
import glob
import os
import sys

from PIL import Image, ImageDraw

SHEETS = {
    "screens": ["chats", "channel", "direct_sending", "message_sent", "nodes_distance", "node", "heard", "live", "node_ping_done"],
    "more": ["web_hotspot", "settings_link", "light_chats"],
}
# one picture each, for the guide
SINGLE = ["help_nodes", "chats", "channel", "message_sent", "message_received", "direct_sending", "nodes_distance", "node", "node_ping_done", "heard", "help_heard", "live", "help_live", "status",
          "menu_channel", "menu_direct", "menu_chats", "remove_channel", "add_channel", "country", "web_hotspot", "wifi_list", "wifi_password", "web_wifi", "legend_0"]
# the signs of the legend (SIGNS in Draw.cpp), by row; "" is a heading or needs no picture
SIGNS = ["", "channel", "person", "room", "repeater", "sensor", "", "mute", "unread", "unread_named",
         "", "try", "sending", "delivered", "failed", "sent", "relayed", "names_you",
         "", "", "", "", "", "", "star", "", "", "", "",
         "", "", "", "", "", "", "bars", "bars_old", "", "", "", "",
         "", "", "", "", "", "", "", "", "", "", "", "",
         "", "tab", "tab_unread", "gps", "gps_searching", "", "moon", "phone", "wifi", "wifi_app", "wifi_waiting", "battery", "battery_low", "battery_usb"]
SCALE, GAP, EDGE = 2, 20, 10


def screen(folder, name):
    found = [f for f in glob.glob(os.path.join(folder, "*.ppm")) if os.path.basename(f)[3:-4] == name]
    if len(found) != 1:
        sys.exit(f"no picture '{name}' in {folder}")
    im = Image.open(found[0])
    im = im.resize((im.width * SCALE, im.height * SCALE), Image.NEAREST)
    out = Image.new("RGBA", (im.width + 2 * EDGE, im.height + 2 * EDGE), (0, 0, 0, 0))
    ImageDraw.Draw(out).rounded_rectangle((0, 0, out.width - 1, out.height - 1), 12, fill=(38, 40, 43, 255))
    out.paste(im, (EDGE, EDGE))
    return out


folder = sys.argv[1]
target = os.path.join(os.path.dirname(__file__), "..", "images")
os.makedirs(target, exist_ok=True)
for sheet, names in SHEETS.items():
    parts = [screen(folder, n) for n in names]
    w, h = parts[0].size
    rows = (len(parts) + 2) // 3
    im = Image.new("RGBA", (3 * w + 2 * GAP, rows * h + (rows - 1) * GAP), (0, 0, 0, 0))
    for i, p in enumerate(parts):
        im.paste(p, (i % 3 * (w + GAP), i // 3 * (h + GAP)))
    im.save(os.path.join(target, sheet + ".png"), optimize=True)
    print(sheet, im.size)

os.makedirs(os.path.join(target, "guide"), exist_ok=True)
os.makedirs(os.path.join(target, "legend"), exist_ok=True)
for name in SINGLE:
    screen(folder, name).save(os.path.join(target, "guide", name + ".png"), optimize=True)
for i, name in enumerate(SIGNS):
    if name:
        page = Image.open(glob.glob(os.path.join(folder, f"*_legend_{i // 7}.ppm"))[0])
        y = 18 + i % 7 * 16 + 1  # as in drawLegend
        sign = page.crop((0, y, 46, y + 16))
        sign.resize((92, 32), Image.NEAREST).save(os.path.join(target, "legend", name + ".png"), optimize=True)
print(len(SINGLE), "screens,", sum(map(bool, SIGNS)), "signs")
