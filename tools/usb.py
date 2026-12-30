#!/usr/bin/env python3
"""Talks to a Cardputer on USB, for tests (needs pyserial and Pillow).

    usb.py <port> info                how it is doing: memory, stack, packets
    usb.py <port> shot picture.png    what is on the screen
    usb.py <port> keys "Thello E"     types; capitals are keys: E enter, X esc, T tab, B backspace, O opt, H Ctrl+H, U D L R arrows
"""
import sys
import time

import serial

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
    if any(len(r) != w * 3 for r in rows):
        sys.exit("the picture is not complete")
    im = Image.new("RGB", (w, h))
    im.putdata([tuple(int(c, 16) * 17 for c in r[x:x + 3]) for r in rows for x in range(0, w * 3, 3)])
    im.resize((w * 3, h * 3), Image.NEAREST).save(sys.argv[3])


main()
