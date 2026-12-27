#pragma once
// Who is really within radio range: the station that sent each packet over the last hop.
#include <stdint.h>
#include <string.h>

namespace radio {

/** What a received packet says about its last transmitter. */
struct Origin {
  uint8_t key[6];     // leading bytes of the public key
  uint8_t len = 0;    // how many of them are known, 0: unknown
  bool relay = false; // true: a repeater passing the packet on, false: the author itself
};

enum : uint8_t { T_REQ = 0, T_RESPONSE = 1, T_TEXT = 2, T_ACK = 3, T_ADVERT = 4, T_GROUP = 5, T_GROUP_DATA = 6, T_ANON = 7, T_PATH = 8, T_TRACE = 9, T_MULTI = 10, T_CONTROL = 11 };

inline const char *typeName(uint8_t t) {
  static const char *N[] = { "Request", "Response", "Message", "Ack", "Advert", "Channel", "Ch. data", "Login", "Path", "Trace", "Multi", "Control" };
  return t < 12 ? N[t] : "Other";
}

/** pathLen is in wire format: hash size - 1 in the upper two bits, hop count below. */
inline Origin originOf(bool flood, uint8_t type, uint8_t pathLen, const uint8_t *path, const uint8_t *payload, size_t n) {
  Origin o;
  uint8_t hops = pathLen & 63, size = (pathLen >> 6) + 1;
  if (type == T_TRACE) return o; // its path holds signal levels, not stations
  if (flood && hops) {           // every repeater appends itself, so the last entry is the one we hear
    o.len = size > 3 ? 3 : size;
    memcpy(o.key, path + (hops - 1) * size, o.len);
    o.relay = true;
  } else if (!hops && type == T_ADVERT && n >= 32) {
    o.len = 6;
    memcpy(o.key, payload, 6);
  } else if (!hops && type == T_CONTROL && n >= 14 && (payload[0] & 0xF0) == 0x90) { // discovery reply
    o.len = 6;
    memcpy(o.key, payload + 6, 6);
  } else if (flood && (type == T_TEXT || type == T_REQ || type == T_RESPONSE || type == T_PATH) && n >= 2) {
    o.len = 1;
    o.key[0] = payload[1];
  }
  return o; // a direct packet does not say who passed it on
}

/** 0 to 4 bars: how far the signal is above the weakest one this spreading factor can still decode. */
inline int bars(float snr, int sf) {
  float margin = snr + 7.5f + 2.5f * (sf - 7);
  return margin >= 15 ? 4 : margin >= 10 ? 3 : margin >= 5 ? 2 : margin >= 0 ? 1 : 0;
}

struct Station {
  static constexpr int HIST = 24;
  uint8_t key[6];
  uint8_t len = 0;
  bool relay = false;
  int16_t rssi = 0, best = -200;
  int8_t snr4 = 0;
  uint8_t histCount = 0;
  int8_t hist[HIST]; // SNR in quarter dB, oldest first
  uint32_t last = 0, first = 0, count = 0;
  bool answered = false; // it answered our call, so it hears us
  int8_t back4 = 0;      // and this well
};

class HeardTable {
public:
  static constexpr int MAX = 32;

  Station *note(const Origin &o, int16_t rssi, int8_t snr4, uint32_t ms) {
    if (!o.len) return nullptr;
    Station *s = find(o.key, o.len);
    if (!s) {
      s = &st[0];
      for (auto &x : st) {
        if (!x.len) { s = &x; break; }
        if ((int32_t)(x.last - s->last) < 0) s = &x;
      }
      *s = Station();
      s->first = ms;
    }
    if (o.len > s->len) { memcpy(s->key, o.key, o.len); s->len = o.len; }
    s->relay |= o.relay;
    s->rssi = rssi;
    s->snr4 = snr4;
    if (rssi > s->best) s->best = rssi;
    s->last = ms;
    s->count++;
    if (s->histCount == Station::HIST) memmove(s->hist, s->hist + 1, --s->histCount);
    s->hist[s->histCount++] = snr4;
    return s;
  }

  /** The entry with the same known leading bytes. Two different candidates are never merged. */
  Station *find(const uint8_t *key, uint8_t len) {
    Station *hit = nullptr;
    for (auto &x : st) {
      if (!x.len || memcmp(x.key, key, x.len < len ? x.len : len)) continue;
      if (x.len == len) return &x;
      if (hit) return nullptr;
      hit = &x;
    }
    return hit;
  }

  /** Fills idx with the latest first. */
  int sorted(uint8_t *idx) const {
    int n = 0;
    for (int i = 0; i < MAX; i++) {
      if (!st[i].len) continue;
      int j = n++;
      while (j && (int32_t)(st[i].last - st[idx[j - 1]].last) > 0) { idx[j] = idx[j - 1]; j--; }
      idx[j] = i;
    }
    return n;
  }
  const Station &at(int i) const { return st[i]; }
  int within(uint32_t now, uint32_t ms) const {
    int n = 0;
    for (auto &x : st) n += x.len && now - x.last <= ms;
    return n;
  }

private:
  Station st[MAX];
};

struct PacketNote {
  uint32_t ms;
  int16_t rssi;
  int8_t snr4;
  uint8_t type, hops, len;
  bool flood;
  Origin from;
};

/** The last packets and the traffic of the last half hour. */
class Feed {
public:
  static constexpr int MAX = 40, MINUTES = 30;
  void add(const PacketNote &p) {
    step(p.ms);
    ring[total++ % MAX] = p;
    perMin[minute % MINUTES]++;
  }
  void step(uint32_t ms) {
    uint32_t m = ms / 60000;
    if (m - minute >= MINUTES) { memset(perMin, 0, sizeof perMin); minute = m; }
    while (minute != m) perMin[++minute % MINUTES] = 0;
  }
  int count() const { return total < MAX ? total : MAX; }
  const PacketNote &latest(int i) const { return ring[(total - 1 - i) % MAX]; }
  uint32_t all() const { return total; }
  /** i = 0 is the current minute. */
  uint16_t inMinute(int i) const { return (uint32_t)i > minute ? 0 : perMin[(minute - i) % MINUTES]; }
  uint32_t lastHalfHour() const {
    uint32_t n = 0;
    for (int i = 0; i < MINUTES; i++) n += inMinute(i);
    return n;
  }

private:
  PacketNote ring[MAX];
  uint16_t perMin[MINUTES] = { 0 };
  uint32_t total = 0, minute = 0;
};

} // namespace radio
