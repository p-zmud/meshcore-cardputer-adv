#pragma once
// Fills the made-up mesh, for the screenshots and for trying the web page. Everything here is invented.
#include "fake.h"

namespace demo {

inline chat::Message in(Fake &f, const char *t, uint32_t age, int rssi, int snr4, std::initializer_list<uint8_t> path = {}, uint8_t hs = 2) {
  chat::Message m; m.clear(); text::copy(m.text, sizeof m.text, t); m.id = 1; m.time = f.now() - age; m.rssi = rssi; m.snr4 = snr4; m.hashSize = hs; m.hops = path.size() / hs; std::copy(path.begin(), path.end(), m.via); return m;
}
inline chat::Message out(Fake &f, const char *t, uint32_t age, uint16_t id) { chat::Message m; m.clear(); text::copy(m.text, sizeof m.text, t); m.id = id; m.out = true; m.time = f.now() - age; m.state = chat::State::Sent; return m; }

inline void packet(Fake &f, uint32_t age, uint8_t type, int hops, std::initializer_list<uint8_t> from, int rssi, int snr4, bool flood = true) {
  radio::PacketNote p{}; p.ms = f.t - age; p.type = type; p.hops = hops; p.rssi = rssi; p.snr4 = snr4; p.flood = flood; p.len = 60; p.from.len = from.size(); p.from.relay = hops; std::copy(from.begin(), from.end(), p.from.key);
  f.packets.add(p);
  f.table.note(p.from, rssi, snr4, p.ms);
}

inline void fill(Fake &f) {
  f.person("Hilltop North", 2, { 0x33, 0xC6, 0x10 }, 0x40, {}, 240, 48.27, 16.33);
  f.person("Water tower", 2, { 0xA1, 0x07, 0x22 }, 0x41, { 0x33, 0xC6 }, 1900, 48.15, 16.50);
  f.person("Marta", 1, { 0x51, 0xB2, 0x03 }, 0x42, { 0x33, 0xC6, 0xA1, 0x07 }, 65, 48.19, 16.41, true);
  f.person("Jonas mobile", 1, { 0x77, 0x01, 0x09 }, 0xFF, {}, 7300);
  f.person("Hikers club", 3, { 0x0C, 0x44, 0x81 }, 0x40, {}, 15000, 48.05, 16.2);
  f.person("Weather station Łąka", 4, { 0xE0, 0x12, 0x33 }, 0x43, { 0x33, 0xC6, 0xA1, 0x07, 0x0C, 0x44 }, 90000);
  f.person("Żółta Wieża 🗼 Very Long Name", 2, { 0x33, 0x9A, 0x55 }, 0xFF, {}, 400000, 48.9, 17.1);
  for (int i = 0; i < 30; i++) { char n[32]; snprintf(n, sizeof n, "Repeater %c%02d", 'A' + i % 5, i); f.person(n, 2, { (uint8_t)(0x80 + i), (uint8_t)i }, i % 3 ? 0x40 | (i % 7) : 0xFF, { 0x33, 0xC6, 0xA1, 0x07, 1, 2, 3, 4, 5, 6, 7, 8 }, 3600 * (i + 3)); }
  uint8_t pub[16] = { 0x8b, 0x33 }, hik[16] = { 1, 2 }, pri[16] = { 5, 6 };
  f.addChannel("Public", pub); f.addChannel("#hiking", hik); f.addChannel("Family", pri);
  Advert ad{}; memcpy(ad.key, f.list[2].key, 6); ad.pathLen = 0x43; ad.ms = f.t - 65000; ad.snr4 = 18; const uint8_t ap[] = { 0xA1, 0x07, 0x0C, 0x99, 0x33, 0xC6 }; memcpy(ad.path, ap, 6); f.adverts.push_back(ad);
  memcpy(ad.key, f.list[0].key, 6); ad.pathLen = 0x40; ad.ms = f.t - 240000; f.adverts.push_back(ad);

  auto &st = f.store;
  st.add(true, pub, in(f, "Jonas mobile: Good morning everyone", 93000, -101, 12, { 0x33, 0xC6 }), true);
  st.add(true, pub, in(f, "Marta: Morning! Is the repeater on the hill back up?", 80000, -97, 22, { 0x33, 0xC6, 0xA1, 0x07 }), true);
  st.add(true, pub, in(f, "Marta: I can hear it again since noon", 7900, -97, 22, { 0x33, 0xC6 }), true);
  st.add(true, pub, out(f, "Yes, two bars here. Testing from the balcony", 7600, 11), true);
  { uint8_t r1[] = { 0x33, 0xC6 }, r2[] = { 0xA1, 0x07 }, r3[] = { 0x5C, 0x01 }; st.repeated(true, pub, 11, r1, 2); st.repeated(true, pub, 11, r2, 2); st.repeated(true, pub, 11, r3, 2); }
  st.add(true, pub, in(f, "Jonas mobile: @[Cardputer] loud and clear 👍", 400, -88, 30, { 0x33, 0xC6 }), false, true);
  st.add(true, hik, in(f, "Ola: Saturday 9:00 at the parking lot? Bring warm clothes, the wind up there is strong 🥶", 5000, -110, -20, { 0x33, 0xC6 }), false);
  st.add(true, hik, in(f, "Peter: 👍", 4900, -110, -20, { 0x33, 0xC6 }), false);
  const uint8_t *marta = f.list[2].key, *jonas = f.list[3].key;
  st.add(false, marta, in(f, "Are you home?", 90000, -95, 25, { 0x33, 0xC6 }), true);
  st.add(false, marta, out(f, "In half an hour", 89000, 21), true); st.delivered(marta, 21, 2300);
  st.add(false, marta, in(f, "Zażółć gęślą jaźń. Weź proszę klucze i latarkę, bo na górze nie ma światła, a ścieżka jest śliska po deszczu.", 1200, -96, 20, { 0x33, 0xC6 }), true);
  st.add(false, marta, out(f, "OK, see you there", 1100, 22), true); st.delivered(marta, 22, 6100);
  st.add(false, jonas, out(f, "Did you get the antenna?", 172000, 31), true); st.failed(jonas, 31);

  packet(f, 1790000, radio::T_ADVERT, 0, { 0xE0, 0x12, 0x33, 1, 2, 3 }, -121, -36);
  for (int i = 29; i > 1; i--) {
    if (i == 8) packet(f, 500000, radio::T_ADVERT, 3, { 0x5C, 0x01 }, -116, -20);
    for (int k = 0; k < (i * 7 + 3) % 6; k++) packet(f, i * 60000 - k, radio::T_GROUP, 1, { 0x33, 0xC6 }, -97 - k, 20 - i);
  }
  packet(f, 60000, radio::T_TEXT, 2, { 0xA1, 0x07 }, -104, 6);
  packet(f, 41000, radio::T_ACK, 1, {}, -99, 14, false);
  packet(f, 22000, radio::T_GROUP, 0, {}, -90, 28);
  packet(f, 9000, radio::T_ADVERT, 0, { 0x51, 0xB2, 0x03, f.list[2].key[3], f.list[2].key[4], f.list[2].key[5] }, -71, 48);
  packet(f, 3000, radio::T_GROUP, 4, { 0x33, 0xC6 }, -95, 22);
  { uint8_t k[6]; memcpy(k, f.list[0].key, 6); auto s = f.table.find(k, 2); if (s) { s->answered = true; s->back4 = 13; } }
}

} // namespace demo
