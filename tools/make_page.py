#!/usr/bin/env python3
"""Packs web/page.html into web/page.cpp: python3 tools/make_page.py"""
import base64, gzip, hashlib, pathlib, re

here = pathlib.Path(__file__).resolve().parent.parent / "variants/cardputer_adv/web"
page = (here / "page.html").read_text(encoding="utf-8")
# lines keep their meaning without the indentation, that saves a little flash
page = "\n".join(l.strip() for l in page.splitlines() if l.strip()) + "\n"
script = re.search(r"<script>(.*?)</script>", page, re.S).group(1)
style = re.search(r"<style>(.*?)</style>", page, re.S).group(1)
digest = lambda t: "'sha256-" + base64.b64encode(hashlib.sha256(t.encode()).digest()).decode() + "'"
policy = ("default-src 'none'; connect-src 'self'; script-src " + digest(script) + "; style-src " + digest(style)
          + "; form-action 'none'; base-uri 'none'; frame-ancestors 'none'")
data = gzip.compress(page.encode(), 9, mtime=0)
rows = "\n".join("  " + ",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32))
(here / "page.cpp").write_text(f"""// Made by tools/make_page.py from page.html, do not edit.
#include "page.h"

namespace web {{
const char POLICY[] = "{policy}";
const uint8_t PAGE[] = {{
{rows}
}};
const size_t PAGE_SIZE = sizeof PAGE;
}} // namespace web
""")
print(f"{len(page)} bytes, {len(data)} packed")
