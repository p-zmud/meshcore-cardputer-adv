#pragma once
// Editable line of UTF-8 text with a caret.
#include "text_util.h"

class TextBox {
public:
  static constexpr size_t MAX = 164;

  void limit(size_t bytes) { max = bytes < MAX ? bytes : MAX; }
  size_t limit() const { return max; }
  void clear() { b[0] = 0; n = at = 0; }
  void set(const char *s) {
    char t[MAX + 1];
    text::copy(t, max + 1, s);
    strcpy(b, t);
    n = at = strlen(b);
  }
  bool insert(const char *s) {
    size_t l = strlen(s);
    if (!l || n + l > max) return false;
    memmove(b + at + l, b + at, n - at + 1);
    memcpy(b + at, s, l);
    n += l;
    at += l;
    return true;
  }
  bool backspace() {
    if (!at) return false;
    size_t p = before(at);
    memmove(b + p, b + at, n - at + 1);
    n -= at - p;
    at = p;
    return true;
  }
  void left() { if (at) at = before(at); }
  void right() { if (at < n) at += text::charLen(b + at); }
  void home() { at = 0; }
  void end() { at = n; }

  const char *c_str() const { return b; }
  size_t size() const { return n; }
  size_t caret() const { return at; }
  bool empty() const { return !n; }

private:
  char b[MAX + 1] = { 0 };
  size_t n = 0, at = 0, max = MAX;
  size_t before(size_t p) const {
    while (p && ((uint8_t)b[--p] & 0xC0) == 0x80) {}
    return p;
  }
};
