#include <algorithm>
// Tests of the hardware-independent logic: c++ -std=c++17 -Ivariants/cardputer_adv test/host/core_test.cpp && ./a.out
#include "core/chatlog.h"
#include "core/chatstore.h"
#include "core/geo.h"
#include "core/heard.h"
#include "core/outbox.h"
#include "core/presets.h"
#include "core/radiolog.h"
#include "core/netclock.h"
#include "core/text_util.h"
#include "core/textbox.h"

#include <map>
#include <string>
#include <vector>

static int bad = 0, done = 0;
#define CHECK(x) do { done++; if (!(x)) { bad++; printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
static void same(const std::string &got, const std::string &want, int line) {
  done++;
  if (got != want) { bad++; printf("FAILED line %d: got '%s', want '%s'\n", line, got.c_str(), want.c_str()); }
}
#define SAME(a, b) same(a, b, __LINE__)

struct Sink {
  std::vector<chat::Message> v;
  chat::Message *add() { v.emplace_back(); v.back().clear(); return &v.back(); }
  void seen() {}
  void settled(uint16_t) {}
  chat::Message *byId(uint16_t id) { for (auto &m : v) if (m.id == id) return &m; return nullptr; }
};

static void testText() {
  char b[64];
  text::copy(b, 6, "zażółć"); SAME(b, "zaż"); // never cuts a letter in half
  text::copy(b, 5, "zażółć"); SAME(b, "zaż");
  strcpy(b, "aż"); text::dropLast(b); SAME(b, "a"); text::dropLast(b); SAME(b, ""); text::dropLast(b); SAME(b, "");
  text::drawable(b, sizeof b, "Cześć ✔ ok"); SAME(b, "Czesc ✓ ok");
  text::drawable(b, sizeof b, "ąćęłńśźż ĄĆĘŁŃŚŹŻ"); SAME(b, "acelnszz ACELNSZZ"); // the fonts have no Polish letters
  text::drawable(b, sizeof b, "Şıřžűő ó Ж"); SAME(b, "Sirzuo ó □");
  text::drawable(b, sizeof b, "Ж∑ x"); SAME(b, "□ x");
  text::drawable(b, sizeof b, "bad \xC5"); CHECK(strlen(b) >= 4);
  text::mentionsPlain(b, sizeof b, "@[Ola K] hi @x [y] @[z"); SAME(b, "@Ola K hi @x [y] @[z");
  text::mentionsPlain(b, 9, "@[Ola] żółw"); CHECK(!(b[7] & 0x80) || strlen(b) == 8);
  text::age(b, sizeof b, 59); SAME(b, "59s");
  text::age(b, sizeof b, 3600); SAME(b, "1h");
  text::age(b, sizeof b, 200000); SAME(b, "2d");
  const uint32_t t = 1798380300; // Sun 2026-12-27 14:05 UTC
  text::when(b, sizeof b, t, t + 60, 0); SAME(b, "14:05");
  text::when(b, sizeof b, t, t + 60, 1); SAME(b, "15:05");
  text::when(b, sizeof b, t, t + 86400, 0); SAME(b, "Sun 14:05");
  text::when(b, sizeof b, t, t + 86400 * 30, 0); SAME(b, "27.12");
  text::when(b, sizeof b, 1000, t, 0); SAME(b, "");
  SAME(text::splitSender("Ala: hej: x", b, sizeof b), "hej: x"); SAME(b, "Ala");
  SAME(text::splitSender("no sender", b, sizeof b), "no sender"); SAME(b, "");
  CHECK(text::mentions("hi @[Ala Ma] ok", "Ala Ma"));
  CHECK(text::mentions("@Ala, hi", "Ala"));
  CHECK(!text::mentions("@Alan hi", "Ala"));
  CHECK(!text::mentions("Ala hi", "Ala"));
  uint8_t h[4];
  CHECK(text::unhex(h, 4, "0aFF") == 2 && h[0] == 10 && h[1] == 255);
  CHECK(text::unhex(h, 4, "0g") == -1 && text::unhex(h, 1, "0000") == -1 && text::unhex(h, 4, "abc") == -1);
}

static void testHeard() {
  using namespace radio;
  uint8_t path[] = { 0x11, 0x22, 0x33, 0x44 }, pay[40];
  for (int i = 0; i < 40; i++) pay[i] = i + 1;
  Origin o = originOf(true, T_ADVERT, 2, path, pay, 40);               // two hops of one byte
  CHECK(o.len == 1 && o.key[0] == 0x22 && o.relay);
  o = originOf(true, T_ADVERT, 0x40 | 2, path, pay, 40);               // two hops of two bytes
  CHECK(o.len == 2 && o.key[0] == 0x33 && o.key[1] == 0x44);
  o = originOf(true, T_ADVERT, 0, path, pay, 40); CHECK(o.len == 6 && o.key[0] == 1 && !o.relay);
  o = originOf(false, T_TRACE, 2, path, pay, 40); CHECK(!o.len);        // levels, not stations
  o = originOf(false, T_TEXT, 2, path, pay, 40); CHECK(!o.len);         // direct: relay unknown
  o = originOf(true, T_GROUP, 0, path, pay, 40); CHECK(!o.len);         // a channel message does not say who sent it
  CHECK(bars(10, 8) == 4 && bars(-10, 8) >= 0 && bars(-20, 8) == 0 && bars(-10, 8) == 1);

  HeardTable t;
  Origin a; a.len = 1; a.key[0] = 0xAB; a.relay = true;
  t.note(a, -90, 20, 1000);
  Origin full; full.len = 6; memcpy(full.key, "\xAB\xCD\x01\x02\x03\x04", 6);
  Station *s = t.note(full, -80, 24, 2000);
  CHECK(s && s->len == 6 && s->count == 2 && s->relay && s->best == -80); // the short entry grew into the full one
  Origin other; other.len = 6; memcpy(other.key, "\xAB\xCE\x01\x02\x03\x04", 6);
  t.note(other, -70, 0, 3000);
  uint8_t idx[HeardTable::MAX];
  CHECK(t.sorted(idx) == 2 && t.at(idx[0]).key[1] == 0xCE);
  t.note(a, -60, 0, 4000);                                              // AB now fits both: kept separate
  CHECK(t.sorted(idx) == 3);
  CHECK(t.within(4000, 1500) == 2);
  for (int i = 0; i < 100; i++) { Origin x; x.len = 6; x.key[0] = 1; x.key[5] = i; t.note(x, -100, 0, 5000 + i); }
  CHECK(t.sorted(idx) == HeardTable::MAX && t.at(idx[0]).key[5] == 99 && t.at(idx[31]).key[5] == 68);

  HeardTable w;                                                         // the clock wraps after 49 days
  w.note(full, -80, 0, 0xFFFFFF00u); w.note(other, -80, 0, 5);
  CHECK(w.sorted(idx) == 2 && w.at(idx[0]).key[1] == 0xCE && w.within(10, 1000) == 2);

  Feed f;
  PacketNote p{}; p.ms = 0; f.add(p); p.ms = 61000; f.add(p); f.add(p);
  CHECK(f.count() == 2 + 1 && f.inMinute(0) == 2 && f.inMinute(1) == 1 && f.lastHalfHour() == 3);
  p.ms = 61000 + 29 * 60000; f.add(p); CHECK(f.lastHalfHour() == 3);     // the first minute is out
  p.ms += 40 * 60000; f.add(p); CHECK(f.lastHalfHour() == 1);
}

static void testLog() {
  Sink s;
  chat::Reader<Sink> r(s);
  const char *old = "<< Ala: hej\n>> czesc\n\n"; // written by the original firmware
  r.feed(old, strlen(old));
  CHECK(s.v.size() == 2 && !s.v[0].out && s.v[1].out && s.v[0].time == 0 && s.v[1].state == chat::State::None);
  SAME(s.v[0].text, "Ala: hej");

  chat::Message m; m.clear();
  strcpy(m.text, "Test\nline"); m.time = 1798380300; m.id = 7; m.out = true;
  char b[320];
  int n = chat::format(b, sizeof b, m);
  r.feed(b, n);
  const char *ev = "=7,R,33C6\n=7,R,33C6\n=7,R,A1\n=7,D,42\n=7,F\n=99,D,1\n";
  r.feed(ev, strlen(ev));
  CHECK(s.v.size() == 3);
  auto &g = s.v[2];
  SAME(g.text, "Test line");
  CHECK(g.id == 7 && g.time == 1798380300 && g.hops == 2 && g.state == chat::State::Delivered && g.rtt == 42);
  CHECK(g.via[0] == 0x33 && g.via[1] == 0xC6 && g.via[3] == 0xA1);

  chat::Message in; in.clear();
  strcpy(in.text, "Ola: jest"); in.time = 5; in.id = 8; in.snr4 = -30; in.rssi = -112; in.hashSize = 2; in.hops = 2;
  memcpy(in.via, "\x33\xC6\x11\x0C", 4);
  n = chat::format(b, sizeof b, in);
  for (int i = 0; i < n; i++) r.feed(b + i, 1); // any split of the file works
  auto &q = s.v[3];
  CHECK(!q.out && q.snr4 == -30 && q.rssi == -112 && q.hashSize == 2 && q.hops == 2 && !memcmp(q.via, "\x33\xC6\x11\x0C", 4));

  Sink s2; chat::Reader<Sink> r2(s2);
  r2.skipPartial();
  const char *mid = "of a line\n<< whole\n#broken\n<< after broken\n<<nospace\n";
  r2.feed(mid, strlen(mid));
  CHECK(s2.v.size() == 2); SAME(s2.v[0].text, "whole"); CHECK(s2.v[1].id == 0);

  std::string big(1000, 'x'); big = "<< " + big + "\n<< next\n";
  r2.feed(big.data(), big.size());
  CHECK(s2.v.size() == 4 && strlen(s2.v[2].text) == chat::TEXT_MAX - 1); SAME(s2.v[3].text, "next");
}

/** A route longer than what is kept of it must not come back as stations that do not exist. */
static void testLongRoute() {
  char b[320];
  for (int size = 1; size <= 4; size++) {
    Sink s; chat::Reader<Sink> r(s);
    chat::Message m; m.clear();
    strcpy(m.text, "far"); m.time = 5; m.id = 8; m.hashSize = size; m.hops = 25;
    for (int i = 0; i < chat::VIA_MAX; i++) m.via[i] = i + 1;
    r.feed(b, chat::format(b, sizeof b, m));
    int kept = chat::VIA_MAX / size * size;
    CHECK(s.v.size() == 1 && s.v[0].hops == 25 && s.v[0].hashSize == size && !memcmp(s.v[0].via, m.via, kept));
  }
  Sink s; chat::Reader<Sink> r(s);
  const char *old = "#5,8,0,-90,3,9,-\n<< far\n#5,8,0,-90,2,0,-\n<< near\n"; // before that nothing was kept of such a route
  r.feed(old, strlen(old));
  CHECK(s.v.size() == 2 && s.v[0].hops == 9 && !s.v[0].hashSize && s.v[1].hashSize == 2 && !s.v[1].hops);
}

static void testRest() {
  CHECK(fabs(geo::km(52.2297, 21.0122, 50.0647, 19.9450) - 252) < 3); // Warsaw to Krakow
  SAME(geo::compass(geo::bearing(52.2297, 21.0122, 50.0647, 19.9450)), "S");
  SAME(geo::compass(359), "N");
  char b[16]; geo::distance(b, sizeof b, 0.42); SAME(b, "420 m"); geo::distance(b, sizeof b, 9.96); SAME(b, "10.0 km");
  CHECK(!geo::valid(0, 0) && geo::valid(50, 20));
  int i = radio::presetOf(869.618f, 62.5f, 8, 8);
  CHECK(i >= 0); SAME(radio::PRESETS[i].name, "EU/UK (Narrow)");
  CHECK(radio::presetOf(869.0f, 62.5f, 8, 8) == -1);
  for (int k = 0; k < radio::PRESET_COUNT; k++) CHECK(radio::PRESETS[k].freq > 860 && radio::PRESETS[k].freq < 930);
}

struct MemFiles : chat::Files {
  std::map<std::string, std::string> f;
  int32_t size(const char *p) override { return f.count(p) ? (int32_t)f[p].size() : -1; }
  int read(const char *p, uint32_t at, void *d, size_t n) override {
    auto &s = f[p]; if (at >= s.size()) return 0;
    n = std::min(n, s.size() - at); memcpy(d, s.data() + at, n); return (int)n;
  }
  bool append(const char *p, const void *s, size_t n) override { f[p].append((const char *)s, n); return true; }
  bool remove(const char *p) override { return f.erase(p); }
  void list(const char *dir, void (*each)(void *, const char *), void *arg) override {
    std::string d = std::string(dir) + "/";
    for (auto &x : f) if (!x.first.compare(0, d.size(), d)) each(arg, x.first.c_str());
  }
};
static chat::Message text_(const char *t, bool out, uint16_t id, uint32_t time) {
  chat::Message m; m.clear(); text::copy(m.text, sizeof m.text, t); m.out = out; m.id = id; m.time = time; m.state = out ? chat::State::Sent : chat::State::None; return m;
}

static void testStore() {
  using namespace chat;
  MemFiles fs;
  uint8_t A[32], B[32];
  for (int i = 0; i < 32; i++) { A[i] = i; B[i] = 200 - i; }
  static Store s(fs, "/c", "/d");
  s.begin();
  s.add(true, A, text_("Ala: hej", false, 1, 1000), false);
  s.add(true, A, text_("Ala: @[me] x", false, 1, 1001), false, true);
  s.add(false, B, text_("yo", true, 77, 1002), false);
  CHECK(s.unreadChats() == 1 && s.unreadMessages() == 2 && s.find(true, A)->mention);
  CHECK(fs.f.count("/c/000102030405060708090a0b0c0d0e0f") == 1); // same names as the original firmware
  s.open(false, B);
  s.sending(B, 77, 2);
  CHECK(s.msg(0).state == State::Sending && s.msg(0).attempt == 2 && s.find(false, B)->state == State::Sending);
  uint8_t h[] = { 0x33, 0xC6 };
  s.repeated(false, B, 77, h, 2);
  CHECK(s.msg(0).state == State::Sending && s.msg(0).hops == 1 && s.find(false, B)->repeats == 1);
  s.failed(B, 77); CHECK(s.msg(0).state == State::Failed);
  s.delivered(B, 77, 4210); CHECK(s.msg(0).state == State::Delivered && s.msg(0).rtt == 42 && s.find(false, B)->state == State::Delivered);

  { // after a restart everything is as before
    static Store r(fs, "/c", "/d");
    r.begin();
    CHECK(r.unreadMessages() == 2 && r.find(false, B)->state == State::Delivered && r.find(false, B)->time == 1002);
    SAME(r.find(true, A)->preview, "Ala: @[me] x");
    r.markRead(true, A);
    CHECK(!r.unreadChats());
    r.open(false, B);
    CHECK(r.count() == 1 && r.msg(0).state == State::Delivered && r.msg(0).hops == 1);
  }
  { static Store r(fs, "/c", "/d"); r.begin(); CHECK(!r.unreadChats()); }

  // a long conversation, read page by page in both directions
  uint8_t C[32] = { 9 };
  for (int i = 0; i < 500; i++) { char t[60]; snprintf(t, sizeof t, "message number %d with some words", i); s.add(true, C, text_(t, i % 7 == 0, i + 1, 5000 + i), true); }
  s.open(true, C);
  CHECK(s.count() == Store::WINDOW && s.older() && !s.newer());
  SAME(s.msg(29).text, "message number 499 with some words");
  int first = 470, guard = 0;
  while (s.older() && guard++ < 100) {
    char want[60]; snprintf(want, sizeof want, "message number %d with some words", first);
    int i = s.loadOlder();
    CHECK(i > 0); if (i < 0) break;
    SAME(s.msg(i).text, want);
    first -= i;
  }
  CHECK(first == 0 && guard < 100); SAME(s.msg(0).text, "message number 0 with some words");
  guard = 0;
  while (s.newer() && guard++ < 100) {
    std::string last = s.msg(s.count() - 1).text;
    int i = s.loadNewer();
    CHECK(i >= 0 && last == s.msg(i < 0 ? 0 : i).text); if (i < 0) break;
  }
  CHECK(guard < 100 && !s.newer()); SAME(s.msg(s.count() - 1).text, "message number 499 with some words");
  s.loadOlder(); CHECK(s.newer());
  { std::string top = s.msg(0).text; int n = s.count();                      // whoever reads old messages is not thrown to the end
    s.add(true, C, text_("fresh", false, 1, 9000), true);
    CHECK(s.newer() && s.count() == n && top == s.msg(0).text); }
  s.latest(); CHECK(!s.newer()); SAME(s.msg(s.count() - 1).text, "fresh");
  { uint32_t d = s.dropped; s.add(true, C, text_("fresher", false, 1, 9001), true); CHECK(s.dropped == d + 1); SAME(s.msg(s.count() - 1).text, "fresher"); }

  // the same history read by the web page, the open conversation stays as it is
  { static chat::Excerpt e; std::string top = s.msg(0).text; uint32_t before = 0, last = 0xFFFFFFFF; int total = 0, pages = 0;
    do {
      s.read(true, C, before, e);
      CHECK(e.count() > 0); if (!e.count()) break;
      if (!before) SAME(e.msg(e.count() - 1).text, "fresher");
      CHECK(e.at(e.count() - 1) < last);
      for (int i = 1; i < e.count(); i++) CHECK(e.at(i) > e.at(i - 1));
      last = before = e.at(0); total += e.count();
    } while (e.older && ++pages < 100);
    SAME(e.msg(0).text, "message number 0 with some words");
    CHECK(total == 502 && pages < 100 && top == s.msg(0).text && !e.older);
    uint8_t none[16] = { 0x77 }; s.read(true, none, 0, e); CHECK(!e.count() && !e.older); }

  // files of the original firmware: no times, nothing unread
  MemFiles old; old.f["/d/" + std::string(64, 'a')] = "<< hej\r\n>> no czesc\r\n"; old.f["/d/readme.txt"] = "x"; old.f["/c/" + std::string(32, 'b')] = "";
  static Store o(old, "/c", "/d"); o.begin();
  uint8_t K[32]; memset(K, 0xAA, 32);
  CHECK(!o.unreadChats() && o.find(false, K) && !o.find(true, K)); SAME(o.find(false, K)->preview, "no czesc");
  for (int i = 0; i < Store::CHATS + 5; i++) { uint8_t k[32] = { 1, (uint8_t)i }; o.add(false, k, text_("x", false, 1, 100 + i), false); }
  uint8_t k[32] = { 1, 0 }; CHECK(!o.find(false, k) && !o.find(false, K)); k[1] = Store::CHATS + 4; CHECK(o.find(false, k));
}

/** What was still on its way when the device went off will never be tried again. */
static void testInterrupted() {
  using namespace chat;
  MemFiles fs;
  uint8_t A[32] = { 1 }, B[32] = { 2 }, C[32] = { 3 };
  static Store s(fs, "/c", "/d");
  s.add(false, A, text_("one", true, 11, 1000), true);
  s.add(false, A, text_("two", true, 12, 1001), true);
  s.add(false, A, text_("three", true, 13, 1002), true);
  s.delivered(A, 12, 500); // the answers come in any order
  uint8_t h[] = { 0x33, 0xC6 };
  s.repeated(false, A, 13, h, 2);
  s.add(false, B, text_("done", true, 14, 1003), true); s.delivered(B, 14, 500);
  s.add(false, B, text_("ok", false, 1, 1004), true);
  s.add(true, C, text_("to all", true, 15, 1005), true); // nobody confirms these
  auto check = [&](Store &r) {
    r.begin();
    CHECK(r.find(false, A)->state == State::Failed && r.find(true, C)->state == State::Sent && r.find(false, B)->state == State::None);
    r.open(false, A);
    CHECK(r.count() == 3 && r.msg(0).state == State::Failed && r.msg(1).state == State::Delivered && r.msg(2).state == State::Failed && r.msg(2).hops == 1);
    r.open(true, C); CHECK(r.msg(0).state == State::Sent);
  };
  { static Store r(fs, "/c", "/d"); check(r); }
  auto after = fs.f;
  { static Store r(fs, "/c", "/d"); check(r); CHECK(fs.f == after); } // written down once
}

struct Net : OutboxHost {
  bool route = true, up = true; uint32_t code = 100, wait = 3000; int sent = 0; std::vector<chat::State> log; uint32_t rtt = 0;
  bool transmit(const Outgoing &, uint32_t &a, uint32_t &w) override { if (!up) return false; sent++; a = code++; w = wait; return true; }
  bool hasRoute(const uint8_t *) override { return route; }
  void forgetRoute(const uint8_t *) override { route = false; }
  void outboxChanged(const Outgoing &, chat::State s, uint32_t r) override { log.push_back(s); rtt = r; }
};
static void testEmoji() {
  auto shown = [](const char *s) { // pictures as {code}, so a wrong one is easy to see
    char b[200], again[200];
    text::drawable(b, sizeof b, s);
    text::drawable(again, sizeof again, b);
    SAME(again, b); // some texts go through it twice
    std::string r;
    for (const char *p = b; *p;) {
      size_t l = text::charLen(p);
      int at = text::pictureAt(p, l);
      if (at < 0) r.append(p, l);
      else for (uint32_t u = 0x20; u < 0x210000; u++) if (emoji::find(u) == at) { char t[12]; snprintf(t, sizeof t, "{%X}", (unsigned)u); r += t; break; }
      p += l;
    }
    return r;
  };
  SAME(shown("hi 😀"), "hi {1F600}");
  SAME(shown("👋🏻 ok"), "{1F44B} ok");          // the colour of the skin
  SAME(shown("❤️☀️"), "{2764}{2600}");           // followed by an invisible sign
  SAME(shown("👩‍💻!"), "{1F469}!");               // a person and a computer in one
  SAME(shown("🏴‍☠️ 🏳️‍🌈"), "{1F3F4} {1F3F3}");
  SAME(shown("1️⃣ #️⃣"), "1 #");
  char pl[16]; snprintf(pl, sizeof pl, "{%X}", 0x200000 | ('P' - 'A') << 5 | ('L' - 'A'));
  SAME(shown("🇵🇱x"), std::string(pl) + "x");
  SAME(shown("🇯🇵"), "JP");                      // no picture: its letters
  SAME(shown("🇵"), "P");
  SAME(shown("a🪿b"), "ab");                     // no picture: left out
  SAME(shown("🪿"), "□");                        // but a message never looks empty
  SAME(shown("🪿 🪿"), "□");
  SAME(shown("☕ Привет"), "{2615} □");
  SAME(shown("\xF0\x9F"), "□");                  // cut in the middle
  SAME(shown("‍"), ""); SAME(shown(""), "");
  char small[6]; text::drawable(small, sizeof small, "ab😀😀"); CHECK(strlen(small) == 5); // whole characters only
  for (int i = 2; i < 6; i++) { char s[6]; text::drawable(s, i, "🪿😀"); CHECK(strlen(s) < (size_t)i); }
  CHECK(emoji::find(0) < 0 && emoji::find('A') < 0 && emoji::find(0xFFFFFFFF) < 0);
}

static void testOutbox() {
  uint8_t k[32] = { 1 };
  { Net n; Outbox o(n); CHECK(o.send(k, 5, 1, "hi", 0) && o.busy() && o.find(5)->total == 6);
    o.loop(7000); CHECK(n.sent == 1); o.loop(8000); CHECK(n.sent == 2);
    CHECK(!o.ack(999, 8100) && o.ack(100, 9000) && !o.busy() && n.rtt == 9000);  // the answer to the first attempt counts
    CHECK(!o.ack(101, 9100)); o.loop(60000); CHECK(n.sent == 2); }
  { Net n; Outbox o(n); o.send(k, 5, 1, "hi", 0);
    for (uint32_t t = 0; t < 120000; t += 100) o.loop(t);
    CHECK(n.sent == 6 && !n.route && !o.busy() && n.log.back() == chat::State::Failed);
    CHECK(o.ack(105, 130000) && n.log.back() == chat::State::Delivered); }          // late is better than never
  { Net n; n.wait = 20000; Outbox o(n); o.send(k, 5, 1, "hi", 0); o.loop(20000); CHECK(n.sent == 1); o.loop(21500); CHECK(n.sent == 2); } // long routes get more time
  { Net n; Outbox o(n); uint8_t other[32] = { 0xEE }; o.send(k, 1, 1, "x", 0); o.send(other, 2, 1, "y", 0); o.drop(k); CHECK(!o.find(1) && o.find(2)); } // only one conversation goes
  { Net n; Outbox o(n); for (int i = 0; i < 4; i++) CHECK(o.send(k, i + 1, 1, "x", i)); CHECK(!o.send(k, 9, 1, "x", 9)); CHECK(o.cancel(k, 10) && !o.busy() && !o.cancel(k, 10) && o.send(k, 9, 1, "x", 11)); }
  { Net n; Outbox o(n); uint8_t other[32] = { 0xEE }; o.send(k, 1, 1, "x", 0); o.send(other, 2, 1, "y", 0); CHECK(o.cancel(k, 5) && !o.find(1) && o.find(2) && n.log.back() == chat::State::Failed); o.loop(20000); CHECK(n.sent == 3); } // the others go on
  { Net n; n.up = false; Outbox o(n); CHECK(!o.send(k, 1, 1, "x", 0) && !o.busy()); }
  { Net n; Outbox o(n); o.send(k, 5, 1, "hi", 0xFFFFFF00u); o.loop(100); CHECK(n.sent == 1); o.loop(8000); CHECK(n.sent == 2); } // clock wrap
}

static void testBox() {
  TextBox t; t.limit(6);
  CHECK(t.insert("za") && t.insert("ż") && t.insert("ó") && !t.insert("x"));
  t.left(); t.left(); t.backspace(); SAME(t.c_str(), "zżó"); CHECK(t.caret() == 1);
  t.insert("b"); SAME(t.c_str(), "zbżó"); t.right(); t.backspace(); SAME(t.c_str(), "zbó");
  t.end(); t.backspace(); SAME(t.c_str(), "zb"); t.home(); CHECK(!t.backspace());
  t.set("żółty"); SAME(t.c_str(), "żół");
}

static void testClock() {
  const uint32_t T = 1798396740, DAY = 86400, WRONG = 2100848700; // 27.12.2026 18:39, and a clock in July 2036
  { NetClock n; for (uint32_t t : { T - 7700, T - 7000, T - 840, 1718308320u, T - 360, T + DAY + 14000, T - 300, T - 60, T, T - 5 }) n.saved(t);
    CHECK(n.start(WRONG) == T);                 // stations agree on today, one is a day ahead and one never had the time
    CHECK(n.start(T + 600) == T + 600);         // a sensible clock stays
    CHECK(n.start(T + 40 * DAY) == T + 40 * DAY);
    CHECK(n.start(1715770351) == T); }          // never set
  { NetClock n; n.saved(T); n.saved(T - 5); CHECK(n.start(WRONG) == WRONG); } // two are not enough
  { NetClock n; for (int i = 0; i < 100; i++) n.saved(T - i * 60); CHECK(n.start(WRONG) == T); }
  { NetClock n; CHECK(n.start(WRONG) == WRONG && !n.sure); }
  uint8_t a[6] = { 1 }, b[6] = { 2 }, c[6] = { 3 }, d[6] = { 4 };
  { NetClock n;                                 // running for 100, 160 and 400 seconds
    CHECK(!n.heard(a, T, WRONG, 100) && !n.heard(a, T + 30, WRONG + 30, 130) && !n.heard(b, T + 60, WRONG + 60, 160)); // twice the same station
    CHECK(!n.heard(c, T - 9000, WRONG + 90, 190));                          // disagrees
    uint32_t t = n.heard(d, T + 320, WRONG + 300, 400); CHECK(t >= T + 290 && t <= T + 330);
    CHECK(!n.heard(d, T + 420, t + 100, 500)); }                            // right already
  { NetClock n; CHECK(!n.heard(a, 1718308320, T, 1) && !n.heard(b, 1718308321, T, 2) && !n.heard(c, 1718308322, T, 3)); } // clocks nobody set
  { char t[16]; text::when(t, sizeof t, WRONG, T, 1); SAME(t, ""); CHECK(!text::known(WRONG, T) && text::known(T + 60, T) && !text::known(0, T)); }
}

struct LogFiles : chat::Files { // a card that can be pulled out
  std::map<std::string, std::string> f;
  bool out = false;
  int tries = 0;
  int32_t size(const char *p) override { return !out && f.count(p) ? (int32_t)f[p].size() : -1; }
  int read(const char *, uint32_t, void *, size_t) override { return 0; }
  bool append(const char *p, const void *s, size_t n) override { tries++; if (!out) f[p].append((const char *)s, n); return !out; }
  bool remove(const char *) override { return false; }
  void list(const char *, void (*)(void *, const char *), void *) override {}
};
static int commas(const std::string &s) { return (int)std::count(s.begin(), s.end(), ','); }

static void testRadioLog() {
  LogFiles c;
  RadioLog l(c, "/log");
  radio::PacketNote p{};
  p.rssi = -112; p.snr4 = -37; p.type = radio::T_ADVERT; p.hops = 2; p.len = 120; p.flood = true;
  p.from.key[0] = 0xAB; p.from.key[1] = 0x0C; p.from.len = 2; p.from.relay = true;
  const uint32_t T0 = 1798588799; // 29 December 2026, 23:59:59 UTC
  l.loop(T0, true, 100000); l.received(p); l.flush();
  CHECK(c.f.empty()); // switched off
  l.on = true;
  l.note("start", "Plus 869.618 MHz"); l.received(p); l.sent(radio::T_GROUP, 0, 40, true, true); l.sent(radio::T_GROUP, 0, 40, true, false); l.damaged(7);
  uint8_t key[6] = { 1, 2, 3, 4, 5, 6 };
  l.repeated(key, 2); l.hearsUs(key, -10); l.status(-104, 71, true, 52.1, 21.25, 9, 3, 7, "ram 27 KB"); l.status(-104, 71, false, 52.1, 21.25, 9, 3, 7);
  l.loop(T0, true, 100500); CHECK(c.tries == 2); // the first lines at once, with the heading
  l.received(p); l.loop(T0, true, 130000); CHECK(c.tries == 2); // then together, once a minute
  l.loop(T0 + 1, true, 131000); // midnight: they still belong to the day before
  std::string day = c.f["/log/2026-12-29.csv"];
  CHECK(c.f.size() == 1 && day.find(RadioLog::HEADER) == 0 && day.rfind(RadioLog::HEADER) == 0);
  int lines = 0;
  for (size_t at = 0, e; (e = day.find('\n', at)) != std::string::npos; at = e + 1, lines++) CHECK(commas(day.substr(at, e - at)) == 16);
  CHECK(lines == 11 && day.back() == '\n');
  CHECK(day.find("2026-12-29T23:59:59Z,100,rx,Advert,-112,-9.25,2,120,ab0c,,,,,,,,flood\n") != std::string::npos || day.find("2026-12-29T23:59:59Z,100,rx,Advert,-112,-9.25,2,120,AB0C,,,,,,,,flood\n") != std::string::npos);
  CHECK(day.find(",status,,,,,,,-104,71,52.10000,21.25000,9,3,7,ram 27 KB\n") != std::string::npos && day.find(",status,,,,,,,-104,71,,,9,3,7,\n") != std::string::npos); // no old position
  CHECK(day.find(",tx-failed,") != std::string::npos && day.find(",hears,,,-2.50,,,010203040506,") != std::string::npos);
  l.received(p); l.flush(); CHECK(c.f.count("/log/2026-12-30.csv"));
  // the clock is not set: no made-up date
  LogFiles n; RadioLog m(n, "/log"); m.on = true;
  m.loop(T0, false, 5000); m.received(p); m.loop(T0, true, 6000);
  CHECK(n.f.size() == 1 && n.f["/log/no-clock.csv"].find("\n,5,rx,") != std::string::npos);
  // the card is out: does not try at every packet, and goes on when it is back
  n.out = true; n.tries = 0;
  for (int i = 0; i < 500; i++) { m.loop(T0, true, 70000 + i * 10); m.received(p); }
  CHECK(n.tries <= 2);
  n.out = false; m.loop(T0, true, 200000); CHECK(n.f["/log/2026-12-29.csv"].size() > 500);
  // a day has a limit
  n.f["/log/2026-12-29.csv"].resize(RadioLog::FULL); m.received(p); m.flush(); CHECK(n.f["/log/2026-12-29.csv"].size() == (size_t)RadioLog::FULL);
  CHECK(RadioLog::isName("2026-12-29.csv") && RadioLog::isName("no-clock.csv"));
  for (const char *s : { "", ".csv", "../ui.txt", "../a.csv", "a/b.csv", "2026-12-29.csv.txt", "UI.csv" }) CHECK(!RadioLog::isName(s));
}

int main() {
  testClock(); testText(); testEmoji(); testHeard(); testLog(); testLongRoute(); testRest(); testStore(); testInterrupted(); testOutbox(); testBox(); testRadioLog();
  printf("%d checks, %d failed\n", done, bad);
  return bad ? 1 : 0;
}
