#pragma once
// A made-up mesh for trying the screens on a computer. All names, keys and places are invented.
#include "ui/App.h"

#include <map>
#include <string>
#include <vector>

struct MemFiles : chat::Files {
  std::map<std::string, std::string> f;
  int32_t size(const char *p) override { return f.count(p) ? (int32_t)f[p].size() : -1; }
  int read(const char *p, uint32_t at, void *d, size_t n) override {
    auto &s = f[p];
    if (at >= s.size()) return 0;
    n = std::min(n, s.size() - at);
    memcpy(d, s.data() + at, n);
    return (int)n;
  }
  bool append(const char *p, const void *s, size_t n) override { f[p].append((const char *)s, n); return true; }
  bool remove(const char *p) override { return f.erase(p); }
  void list(const char *dir, void (*each)(void *, const char *), void *arg) override {
    std::string d = std::string(dir) + "/";
    for (auto &x : f) if (!x.first.compare(0, d.size(), d)) each(arg, x.first.c_str());
  }
};

struct Fake : Backend {
  static constexpr uint32_t T0 = 1798380300; // Sunday, 27 December 2026, 14:05 UTC
  uint32_t t = 7500000;                      // running for 2 h 5 min
  MemFiles files;
  chat::Store store{ files, "/c", "/d" };
  radio::HeardTable table;
  radio::Feed packets;
  std::vector<Contact> list;
  std::vector<Channel> chans;
  std::vector<Advert> adverts;
  std::vector<std::string> log;
  std::string mutes;
  Settings set{};
  Status stat{};
  Trace tr;
  std::vector<Network> nets;
  bool searching = false;
  Wifi wlan = Wifi::Idle;
  uint16_t busyId = 0;
  int slots = 40;

  Fake() {
    strcpy(set.name, "Cardputer");
    set.freq = 869.618f; set.bw = 62.5f; set.sf = 8; set.cr = 8; set.power = 22; set.hashSize = 2; set.tz = 1;
    set.brightness = 6; set.screenOff = 30; set.volume = 5; set.wake = set.gps = set.autoAdd = true;
    strcpy(set.webKey, "k7mw-2xpt");
    for (int i = 0; i < 32; i++) stat.key[i] = i * 37 + 11;
    stat.clockSure = true; stat.battery = 82; stat.millivolts = 4006; stat.gpsOn = stat.gpsFix = true; stat.satellites = 9; stat.lat = 48.2082; stat.lon = 16.3738;
    stat.pin = 123456; stat.received = 1284; stat.sent = 37; stat.errors = 21; stat.airtimeTx = 42; stat.uptime = 7500; stat.freeRam = 71000; stat.noise = -112;
    strcpy(stat.version, "plus 1.0 (1.18.0)"); strcpy(stat.hotspot, "Cardputer-0B30"); strcpy(stat.webKey, "k7mw-2xpt");
  }
  uint32_t ms() override { return t; }
  uint32_t now() override { return T0 + (t - 7500000) / 1000; }
  void setClock(uint32_t x) override { log.push_back("clock " + std::to_string(x)); }

  void person(const char *name, uint8_t type, std::initializer_list<uint8_t> key, uint8_t pathLen, std::initializer_list<uint8_t> path, uint32_t age, double la = 0, double lo = 0, bool fav = false) {
    Contact c{};
    for (int i = 0; i < 32; i++) c.key[i] = (uint8_t)(i * 31 + list.size() * 7 + 3);
    std::copy(key.begin(), key.end(), c.key);
    text::copy(c.name, sizeof c.name, name);
    c.type = type; c.pathLen = pathLen; c.fav = fav; c.heard = age ? now() - age : 0; c.lat6 = la * 1e6; c.lon6 = lo * 1e6;
    std::copy(path.begin(), path.end(), c.path);
    list.push_back(c);
  }
  int contacts() override { return (int)list.size(); }
  bool contact(int i, Contact &c) override { if (i < 0 || i >= (int)list.size()) return false; c = list[i]; return true; }
  int match(const uint8_t *key, uint8_t len, bool relay, char *name, size_t size, uint8_t *full) override {
    int n = 0;
    for (auto &c : list) if ((!relay || len > 3 || c.type == 2 || c.type == 3) && !memcmp(c.key, key, len)) { if (!n++) { text::copy(name, size, c.name); if (full) memcpy(full, c.key, 32); } }
    return n;
  }
  bool advert(const uint8_t *key, Advert &a) override { for (auto &x : adverts) if (!memcmp(x.key, key, 6)) { a = x; return true; } return false; }
  int channelSlots() override { return slots; }
  bool channel(int i, Channel &c) override { if (i >= (int)chans.size() || !chans[i].name[0]) return false; c = chans[i]; return true; }
  bool muted(const uint8_t *s) override { return mutes == std::string((const char *)s, 16); }
  radio::HeardTable &heard() override { return table; }
  radio::Feed &feed() override { return packets; }
  chat::Store &chats() override { return store; }
  const Trace &trace() override { return tr; }
  chat::Files &logs() override { return files; }
  void status(Status &s) override { s = stat; s.uptime = t / 1000; }
  void settings(Settings &s) override { s = set; }

  bool sendDirect(const uint8_t *key, const char *msg) override {
    log.push_back(std::string("direct ") + msg);
    chat::Message m; m.clear(); text::copy(m.text, sizeof m.text, msg); m.out = true; m.id = busyId = 4000 + (int)log.size(); m.time = now(); m.state = chat::State::Sent;
    store.add(false, key, m, true); store.sending(key, m.id, 1);
    return true;
  }
  bool sendChannel(int slot, const char *msg) override {
    log.push_back(std::string("channel ") + msg);
    chat::Message m; m.clear(); text::copy(m.text, sizeof m.text, msg); m.out = true; m.id = 4000 + (int)log.size(); m.time = now(); m.state = chat::State::Sent;
    store.add(true, chans[slot].secret, m, true);
    return true;
  }
  bool sending(uint16_t id, uint8_t &a, uint8_t &n) override { a = 2; n = 6; return id && id == busyId; }
  bool cancelSending(const uint8_t *key) override { auto c = get(key); log.push_back(std::string("cancel ") + (c ? c->name : "?")); bool any = busyId; busyId = 0; return any; }
  void dropSending(const uint8_t *key) override { auto c = get(key); log.push_back(std::string("drop ") + (c ? c->name : "?")); }
  bool sendAdvert(bool flood) override { log.push_back(flood ? "advert flood" : "advert near"); return true; }
  bool discover() override { log.push_back("discover"); return true; }
  bool startTrace(const uint8_t *key) override { log.push_back("trace"); tr = Trace(); tr.state = 1; memcpy(tr.key, key, 32); return true; }
  bool login(const uint8_t *, const char *p) override { log.push_back(std::string("login ") + p); return true; }
  Contact *get(const uint8_t *key) { for (auto &c : list) if (!memcmp(c.key, key, 32)) return &c; return nullptr; }
  void forgetRoute(const uint8_t *key) override { log.push_back("forget route"); if (auto c = get(key)) c->pathLen = 0xFF; }
  void setFavourite(const uint8_t *key, bool on) override { if (auto c = get(key)) c->fav = on; }
  bool removeContact(const uint8_t *key) override { for (size_t i = 0; i < list.size(); i++) if (!memcmp(list[i].key, key, 32)) { log.push_back("remove " + std::string(list[i].name)); list.erase(list.begin() + i); return true; } return false; }
  bool addChannel(const char *name, const uint8_t secret[16]) override {
    Channel c{}; text::copy(c.name, sizeof c.name, name); memcpy(c.secret, secret, 16);
    for (auto &x : chans) if (!x.name[0]) { x = c; return true; }
    if ((int)chans.size() >= slots) return false;
    chans.push_back(c); log.push_back(std::string("add channel ") + name); return true;
  }
  bool removeChannel(int slot) override { log.push_back("remove channel"); chans[slot].name[0] = 0; return true; }
  void setMuted(const uint8_t *s, bool on) override { mutes = on ? std::string((const char *)s, 16) : ""; }
  void hashtagSecret(const char *name, uint8_t s[16]) override { memset(s, 0, 16); for (int i = 0; name[i]; i++) s[i % 16] = s[i % 16] * 31 + name[i] + 1; if (!*name) memset(s, 0x5A, 16); }
  void apply(const Settings &s, bool save) override { set = s; if (save) log.push_back("save"); }
  bool calibrateBattery(uint16_t mv) override { stat.millivolts = mv; return true; }
  void sound(Sound) override {}
  void restartForWifi() override { log.push_back("restart for wifi"); }
  void findNetworks() override { log.push_back("search"); searching = true; }
  int networks() override { return searching ? -1 : (int)nets.size(); }
  bool network(int i, Network &n) override { if (i < 0 || i >= (int)nets.size()) return false; n = nets[i]; return true; }
  void joinNetwork(const char *n, const char *p) override { log.push_back(std::string("join ") + n + "/" + p); searching = false; wlan = Wifi::Joining; }
  Wifi wifi() override { return wlan; }
  void restart() override { log.push_back("restart"); }
  void powerOff() override { log.push_back("power off"); }
};

/** Presses keys and types text like a person would. */
struct Hands {
  App &a;
  void key(int k, bool fn = false, bool ctrl = false) { KeyInput i; i.key = (Keyboard::Key)k; i.mod.fn = fn; i.mod.ctrl = ctrl; i.text = i.plain = k == Keyboard::ARROW_LEFT ? "," : k == Keyboard::ARROW_RIGHT ? "/" : k == Keyboard::ARROW_UP ? ";" : k == Keyboard::ARROW_DOWN ? "." : ""; a.key(i); a.tick(); }
  void up(int n = 1) { while (n--) key(Keyboard::ARROW_UP); }
  void down(int n = 1) { while (n--) key(Keyboard::ARROW_DOWN); }
  void left() { key(Keyboard::ARROW_LEFT); }
  void right() { key(Keyboard::ARROW_RIGHT); }
  void enter() { key(Keyboard::KEY_RETURN); }
  void esc() { key(Keyboard::KEY_ESC); }
  void tab() { key(Keyboard::KEY_TAB); }
  void back(int n = 1) { while (n--) key(Keyboard::KEY_BACKSPACE); }
  void opt() { KeyInput i; i.mod.opt = true; a.key(i); a.tick(); }
  void type(const char *s) {
    while (*s) { size_t l = text::charLen(s); char one[5] = { 0 }; memcpy(one, s, l); KeyInput i; i.key = Keyboard::KEY_Q; i.text = i.plain = one; a.key(i); s += l; }
    a.tick();
  }
};

/** Looks into the app, and finds menu entries by their words. */
struct Probe {
  App &a;
  Hands h{ a };
  using Page = App::Page;
  using Set = App::Set;
  Page page() const { return a.page(); }
  int depth() const { return a.depth; }
  int tab() const { return a.tab; }
  int selected() const { return a.sel; }
  const char *box() const { return a.box.c_str(); }
  const char *field() const { return a.field.c_str(); }
  const char *toast() const { return a.toastOn ? a.toastText : ""; }
  const char *question() const { return a.confirmText; }
  const char *qr() const { return a.qrText; }
  const char *note() const { return a.qrNote; }
  const uint8_t *chat() const { return a.chatKey; }
  const uint8_t *node() const { return a.nodeKey; }
  int rows() const { return a.rowCount; }
  std::string meta(int i) { char t[24]; gfx::Color c; a.bubbleMeta(a.b.chats().msg(i), t, sizeof t, c); return t; }
  bool unread() const { return a.anyUnread(); }
  void legendKey() { KeyInput i; i.key = Keyboard::KEY_H; i.text = i.plain = "h"; a.key(i); a.tick(); }
  const char *filter() const { return a.filter.c_str(); }
  int legend() const { return a.legendTop; }
  /** Opens the menu and stops at the entry. False when it is not there. */
  bool point(const char *label) {
    h.opt();
    for (int i = 0; i < a.itemCount; i++) { if (!strcmp(a.items[i].label, label)) return true; h.down(); }
    h.esc();
    return false;
  }
  bool menu(const char *label) { if (!point(label)) return false; h.enter(); return true; }
  /** The buttons at the bottom of a message or a station. */
  bool press(const char *label) {
    for (int i = 0; i < a.itemCount; i++) if (!strcmp(a.items[i].label, label)) { while (a.action < i) h.right(); while (a.action > i) h.left(); h.enter(); return true; }
    return false;
  }
  void setting(Set i) { for (int n = 0; n < 80 && a.setPos.sel != (int)i; n++) a.setPos.sel < (int)i ? h.down() : h.up(); }
  bool openSettings() { return menu("Settings"); }
};
