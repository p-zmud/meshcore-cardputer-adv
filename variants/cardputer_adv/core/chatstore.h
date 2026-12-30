#pragma once
// All conversations: an index in memory and the messages on the card.
#include "chatlog.h"

namespace chat {

class Files {
public:
  virtual int32_t size(const char *path) = 0; // -1: no such file
  virtual int read(const char *path, uint32_t at, void *dst, size_t n) = 0;
  virtual bool append(const char *path, const void *src, size_t n) = 0;
  virtual bool remove(const char *path) = 0;
  virtual void list(const char *dir, void (*each)(void *, const char *name), void *arg) = 0;
};

struct Chat {
  uint8_t key[32];
  bool used, channel, out, mention;
  State state;
  uint8_t repeats;
  uint16_t unread, lastId;
  uint32_t time, touched; // of the last message; order within this run
  char preview[56];
};

/** A few messages read apart from the open conversation, for the web page. */
struct Excerpt {
  static constexpr int MAX = 20;
  int count() const { return n; }
  Message &msg(int i) { return m[(head + i) % MAX]; }
  uint32_t at(int i) const { return offs[(head + i) % MAX]; } // place in the file, names a message
  bool older = false;

  Message *add() {
    if (reader->blockStart >= end) { rest.clear(); return &rest; }
    if (n == MAX) { head = (head + 1) % MAX; n--; older = true; }
    int i = (head + n++) % MAX;
    offs[i] = reader->blockStart;
    return &m[i];
  }
  Message *byId(uint16_t id) {
    for (int i = n - 1; i >= 0; i--) if (msg(i).out && msg(i).id == id) return &msg(i);
    return nullptr;
  }
  void settled(uint16_t) {}
  void seen() {}

private:
  friend class Store;
  Message m[MAX], rest;
  uint32_t offs[MAX], end = 0;
  int head = 0, n = 0;
  Reader<Excerpt> *reader = nullptr;
};

class Store {
public:
  static constexpr int CHATS = 72, WINDOW = 30;
  static constexpr uint32_t TAIL = 9000;

  Store(Files &f, const char *channelDir, const char *directDir) : fs(f), dirC(channelDir), dirD(directDir) { memset(chats, 0, sizeof chats); }

  void begin() {
    for (int c = 0; c < 2; c++) {
      Listing l{ this, c == 1 };
      fs.list(c ? dirC : dirD, [](void *p, const char *name) {
        auto *l = (Listing *)p;
        uint8_t key[32] = { 0 };
        const char *base = strrchr(name, '/');
        if (text::unhex(key, 32, base ? base + 1 : name) == (l->channel ? 16 : 32)) l->store->scan(l->channel, key);
      }, &l);
    }
    revision++;
  }

  // ------------------------------------------------------------ index
  Chat *find(bool channel, const uint8_t *key) {
    for (auto &c : chats) if (c.used && c.channel == channel && !memcmp(c.key, key, channel ? 16 : 32)) return &c;
    return nullptr;
  }
  Chat *at(int i) { return i >= 0 && i < CHATS && chats[i].used ? &chats[i] : nullptr; }
  int unreadChats() const { int n = 0; for (auto &c : chats) n += c.used && c.unread; return n; }
  int unreadMessages() const { int n = 0; for (auto &c : chats) n += c.used ? c.unread : 0; return n; }
  uint32_t rev() const { return revision; }
  uint32_t dropped = 0; // messages that left the open window at the top because new ones came

  // ------------------------------------------------------------ writing
  /** Stores a message. Received ones count as unread unless the conversation is on screen. */
  bool add(bool channel, const uint8_t *key, const Message &m, bool onScreen, bool mention = false) {
    char path[112], b[2 * TEXT_MAX + 96];
    pathOf(path, sizeof path, channel, key);
    int bytes = format(b, sizeof b, m);
    int32_t at = fs.size(path);
    if (bytes > 0 && !m.out && onScreen) bytes += snprintf(b + bytes, sizeof b - bytes, "=0,S\n"); // read at once
    bool ok = bytes > 0 && fs.append(path, b, bytes);
    Chat *c = touch(channel, key);
    note(*c, m);
    if (!m.out && !onScreen) { c->unread++; c->mention |= mention; }
    if (isOpen(channel, key)) {
      if (atEnd) { dropped += n == WINDOW; push(m, at < 0 ? 0 : at); } // else it is read later, on the way down
    }
    revision++;
    return ok;
  }

  void delivered(const uint8_t *key, uint16_t id, uint32_t ms) {
    char b[32];
    unsigned tenths = ms / 100 > 65535 ? 65535 : ms / 100;
    snprintf(b, sizeof b, "=%u,D,%u\n", id, tenths);
    event(false, key, id, b, [&](Message &m) { m.state = State::Delivered; m.rtt = tenths; });
  }
  void failed(const uint8_t *key, uint16_t id) {
    char b[32];
    snprintf(b, sizeof b, "=%u,F\n", id);
    event(false, key, id, b, [](Message &m) { if (m.state != State::Delivered) m.state = State::Failed; });
  }
  void repeated(bool channel, const uint8_t *key, uint16_t id, const uint8_t *hash, uint8_t len) {
    char b[32], h[8];
    text::hex(h, hash, len > 3 ? 3 : len);
    snprintf(b, sizeof b, "=%u,R,%s\n", id, h);
    event(channel, key, id, b, [&](Message &m) { State s = m.state; addRepeat(m, hash, len); if (s == State::Sending || s == State::Failed) m.state = s; });
    Chat *c = find(channel, key);
    if (c && c->out && c->lastId == id && c->repeats < 255) c->repeats++;
  }
  /** Changes what is shown while an attempt is on its way; nothing is written. */
  void sending(const uint8_t *key, uint16_t id, uint8_t attempt) {
    for (int i = 0; i < n; i++) {
      Message &m = msg(i);
      if (m.out && m.id == id && isOpen(false, key)) { m.state = State::Sending; m.attempt = attempt; }
    }
    Chat *c = find(false, key);
    if (c && c->lastId == id) c->state = State::Sending;
    revision++;
  }
  void markRead(bool channel, const uint8_t *key) {
    Chat *c = find(channel, key);
    if (!c || !c->unread) return;
    c->unread = 0;
    c->mention = false;
    char path[112];
    pathOf(path, sizeof path, channel, key);
    fs.append(path, "=0,S\n", 5);
    revision++;
  }
  void forget(bool channel, const uint8_t *key) {
    char path[112];
    pathOf(path, sizeof path, channel, key);
    fs.remove(path);
    if (Chat *c = find(channel, key)) c->used = false;
    if (isOpen(channel, key)) { n = 0; hasOlder = false; atEnd = true; }
    revision++;
  }

  // ------------------------------------------------------------ the open conversation
  void open(bool channel, const uint8_t *key) {
    opened = true;
    openChannel = channel;
    memset(openKey, 0, 32);
    memcpy(openKey, key, channel ? 16 : 32);
    latest();
  }
  void close() { opened = false; n = 0; }
  bool isOpen(bool channel, const uint8_t *key) const { return opened && channel == openChannel && !memcmp(key, openKey, channel ? 16 : 32); }
  int count() const { return n; }
  Message &msg(int i) { return ring[(head + i) % WINDOW]; }
  bool older() const { return hasOlder; }
  bool newer() const { return !atEnd; }

  void latest() {
    char path[112];
    pathOf(path, sizeof path, openChannel, openKey);
    int32_t size = fs.size(path);
    load(path, size > (int32_t)TAIL ? size - TAIL : 0, size < 0 ? 0 : size, size < 0 ? 0 : size);
  }
  /** Moves the window back. Returns the index the first message of before has now, or -1. */
  int loadOlder() {
    if (!hasOlder || !n) return -1;
    char path[112];
    pathOf(path, sizeof path, openChannel, openKey);
    int32_t size = fs.size(path);
    uint32_t mark = offs[head], end = offs[(head + (n > 9 ? 9 : n - 1)) % WINDOW];
    load(path, end > TAIL ? end - TAIL : 0, end, size < 0 ? 0 : size);
    return indexOf(mark);
  }
  /** Moves the window on. Returns the index the last message of before has now, or -1. */
  int loadNewer() {
    if (atEnd || !n) return -1;
    char path[112];
    pathOf(path, sizeof path, openChannel, openKey);
    int32_t size = fs.size(path);
    uint32_t mark = offs[(head + n - 1) % WINDOW], start = offs[(head + (n > 9 ? n - 9 : 0)) % WINDOW];
    stopFull = true;
    load(path, start, size < 0 ? 0 : size, size < 0 ? 0 : size, false);
    stopFull = false;
    return indexOf(mark);
  }

  /** Reads the messages before that place in the file, 0: the latest ones. */
  void read(bool channel, const uint8_t *key, uint32_t before, Excerpt &e) {
    char path[112], b[512];
    pathOf(path, sizeof path, channel, key);
    int32_t got = fs.size(path);
    uint32_t size = got < 0 ? 0 : got, end = before && before < size ? before : size;
    uint32_t from = end > TAIL ? end - TAIL : 0, to = end + 2000 < size ? end + 2000 : size; // a delivery may be noted a little later
    Reader<Excerpt> r(e);
    e.reader = &r;
    e.n = e.head = 0;
    e.end = end;
    e.older = from > 0;
    r.start(from);
    if (from) r.skipPartial();
    while (from < to && (got = fs.read(path, from, b, to - from < sizeof b ? to - from : sizeof b)) > 0) { r.feed(b, got); from += got; }
    r.end();
    e.reader = nullptr;
  }

  // ------------------------------------------------------------ sink of the reader
  Message *add() {
    uint32_t at = reader->blockStart;
    if (scanning) { flush(); scanMsg.clear(); scanned++; hasScan = true; scanDone = false; return &scanMsg; }
    if (at >= loadEnd || (stopFull && n == WINDOW)) { beyond = true; skipped.clear(); return &skipped; }
    Message empty;
    empty.clear();
    push(empty, at);
    return &msg(n - 1);
  }
  Message *byId(uint16_t id) {
    if (scanning) return hasScan && scanMsg.id == id ? &scanMsg : nullptr;
    for (int i = n - 1; i >= 0; i--) if (msg(i).out && msg(i).id == id) return &msg(i);
    return nullptr;
  }
  /** It is known how the sending of that message ended. */
  void settled(uint16_t id) {
    if (!scanning) return;
    if (hasScan && scanMsg.id == id) scanDone = true;
    for (auto &x : waiting) if (x == id) x = 0;
  }
  void seen() { if (scanning) { flush(); hasScan = false; scanUnread = 0; } }

private:
  struct Listing { Store *store; bool channel; };
  Files &fs;
  const char *dirC, *dirD;
  Chat chats[CHATS];
  uint32_t revision = 0, clock = 0;

  bool opened = false, openChannel = false, hasOlder = false, atEnd = true;
  uint8_t openKey[32];
  Message ring[WINDOW], skipped;
  uint32_t offs[WINDOW];
  int head = 0, n = 0;
  uint32_t loadEnd = 0;
  bool stopFull = false, beyond = false;
  Reader<Store> *reader = nullptr;

  bool scanning = false, hasScan = false, scanDone = false;
  Message scanMsg;
  uint16_t waiting[8]; // sent, and no word yet of how it ended
  int scanned = 0, scanUnread = 0;

  void pathOf(char *b, size_t size, bool channel, const uint8_t *key) {
    int o = snprintf(b, size, "%s/", channel ? dirC : dirD);
    static const char H[] = "0123456789abcdef";
    for (int i = 0; i < (channel ? 16 : 32); i++) { b[o++] = H[key[i] >> 4]; b[o++] = H[key[i] & 15]; }
    b[o] = 0;
  }
  void push(const Message &m, uint32_t at) {
    if (n == WINDOW) { head = (head + 1) % WINDOW; n--; hasOlder = true; }
    int i = (head + n++) % WINDOW;
    ring[i] = m;
    offs[i] = at;
  }
  int indexOf(uint32_t at) const {
    for (int i = 0; i < n; i++) if (offs[(head + i) % WINDOW] == at) return i;
    return -1;
  }
  template <typename F> void event(bool channel, const uint8_t *key, uint16_t id, const char *line, F change) {
    char path[112];
    pathOf(path, sizeof path, channel, key);
    fs.append(path, line, strlen(line));
    if (isOpen(channel, key)) if (Message *m = byId(id)) change(*m);
    Chat *c = find(channel, key);
    if (c && c->out && c->lastId == id) {
      Message m;
      m.clear();
      m.state = c->state;
      change(m);
      c->state = m.state;
    }
    revision++;
  }

  void feed(const char *path, uint32_t from, uint32_t to) {
    char b[512];
    while (from < to) {
      int got = fs.read(path, from, b, to - from < sizeof b ? to - from : sizeof b);
      if (got <= 0) break;
      reader->feed(b, got);
      from += got;
      if (stopFull && beyond) break;
    }
    reader->end();
  }
  /** Shows the messages that start in [from, end). Events up to a little later still count. */
  void load(const char *path, uint32_t from, uint32_t end, uint32_t size, bool partial = true) {
    Reader<Store> r(*this);
    reader = &r;
    r.start(from);
    if (from && partial) r.skipPartial();
    n = head = 0;
    hasOlder = from > 0;
    loadEnd = end;
    beyond = false;
    feed(path, from, end + 2000 < size ? end + 2000 : size);
    atEnd = end >= size && !beyond;
    reader = nullptr;
  }

  Chat *touch(bool channel, const uint8_t *key) {
    Chat *c = find(channel, key);
    if (!c) {
      for (auto &x : chats) {
        if (!x.used) { c = &x; break; }
        if (!c || x.time < c->time || (x.time == c->time && x.touched < c->touched)) c = &x;
      }
      memset(c, 0, sizeof *c);
      c->used = true;
      c->channel = channel;
      memcpy(c->key, key, channel ? 16 : 32);
    }
    c->touched = ++clock;
    return c;
  }
  void note(Chat &c, const Message &m) {
    text::copy(c.preview, sizeof c.preview, m.text);
    c.time = m.time;
    c.out = m.out;
    c.state = m.state;
    c.repeats = m.out ? m.hops : 0;
    c.lastId = m.id;
  }
  void flush() {
    if (!hasScan || !scanMsg.id) return;
    if (!scanMsg.out) scanUnread++;
    else if (!scanDone) { memmove(waiting, waiting + 1, sizeof waiting - sizeof waiting[0]); waiting[7] = scanMsg.id; }
    scanDone = true; // counted
  }
  void scan(bool channel, const uint8_t *key) {
    char path[112];
    pathOf(path, sizeof path, channel, key);
    int32_t size = fs.size(path);
    if (size <= 0) return;
    scanning = true;
    hasScan = false;
    scanned = scanUnread = 0;
    memset(waiting, 0, sizeof waiting);
    scanMsg.clear();
    Reader<Store> r(*this);
    reader = &r;
    uint32_t from = size > 3000 ? size - 3000 : 0;
    r.start(from);
    if (from) r.skipPartial();
    feed(path, from, size);
    bool last = hasScan;
    flush();
    scanning = false;
    reader = nullptr;
    if (!scanned) return;
    Chat *c = touch(channel, key);
    note(*c, scanMsg);
    c->unread = last || scanUnread ? scanUnread : 0;
    if (!channel) for (uint16_t id : waiting) if (id) failed(key, id); // the device went off while trying, nothing goes on with it
  }
};

} // namespace chat
