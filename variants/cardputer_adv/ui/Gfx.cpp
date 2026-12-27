#include "Gfx.h"

#include "core/text_util.h"

namespace gfx {

static const uint32_t DARK[16] = { 0x000000, 0x14222E, 0x1F4059, 0xFFFFFF, 0xAEBCC7, 0x465866, 0x5AB4FF, 0x5EE08A,
                                   0xFFB454, 0xFF7373, 0x17527F, 0x22313D, 0xFF9D73, 0x3FDCC0, 0xFFD166, 0xFF8FC0 };
static const uint32_t LIGHT[16] = { 0xFFFFFF, 0xDCE6EE, 0xB5D6F0, 0x000000, 0x3E4C57, 0xA3B1BC, 0x0A5DA8, 0x0B6B33,
                                    0x8A4B00, 0xB3141F, 0xBFDDF5, 0xE4EAEF, 0x9A3A0C, 0x006457, 0x6B5200, 0x9B1B60 };

bool begin(Canvas &c) {
  c.setColorDepth(lgfx::palette_4bit);
  if (!c.createSprite(W, H)) return false;
  theme(c, false);
  return true;
}

void theme(Canvas &c, bool light) {
  const uint32_t *p = light ? LIGHT : DARK;
  for (int i = 0; i < 16; i++) c.setPaletteColor(i, (uint8_t)(p[i] >> 16), (uint8_t)(p[i] >> 8), (uint8_t)p[i]);
}

int width(Canvas &c, const Font &f, const char *t) {
  c.setFont(&f);
  return c.textWidth(t);
}

int put(Canvas &c, const Font &f, int x, int y, const char *t, Color color, int maxW, Align a) {
  char b[200];
  if (maxW <= 0) return 0;
  text::drawable(b, sizeof b - 4, t);
  c.setFont(&f);
  int w = c.textWidth(b);
  if (w > maxW) {
    do {
      text::dropLast(b);
      size_t n = strlen(b);
      while (n && b[n - 1] == ' ') b[--n] = 0;
      strcpy(b + n, "\xE2\x80\xA6");
      w = c.textWidth(b);
      if (w <= maxW || !n) break;
      b[n] = 0;
    } while (true);
  }
  c.setTextDatum(lgfx::textdatum_t::baseline_left);
  c.setTextColor((uint32_t)color);
  c.drawString(b, a == LEFT ? x : a == RIGHT ? x - w : x - w / 2, y);
  return w;
}

int wrap(Canvas &c, const Font &f, const char *t, int maxW, Line *lines, int maxLines) {
  c.setFont(&f);
  int n = 0;
  size_t i = 0;
  while (t[i] == ' ') i++;
  while (t[i] && n < maxLines) {
    size_t start = i, space = 0;
    int w = 0;
    char one[5];
    while (t[i]) {
      size_t l = text::charLen(t + i);
      memcpy(one, t + i, l);
      one[l] = 0;
      if (t[i] == ' ') space = i;
      int cw = c.textWidth(one);
      if (w + cw > maxW && i > start) break;
      w += cw;
      i += l;
    }
    size_t end = i;
    if (t[i] && space > start) end = space;
    lines[n++] = { (uint16_t)start, (uint16_t)(end - start) };
    i = end;
    while (t[i] == ' ') i++;
  }
  if (!n) lines[n++] = { 0, 0 };
  return n;
}

void line(Canvas &c, const Font &f, int x, int y, const char *t, Line l, Color color) {
  char b[200];
  size_t n = l.len < sizeof b - 1 ? l.len : sizeof b - 1;
  memcpy(b, t + l.at, n);
  b[n] = 0;
  c.setFont(&f);
  c.setTextDatum(lgfx::textdatum_t::baseline_left);
  c.setTextColor((uint32_t)color);
  c.drawString(b, x, y);
}

void bars(Canvas &c, int x, int y, int n, Color color) {
  for (int i = 0; i < 4; i++) c.fillRect(x + i * 4, y + 8 - i * 2 - (i == 3), 3, 3 + i * 2 + (i == 3), (uint32_t)(i < n ? color : FAINT));
}

void battery(Canvas &c, int x, int y, int percent, bool usb) {
  Color k = percent <= 10 ? BAD : percent <= 25 ? WARN : usb ? ACC : GOOD;
  c.drawRect(x, y, 20, 10, (uint32_t)DIM);
  c.fillRect(x + 20, y + 3, 2, 4, (uint32_t)DIM);
  int w = (percent < 0 ? 0 : percent > 100 ? 100 : percent) * 16 / 100;
  c.fillRect(x + 2, y + 2, w < 1 ? 1 : w, 6, (uint32_t)k);
}

static const uint16_t ICONS[][11] = {
  { 0x070, 0x0F8, 0x0F8, 0x0F8, 0x070, 0x000, 0x1FC, 0x3FE, 0x3FE, 0x3FE, 0x000 }, // person
  { 0x202, 0x525, 0x525, 0x575, 0x525, 0x222, 0x020, 0x070, 0x070, 0x0F8, 0x000 }, // tower
  { 0x020, 0x070, 0x0F8, 0x1FC, 0x3FE, 0x7FF, 0x1FC, 0x1DC, 0x18C, 0x18C, 0x000 }, // room
  { 0x070, 0x050, 0x050, 0x070, 0x050, 0x070, 0x0F8, 0x0F8, 0x0F8, 0x070, 0x000 }, // sensor
  { 0x098, 0x098, 0x3FE, 0x3FE, 0x098, 0x130, 0x7FC, 0x7FC, 0x130, 0x130, 0x000 }, // hash
  { 0x408, 0x21C, 0x13C, 0x0FC, 0x7FC, 0x7EC, 0x7E4, 0x0FA, 0x03D, 0x01C, 0x00C }, // mute
  { 0x1FC, 0x104, 0x104, 0x104, 0x104, 0x104, 0x104, 0x1FC, 0x1DC, 0x1FC, 0x000 }, // phone
  { 0x0F8, 0x306, 0x401, 0x0F8, 0x104, 0x202, 0x070, 0x088, 0x000, 0x020, 0x020 }, // wifi
  { 0x070, 0x1E0, 0x3C0, 0x3C0, 0x780, 0x780, 0x3C1, 0x3E3, 0x1FE, 0x07C, 0x000 }, // moon
  { 0x020, 0x070, 0x050, 0x0D8, 0x08A, 0x18C, 0x1FC, 0x3AE, 0x727, 0x623, 0x000 }, // position
  { 0x020, 0x020, 0x070, 0x7FF, 0x3FE, 0x1FC, 0x0F8, 0x1FC, 0x18C, 0x306, 0x000 }, // star
};

void icon(Canvas &c, Icon i, int x, int y, Color color) {
  for (int r = 0; r < 11; r++) for (int k = 0; k < 11; k++) if (ICONS[i][r] >> (10 - k) & 1) c.drawPixel(x + k, y + r, (uint32_t)color);
}

void pill(Canvas &c, int x, int y, int w, int h, Color color) { c.fillRoundRect(x, y, w, h, h / 2 < 4 ? h / 2 : 4, (uint32_t)color); }

Color nameColor(const char *name) {
  static const Color K[] = { C1, C2, C3, C4, ACC, GOOD };
  uint32_t h = 2166136261u;
  for (; *name; name++) h = (h ^ (uint8_t)*name) * 16777619u;
  return K[(h >> 8) % 6];
}

} // namespace gfx
