#pragma once
/* Chat history on the SD card.
 *
 * Every message is a line ">> text" (sent) or "<< text" (received), exactly as in the original firmware.
 * Extra lines start with '#' or '=', which the original firmware skips, so a card works with both:
 *   #<unix time>,<id>,<snr*4>,<rssi>,<hash size>,<path hex or ->   describes the message on the next line
 *   =<id>,D,<ms>        delivered, round trip time
 *   =<id>,F             not delivered
 *   =<id>,R,<hash hex>  repeated by this station
 *   =0,S                everything above has been read
 */
#include "text_util.h"

#include <stdlib.h>

namespace chat {

constexpr int TEXT_MAX = 200; // MeshCore allows 160 bytes, a post in a room comes with the name of its author
constexpr int VIA_MAX = 24;   // bytes of path kept per message

enum class State : uint8_t { None, Sending, Sent, Delivered, Failed };

struct Message {
  char text[TEXT_MAX];
  uint32_t time;
  uint16_t id;      // 0: written by the original firmware
  uint16_t rtt;     // tenths of a second
  int16_t rssi;     // 0: unknown
  int8_t snr4;
  uint8_t hashSize; // received: hash size of the path; 0: path unknown
  uint8_t hops;     // received: hops; sent: number of repeats heard
  uint8_t via[VIA_MAX]; // received: the path; sent: 3 bytes per station that repeated it
  State state;
  bool out;
  uint8_t attempt;  // while sending, not stored

  void clear() { memset(this, 0, sizeof *this); }
};

/** Adds a station that repeated a sent message. False when it is already known or there is no room. */
inline bool addRepeat(Message &m, const uint8_t *hash, uint8_t len) {
  uint8_t h[3] = { 0 };
  memcpy(h, hash, len > 3 ? 3 : len);
  if (m.hops >= VIA_MAX / 3) return false;
  for (int i = 0; i < m.hops; i++) if (!memcmp(m.via + 3 * i, h, 3)) return false;
  memcpy(m.via + 3 * m.hops++, h, 3);
  if (m.state != State::Delivered) m.state = State::Sent;
  return true;
}

/** Writes the '#' line and the message. Returns the length. dst needs 320 bytes. */
inline int format(char *dst, size_t size, const Message &m) {
  char via[2 * VIA_MAX + 1] = "-", line[TEXT_MAX];
  int fit = m.hashSize ? VIA_MAX / m.hashSize : 0, bytes = m.out ? 0 : (m.hops < fit ? m.hops : fit) * m.hashSize; // of a long route the first stations
  if (bytes > 0) text::hex(via, m.via, bytes);
  text::copy(line, sizeof line, m.text);
  for (char *p = line; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
  return snprintf(dst, size, "#%u,%u,%d,%d,%u,%u,%s\n%s %s\n", (unsigned)m.time, m.id, m.snr4, m.rssi, m.hashSize, m.out ? 0 : m.hops, via, m.out ? ">>" : "<<", line);
}

/** Reads lines one by one and hands over messages. Sink needs: Message *add(); Message *byId(uint16_t); void settled(uint16_t); void seen(). */
template <typename Sink> class Reader {
public:
  uint32_t blockStart = 0; // file position of the message being read, with its '#' line

  explicit Reader(Sink &s) : sink(s) { meta.clear(); }
  void start(uint32_t at) { pos = lineStart = blockStart = at; }

  void feed(const char *data, size_t n) {
    for (size_t i = 0; i < n; i++) {
      pos++;
      if (data[i] == '\n') end();
      else if (data[i] != '\r' && len < sizeof buf - 1) buf[len++] = data[i];
    }
  }
  /** Drops what has been read so far of the current line, for a file entered in the middle. */
  void skipPartial() { skip = true; }
  void end() {
    buf[len] = 0;
    if (!skip && len) line();
    skip = false;
    len = 0;
    lineStart = pos;
  }

private:
  Sink &sink;
  char buf[320];
  size_t len = 0;
  uint32_t pos = 0, lineStart = 0;
  bool skip = false, hasMeta = false;
  Message meta;

  void line() {
    if (buf[0] == '#') {
      unsigned t, id, hs, hops;
      int snr, rssi;
      char via[2 * VIA_MAX + 2] = "";
      meta.clear();
      hasMeta = sscanf(buf, "#%u,%u,%d,%d,%u,%u,%49s", &t, &id, &snr, &rssi, &hs, &hops, via) == 7 && hs <= 4 && hops <= 63;
      if (!hasMeta) return;
      blockStart = lineStart;
      meta.time = t; meta.id = id; meta.snr4 = snr; meta.rssi = rssi; meta.hashSize = hs; meta.hops = hops;
      if (text::unhex(meta.via, sizeof meta.via, via) < 0) {
        memset(meta.via, 0, sizeof meta.via);
        if (hops) meta.hashSize = 0; // the first version kept nothing of a long route
      }
      return;
    }
    if (buf[0] == '=') {
      unsigned id;
      char kind, rest[16] = "";
      if (sscanf(buf, "=%u,%c,%15s", &id, &kind, rest) < 2) return;
      if (kind == 'S') { sink.seen(); return; }
      if (!id) return;
      if (kind == 'D' || kind == 'F') sink.settled(id);
      Message *m = sink.byId(id);
      if (!m || !m->out) return;
      if (kind == 'D') { m->state = State::Delivered; m->rtt = atoi(rest); }
      else if (kind == 'F' && m->state != State::Delivered) m->state = State::Failed;
      else if (kind == 'R') {
        uint8_t h[3];
        int n = text::unhex(h, sizeof h, rest);
        if (n > 0) addRepeat(*m, h, n);
      }
      return;
    }
    if (len < 4 || (buf[0] != '>' && buf[0] != '<') || buf[1] != buf[0] || buf[2] != ' ') { hasMeta = false; return; }
    if (!hasMeta) blockStart = lineStart;
    Message *m = sink.add();
    if (hasMeta) *m = meta; else m->clear();
    hasMeta = false;
    m->out = buf[0] == '>';
    if (m->out) { m->hops = 0; m->state = m->id ? State::Sent : State::None; }
    text::copy(m->text, sizeof m->text, buf + 3);
  }
};

} // namespace chat
