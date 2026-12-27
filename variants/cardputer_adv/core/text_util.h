#pragma once
// Text helpers without any hardware dependency, tested on a computer (see test/).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace text {

inline size_t charLen(const char *s) {
  uint8_t b = (uint8_t)*s;
  size_t want = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
  for (size_t i = 1; i < want; i++) {
    if (((uint8_t)s[i] & 0xC0) != 0x80) return i; // cut short or broken
  }
  return want;
}

inline uint32_t codeAt(const char *s, size_t len) {
  const uint8_t *b = (const uint8_t *)s;
  switch (len) {
    case 2: return (b[0] & 0x1Fu) << 6 | (b[1] & 0x3Fu);
    case 3: return (b[0] & 0x0Fu) << 12 | (b[1] & 0x3Fu) << 6 | (b[2] & 0x3Fu);
    case 4: return (b[0] & 0x07u) << 18 | (b[1] & 0x3Fu) << 12 | (b[2] & 0x3Fu) << 6 | (b[3] & 0x3Fu);
    default: return b[0] < 0x80 ? b[0] : 0xFFFD;
  }
}

/** Copies whole UTF-8 characters only. Returns the number of bytes written. */
inline size_t copy(char *dst, size_t size, const char *src) {
  size_t o = 0;
  if (!size) return 0;
  while (*src) {
    size_t l = charLen(src);
    if (o + l >= size) break;
    memcpy(dst + o, src, l);
    o += l;
    src += l;
  }
  dst[o] = 0;
  return o;
}

inline void dropLast(char *s) {
  size_t n = strlen(s);
  while (n && ((uint8_t)s[--n] & 0xC0) == 0x80) {}
  s[n] = 0;
}

/** Characters present in ui/fonts.cpp. Keep in step with tools/make_fonts.py. */
inline bool inFont(uint32_t u) {
  static const uint16_t R[][2] = { { 0x20, 0x7E },     { 0xA0, 0xFF },     { 0x2010, 0x2027 }, { 0x2030, 0x203A }, { 0x20AC, 0x20AC },
                                   { 0x2190, 0x2193 }, { 0x25A1, 0x25A1 }, { 0x2605, 0x2605 }, { 0x2713, 0x2713 }, { 0x2717, 0x2717 } };
  for (auto &r : R) {
    if (u >= r[0] && u <= r[1]) return true;
  }
  return false;
}

/** The plain letter under a Polish, Czech, Turkish... one, or 0. */
inline char plainLetter(uint32_t u) {
  static const char P[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
  static_assert(sizeof P == 0x80 + 1, "U+0100 to U+017F");
  if (u >= 0x100 && u < 0x180) return P[u - 0x100];
  return u >= 0x218 && u <= 0x21B ? "SsTt"[u - 0x218] : 0;
}

inline const char *emojiText(uint32_t u) {
  if (u >= 0x1F600 && u <= 0x1F606) return u == 0x1F602 ? "xD" : ":D";
  switch (u) {
    case 0x1F923: return "xD";
    case 0x1F607: case 0x1F60A: case 0x1F642: case 0x263A: case 0x1F917: return ":)";
    case 0x1F609: return ";)";
    case 0x1F60B: case 0x1F61B: case 0x1F61C: case 0x1F61D: return ":P";
    case 0x1F60D: case 0x1F970: case 0x1F618: return ":*";
    case 0x1F60E: return "B)";
    case 0x1F622: case 0x1F62D: return ":'(";
    case 0x1F61E: case 0x1F614: case 0x1F641: case 0x2639: return ":(";
    case 0x1F62E: case 0x1F632: return ":o";
    case 0x1F620: case 0x1F621: return ">:(";
    case 0x1F914: return "hmm";
    case 0x1F44D: return "(y)";
    case 0x1F44E: return "(n)";
    case 0x1F44B: return "(wave)";
    case 0x1F64F: return "(thanks)";
    case 0x2764: case 0x1F49A: case 0x1F499: case 0x1F49B: case 0x1F9E1: return "<3";
    case 0x2705: case 0x2714: return "\xE2\x9C\x93";
    case 0x274C: return "\xE2\x9C\x97";
    case 0x2B50: return "\xE2\x98\x85";
    default: return nullptr;
  }
}

/** Turns any UTF-8 text into characters the fonts have: common emoji become emoticons, the rest a small box. */
inline void drawable(char *dst, size_t size, const char *src) {
  size_t o = 0;
  bool box = false;
  if (!size) return;
  while (*src) {
    size_t l = charLen(src);
    uint32_t u = codeAt(src, l);
    const char *put = nullptr;
    char one[5] = { 0 };
    if (inFont(u)) {
      memcpy(one, src, l);
      put = one;
      box = false;
    } else if ((one[0] = plainLetter(u))) {
      put = one;
      box = false;
    } else if (u == '\n' || u == '\r' || u == '\t') {
      put = " ";
      box = false;
    } else if (u == 0xFE0F || u == 0x200D || u == 0x200B || (u >= 0x1F3FB && u <= 0x1F3FF)) {
      put = nullptr; // joins or colours the emoji before it
    } else if ((put = emojiText(u))) {
      box = false;
    } else if (!box) {
      put = "\xE2\x96\xA1";
      box = true; // one box for a whole run
    }
    src += l;
    if (!put) continue;
    size_t n = strlen(put);
    if (o + n >= size) break;
    memcpy(dst + o, put, n);
    o += n;
  }
  dst[o] = 0;
}

/** Short age such as "12s", "5m", "3h", "2d". */
inline void age(char *b, size_t n, uint32_t s) {
  if (s < 60) snprintf(b, n, "%us", (unsigned)s);
  else if (s < 3600) snprintf(b, n, "%um", (unsigned)(s / 60));
  else if (s < 86400) snprintf(b, n, "%uh", (unsigned)(s / 3600));
  else if (s < 86400 * 999u) snprintf(b, n, "%ud", (unsigned)(s / 86400));
  else snprintf(b, n, "-");
}

/** Before this date the clock has clearly not been set. */
constexpr uint32_t CLOCK_OK = 1767225600; // 2026-01-01
inline bool clockSet(uint32_t t) { return t >= CLOCK_OK - 86400u * 365; }
/** False for a time saved while the clock was wrong. */
inline bool known(uint32_t t, uint32_t now) { return clockSet(t) && (t <= now || t - now <= 86400); }

/** "14:05" today, "Mon 14:05" this week, "27.12" earlier. Empty when the clock was wrong. */
inline void when(char *b, size_t n, uint32_t t, uint32_t now, int tzHours, bool withDay = true) {
  if (!known(t, now)) { b[0] = 0; return; }
  int64_t local = (int64_t)t + tzHours * 3600, today = ((int64_t)now + tzHours * 3600) / 86400;
  int64_t day = local / 86400;
  unsigned m = (unsigned)(local % 86400 / 60);
  if (day == today || !withDay) { snprintf(b, n, "%02u:%02u", m / 60, m % 60); return; }
  if (day < today && today - day < 7) {
    static const char *D[] = { "Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed" };
    snprintf(b, n, "%s %02u:%02u", D[day % 7], m / 60, m % 60);
    return;
  }
  // civil date from days since 1970 (Howard Hinnant's algorithm)
  int64_t z = day + 719468, era = z / 146097;
  unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  snprintf(b, n, "%02u.%02u", doy - (153 * mp + 2) / 5 + 1, mp < 10 ? mp + 3 : mp - 9);
}

/** Splits "name: message" of a channel message. Returns the start of the message; name is empty when there is none. */
inline const char *splitSender(const char *msg, char *name, size_t size) {
  const char *c = strstr(msg, ": ");
  name[0] = 0;
  if (!c || c == msg || c - msg > 32) return msg;
  size_t n = c - msg;
  char tmp[40];
  memcpy(tmp, msg, n);
  tmp[n] = 0;
  copy(name, size, tmp);
  return c + 2;
}

/** True when the text calls this node: "@[name]" as phones write it, or "@name". */
inline bool mentions(const char *msg, const char *name) {
  size_t n = strlen(name);
  if (!n) return false;
  for (const char *p = strchr(msg, '@'); p; p = strchr(p + 1, '@')) {
    if (p[1] == '[' && !strncmp(p + 2, name, n) && p[2 + n] == ']') return true;
    if (!strncmp(p + 1, name, n)) {
      char e = p[1 + n];
      if (!((e >= '0' && e <= '9') || (e >= 'a' && e <= 'z') || (e >= 'A' && e <= 'Z') || (e & 0x80))) return true;
    }
  }
  return false;
}

/** "@[name]" the way it is shown: "@name". */
inline void mentionsPlain(char *dst, size_t size, const char *src) {
  size_t o = 0;
  const char *close = nullptr;
  for (; *src && o + 1 < size; src++) {
    if (src == close) { close = nullptr; continue; }
    dst[o++] = *src;
    if (*src == '@' && src[1] == '[' && (close = strchr(src, ']'))) src++;
  }
  while (*src && o && (dst[o - 1] & 0xC0) == 0x80 && (*src & 0xC0) == 0x80) o--; // no half characters
  dst[o] = 0;
}

inline void hex(char *dst, const uint8_t *src, size_t n) {
  static const char H[] = "0123456789ABCDEF";
  for (size_t i = 0; i < n; i++) { *dst++ = H[src[i] >> 4]; *dst++ = H[src[i] & 15]; }
  *dst = 0;
}

inline int hexVal(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

/** Returns the number of bytes, or -1 when the text is not pure hex or too long. */
inline int unhex(uint8_t *dst, size_t size, const char *s) {
  size_t n = strlen(s);
  if (n % 2 || n / 2 > size) return -1;
  for (size_t i = 0; i < n / 2; i++) {
    int a = hexVal(s[2 * i]), b = hexVal(s[2 * i + 1]);
    if (a < 0 || b < 0) return -1;
    dst[i] = a << 4 | b;
  }
  return n / 2;
}

} // namespace text
