#pragma once
/* Drawing on a 240x135 canvas with 16 colours. The whole picture takes 16 KB of memory,
 * is drawn out of sight and sent in one go, so nothing flickers. */
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <stdint.h>

#include "core/emoji.h"

namespace gfx {

enum Color : uint8_t { BG, BAR, SEL, TXT, DIM, FAINT, ACC, GOOD, WARN, BAD, MINE, THEIRS, C1, C2, C3, C4 };

extern const lgfx::GFXfont XS, S, M, L;
using Font = lgfx::GFXfont;
using Canvas = lgfx::LGFX_Sprite;
enum Align : uint8_t { LEFT, CENTER, RIGHT };

constexpr int W = 240, H = 135;

bool begin(Canvas &c);
void theme(Canvas &c, bool light);

/** Starts a new picture. */
void clear(Canvas &c);
/** One row of the finished picture as 0xRRGGBB. The canvas has 16 colours, emoji have more, so these are added here. */
void row(Canvas &c, int y, uint32_t *rgb);
/** Something is drawn across the screen: emoji already there must not show through between these rows. */
void cover(int y, int h);

int width(Canvas &c, const Font &f, const char *t);
/** Draws one line on the baseline y, shortened with an ellipsis to maxW. Returns the width used. */
int put(Canvas &c, const Font &f, int x, int y, const char *t, Color color, int maxW = W, Align a = LEFT);

struct Line { uint16_t at, len; };
/** Breaks text that already went through text::drawable() into lines. Returns their number. */
int wrap(Canvas &c, const Font &f, const char *t, int maxW, Line *lines, int maxLines);
void line(Canvas &c, const Font &f, int x, int y, const char *t, Line l, Color color);

void bars(Canvas &c, int x, int y, int n, Color color);                // 0 to 4 signal bars, 14 x 11
void battery(Canvas &c, int x, int y, int percent, bool usb = false);  // 22 x 10
enum Icon : uint8_t { PERSON, TOWER, ROOM, SENSOR, HASH, MUTE, PHONE, WIFI, MOON, SAT, STAR };
void icon(Canvas &c, Icon i, int x, int y, Color color); // 11 x 11
void pill(Canvas &c, int x, int y, int w, int h, Color color);
Color nameColor(const char *name);

/** Made by tools/make_emoji.py. Opacity in the high half of a pixel, colour in the low half. */
struct Picture { uint16_t colors[16]; uint8_t pixels[emoji::SIZE * emoji::SIZE]; };
extern const Picture PICTURES[];

} // namespace gfx
