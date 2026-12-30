#pragma once
/* What the web page asks for, on top of the same Backend as the screens. Knows nothing about sockets,
 * so test/host can serve the page from a computer with made-up data. */
#include "ui/Backend.h"

#include <stdarg.h>

namespace web {

/** The body of an answer goes here in pieces. The firmware lets the radio work between them. */
class Sink {
public:
  virtual bool send(const char *data, size_t n) = 0; // false: nobody listens any more
};

class Json {
public:
  explicit Json(Sink &s) : sink(s) {}
  ~Json() { flush(); }
  Json &raw(const char *s) { while (*s) put(*s++); return *this; }
  Json &f(const char *format, ...) __attribute__((format(printf, 2, 3)));
  Json &str(const char *s);                       // quoted, with everything unusual escaped
  Json &hex(const uint8_t *p, size_t n);          // quoted
  Json &num(double v, int digits);                // null when it is not a number
  /** Between two items of a list: sends what is there, then other tasks may run. */
  void breathe() { if (n > SIZE / 2) flush(); }
  void flush() { if (n && alive) alive = sink.send(b, n); n = 0; }
  bool alive = true;

private:
  static constexpr size_t SIZE = 1400; // fits into one packet
  Sink &sink;
  char b[SIZE];
  size_t n = 0;
  void put(char c) { if (n == SIZE) flush(); b[n++] = c; }
};

/** Reads one value of "a=1&b=two%20words". False when it is missing or too long. */
bool param(const char *form, const char *name, char *dst, size_t size);

/** Who may use the page: a password, a slow-down for guessing, and a cookie that lasts until the restart. */
class Guard {
public:
  void begin(const uint8_t random[16]) { text::hex(token, random, 16); }
  /** who: address of the visitor, so that nobody can lock out others by guessing. */
  bool locked(uint32_t now, uint32_t who = 0) const { for (auto &t : tries) if (t.fails >= 5 && t.who == who && now - t.at < 30000) return true; return false; }
  bool login(const char *given, const char *password, uint32_t now, uint32_t who = 0);
  bool knows(const char *cookie) const;
  const char *cookie() const { return token; }
  /** Refuses pages that point their own name at this device. */
  static bool hostOk(const char *host, const char *address);

private:
  char token[33] = { 0 };
  struct Tries { uint32_t who = 0, at = 0; uint8_t fails = 0; } tries[8];
};

class Api {
public:
  explicit Api(Backend &backend) : b(backend) {}
  /** Answers GET /api/... Returns false for an unknown path. */
  bool get(const char *path, const char *query, Sink &out);
  /** Carries out POST /api/do. Returns nullptr when done, otherwise what is wrong. */
  const char *act(const char *form);

private:
  Backend &b;
  chat::Excerpt page;
  Settings s;
  Status st;
  Contact c;

  void state(Json &j);
  void chat(const char *query, Json &j);
  void contacts(Json &j);
  void heard(Json &j);
  void settings(Json &j);
  bool log(const char *query, Json &j, Sink &out);
  const char *change(const char *form);

  struct Target { bool channel; int slot; uint8_t key[32]; char name[33]; uint8_t type; };
  bool find(const char *id, Target &t);
  void chatId(Json &j, bool channel, int slot, const uint8_t *key);
  static uint32_t tag(const uint8_t *secret);
};

} // namespace web
