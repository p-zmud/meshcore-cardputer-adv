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
