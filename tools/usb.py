#!/usr/bin/env python3
"""Talks to a Cardputer on USB, for tests (needs pyserial and Pillow).

    usb.py <port> info                how it is doing: memory, stack, packets
    usb.py <port> shot picture.png    what is on the screen
    usb.py <port> keys "Thello E"     types; capitals are keys: E enter, X esc, T tab, B backspace, O opt, U D L R arrows
"""
import sys
import time

import serial

DARK = "000000 14222E 1F4059 FFFFFF AEBCC7 465866 5AB4FF 5EE08A FFB454 FF7373 17527F 22313D FF9D73 3FDCC0 FFD166 FF8FC0"
LIGHT = "FFFFFF DCE6EE B5D6F0 000000 3E4C57 A3B1BC 0A5DA8 0B6B33 8A4B00 B3141F BFDDF5 E4EAEF 9A3A0C 006457 6B5200 9B1B60"


def main():
    port, what = sys.argv[1:3]
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 3
    s.dtr = s.rts = False  # do not reset it
    s.open()
    s.reset_input_buffer()
    s.write({"info": "i\n", "shot": "s\n"}.get(what, "k" + "".join(sys.argv[3:]) + "\n").encode())
    want, end = {"info": "[INFO]", "shot": "[SCREEN]"}.get(what, "[KEYS]"), time.time() + 5
    while time.time() < end:
        line = s.readline().decode("utf-8", "replace").strip()
        if line.startswith(want):
            break
    else:
        sys.exit("no answer")
    print(line)
    if what != "shot":
        return
    from PIL import Image
    w, h = map(int, line.split()[1:3])
    rows = [s.readline().decode("ascii", "replace").strip() for _ in range(h)]
    if any(len(r) != w for r in rows):
        sys.exit("the picture is not complete")
    colours = LIGHT if len(sys.argv) > 4 and sys.argv[4] == "light" else DARK
    pal = [tuple(bytes.fromhex(c)) for c in colours.split()]
    im = Image.new("RGB", (w, h))
    im.putdata([pal[int(c, 16)] for r in rows for c in r])
    im.resize((w * 3, h * 3), Image.NEAREST).save(sys.argv[3])


main()
