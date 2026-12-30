// Presses keys like a person and checks what the app and the web page do. Made-up data only.
#include "demo.h"
#include "web/Api.h"

static int bad = 0, done = 0;
#define CHECK(x) do { done++; if (!(x)) { bad++; printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
static void same(const std::string &got, const std::string &want, int line) { done++; if (got != want) { bad++; printf("FAILED line %d: got '%s', want '%s'\n", line, got.c_str(), want.c_str()); } }
#define SAME(a, b) same(a, b, __LINE__)

using Page = Probe::Page;
using Set = Probe::Set;

struct World {
  Fake f;
  App app{ f };
  Probe p{ app };
  Hands h{ app };
  World(bool data = true) { app.begin(); if (data) demo::fill(f); app.tick(); }
  bool did(const std::string &what) { for (auto &l : f.log) if (l == what) return true; return false; }
};

static void testChat() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  const uint8_t *marta = f.list[2].key, *hill = f.list[0].key;
  h.enter(); CHECK(p.page() == Page::Chat);
  CHECK(!f.store.find(true, f.chans[0].secret)->unread); // opening it reads it
  h.type("zażółć"); h.back(); h.type("ć!"); SAME(p.box(), "zażółć!"); h.enter();
  CHECK(w->did("channel zażółć!")); SAME(p.box(), "");
  h.type("   "); h.enter(); SAME(p.box(), ""); CHECK(!w->did("channel    "));
  h.type("a draft"); h.esc(); CHECK(p.page() == Page::Chats); h.enter(); SAME(p.box(), "a draft"); // it waits
  w->app.openChat(false, marta); SAME(p.box(), "");                                               // but not in another conversation
  h.type("hello"); h.enter(); CHECK(w->did("direct hello"));
  h.esc(); w->app.openChat(false, marta); CHECK(p.meta(f.store.count() - 1).find("try 2") != std::string::npos); // still on its way
  CHECK(p.menu("Stop sending") && w->did("cancel Marta")); SAME(p.toast(), "Stopped sending"); h.key(Keyboard::KEY_T, false, true); SAME(p.toast(), "Nothing is on its way");
  h.up(2); int s = p.selected(); CHECK(s >= 0);
  { std::string t = f.store.msg(s).text; f.store.add(false, marta, demo::in(f, "new one", 1, -90, 20), true); w->app.changed(); w->app.tick(); CHECK(p.selected() >= 0 && t == f.store.msg(p.selected()).text); } // the choice stays on its message
  h.esc(); h.esc();
  w->app.openChat(false, hill); h.type("x"); h.enter(); CHECK(!w->did("direct x")); SAME(p.box(), "x"); // repeaters do not read messages
  // limits: the name goes with every channel message
  w->app.openChat(true, f.chans[0].secret); h.back(200); for (int i = 0; i < 200; i++) h.type("a"); CHECK(strlen(p.box()) == 160 - strlen("Cardputer") - 2);
  // answers in a channel call the person
  h.back(200); for (int i = 0; i < 40 && p.page() == Page::Chat; i++) { h.up(); if (p.selected() >= 0 && !f.store.msg(p.selected()).out) h.enter(); }
  CHECK(p.page() == Page::Message && p.press("Reply")); SAME(p.box(), "@[Jonas mobile] ");
  delete w;
}

static void testArrivals() {
  auto *w = new World; auto &f = w->f; auto &p = w->p;
  w->app.messageArrived(false, f.list[2].key, "Marta", "Hi", false); SAME(p.toast(), "Marta: Hi");
  f.t += 6000; w->app.tick(); SAME(p.toast(), "");
  w->app.openChat(false, f.list[2].key); CHECK(w->app.showsChat(false, f.list[2].key));
  w->app.messageArrived(false, f.list[2].key, "Marta", "Hi", false); SAME(p.toast(), ""); // already on screen
  // whoever reads old messages does not see what comes in below
  const uint8_t *club = f.chans[2].secret;
  for (int i = 0; i < 200; i++) { char t[40]; snprintf(t, sizeof t, "Ola: number %d", i); f.store.add(true, club, demo::in(f, t, 300 - i, -90, 20), true); }
  w->app.openChat(true, club); w->app.tick();
  for (int i = 0; i < 40 && !f.store.newer(); i++) w->h.up();
  CHECK(f.store.newer() && !w->app.showsChat(true, club));
  f.store.add(true, club, demo::in(f, "Ola: new", 0, -90, 20), w->app.showsChat(true, club)); w->app.messageArrived(true, club, "Family", "Ola: new", false); w->app.tick();
  SAME(p.toast(), "Family: Ola: new"); CHECK(f.store.find(true, club)->unread == 1);
  w->h.esc(); w->app.tick(); CHECK(p.page() == Page::Chat && !f.store.newer() && w->app.showsChat(true, club) && !f.store.find(true, club)->unread); // back at the end it is read
  delete w;
}

/** One byte names a sender only roughly, but a person is never taken for a repeater. */
static void testShortNames() {
  auto *w = new World; auto &f = w->f; auto &p = w->p; auto &h = w->h; web::Api api(f);
  f.person("Zed", 1, { 0x7A, 0x01 }, 0xFF, {}, 60);
  demo::packet(f, 10, radio::T_TEXT, 0, { 0x7A }, -80, 20);
  h.tab(); h.tab(); CHECK(p.page() == Page::Heard);
  h.enter(); CHECK(p.page() == Page::Node && !memcmp(p.node(), f.list.back().key, 32)); h.esc();
  f.person("Hill", 2, { 0x7A, 0x02 }, 0xFF, {}, 60); // now it may be either
  h.enter(); CHECK(p.page() == Page::Node && memcmp(p.node(), f.list.back().key, 32) && p.node()[0] == 0x7A && !p.node()[1]); h.esc();
  demo::packet(f, 5, radio::T_GROUP, 1, { 0x7A }, -80, 20); // but only a repeater passes packets on
  h.enter(); if (p.page() == Page::Heard) h.enter(); // the entry has changed, the first press only chooses it again
  CHECK(p.page() == Page::Node && !memcmp(p.node(), f.list.back().key, 32));
  delete w;
}

static void testNodes() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  h.tab(); h.type("hilltop"); h.enter(); CHECK(p.page() == Page::Node && p.press("Ping") && w->did("trace"));
  CHECK(p.press("Star") && f.list[0].fav && p.press("Unstar") && !f.list[0].fav);
  CHECK(p.press("Forget route") && w->did("forget route"));
  CHECK(p.press("Delete") && p.page() == Page::Confirm); h.esc(); CHECK(p.page() == Page::Node && !w->did("remove Hilltop North"));
  CHECK(p.press("Delete")); h.enter(); CHECK(w->did("remove Hilltop North") && p.page() == Page::Nodes);
  w->h.esc(); h.tab(); h.tab(); CHECK(p.depth() == 0);
  delete w;
  w = new World(false); w->h.tab(); w->h.enter(); w->h.up(); w->h.down(); CHECK(w->p.page() == Page::Nodes); // nothing there to open
  delete w;
}

static void testChannels() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  CHECK(p.menu("Add a channel")); h.type("#test"); h.enter(); CHECK(p.page() == Page::Chat && w->did("add channel #test"));
  CHECK(p.menu("Mute this channel") && f.muted(f.chans[3].secret));
  CHECK(p.menu("Remove this channel") && p.page() == Page::Confirm); h.enter(); CHECK(w->did("remove channel") && p.page() == Page::Chats);
  CHECK(p.menu("Add a channel")); h.type("Club"); h.enter(); h.type("12ab"); h.enter(); CHECK(p.page() == Page::Edit); // too short a key
  h.back(4); h.type("00112233445566778899aabbccddeeff"); h.enter(); CHECK(p.page() == Page::Chat && f.chans[3].secret[1] == 0x11);
  // a channel that is gone does not keep the sign for new messages on, but they count again when it comes back
  h.esc(); for (int i = 0; i < chat::Store::CHATS; i++) if (auto c = f.store.at(i)) f.store.markRead(c->channel, c->key);
  CHECK(!p.unread()); uint8_t key[16]; memcpy(key, f.chans[3].secret, 16);
  f.store.add(true, key, demo::in(f, "Ola: x", 1, -90, 20), false); CHECK(p.unread());
  f.chans[3].name[0] = 0; CHECK(!p.unread()); f.addChannel("Club", key); CHECK(p.unread());
  delete w;
}

static void testSettings() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  CHECK(p.openSettings()); p.setting(Set::Name); h.enter(); h.back(40); h.enter(); CHECK(p.page() == Page::Edit); // nobody without a name
  h.type("Base"); h.enter(); h.esc(); SAME(f.set.name, "Base"); CHECK(w->did("save"));
  p.openSettings(); p.setting(Set::Freq); h.enter(); h.back(9); h.type("433"); h.enter(); CHECK(p.page() == Page::Edit && f.set.freq > 860); // the radio is not built for it
  h.esc(); h.esc();
  // connection: Wi-Fi only with a network, and a question about the restart at the end
  p.openSettings(); p.setting(Set::Link); h.right(); CHECK(f.set.link == Link::Hotspot); h.left(); CHECK(f.set.link == Link::Bluetooth);
  p.setting(Set::WebKey); h.enter(); h.back(20); h.type("short"); h.enter(); CHECK(p.page() == Page::Edit); h.type("-but-ok"); h.enter(); SAME(f.set.webKey, "short-but-ok");
  h.esc(); h.esc(); strcpy(f.set.ssid, "Home"); p.openSettings(); p.setting(Set::Link); h.right(); CHECK(f.set.link == Link::WiFi);
  CHECK(!f.set.log); p.setting(Set::Log); h.right(); CHECK(f.set.log && p.toast()[0]); h.right(); CHECK(!f.set.log);
  CHECK(!f.set.refresh); p.setting(Set::Refresh); h.right(); CHECK(f.set.refresh && p.toast()[0]); h.right(); CHECK(!f.set.refresh);
  CHECK(!f.set.apps); p.setting(Set::Apps); h.right(); CHECK(f.set.apps && p.toast()[0]); h.right(); CHECK(!f.set.apps);
  h.esc(); CHECK(p.page() == Page::Confirm && !w->did("restart")); h.esc(); CHECK(p.page() == Page::Chats && !w->did("restart"));
  p.openSettings(); h.esc(); CHECK(p.page() == Page::Chats); // asked once
  p.openSettings(); p.setting(Set::Link); h.right(); h.esc(); h.enter(); CHECK(w->did("restart"));
  delete w;
}

static void testWebPage() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  CHECK(p.menu("Open on phone or computer") && p.page() == Page::Confirm); h.esc(); CHECK(!w->did("restart") && f.set.link == Link::Bluetooth);
  p.menu("Open on phone or computer"); h.enter(); CHECK(w->did("restart") && f.set.link == Link::Hotspot);
  f.stat.link = Link::Hotspot; strcpy(f.stat.hotspot, "a;b\"c"); strcpy(f.stat.webKey, "x\\y:z,12"); strcpy(f.stat.address, "192.168.4.1");
  p.menu("Open on phone or computer"); SAME(p.qr(), "WIFI:T:WPA;S:a\\;b\\\"c;P:x\\\\y\\:z\\,12;;"); h.esc();
  f.stat.link = Link::WiFi; p.menu("Open on phone or computer"); SAME(p.qr(), "http://192.168.4.1/"); h.esc();
  f.stat.address[0] = 0; p.menu("Open on phone or computer"); CHECK(p.page() != Page::Qr);
  delete w;
}

static void testWebKey() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  auto change = [&](const char *key) { p.openSettings(); p.setting(Set::WebKey); h.enter(); h.back(20); h.type(key); h.enter(); };
  change("new-pass-1"); SAME(f.set.webKey, "new-pass-1"); SAME(p.toast(), ""); h.esc(); CHECK(p.page() == Page::Chats && w->did("save")); // no restart needed
  f.stat.link = Link::Hotspot; change("new-pass-2"); CHECK(strstr(p.toast(), "hotspot")); h.esc(); CHECK(p.page() == Page::Chats);
  // choosing a network does not swallow the question about another change
  f.stat.link = Link::WiFi; f.nets = { { "Cafe", -66, true } }; change("new-pass-3"); CHECK(strstr(p.toast(), "Log in"));
  p.setting(Set::Apps); h.right(); p.setting(Set::Ssid); h.enter(); f.searching = false; h.enter(); f.wlan = Wifi::On; strcpy(f.stat.address, "192.168.1.57"); f.t += 600; w->app.tick();
  CHECK(p.page() == Page::Qr); SAME(f.set.webKey, "new-pass-3"); h.esc(); CHECK(p.page() == Page::Settings); h.esc(); CHECK(p.page() == Page::Confirm);
  delete w;
}

static void testWifi() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  auto tick = [&] { f.t += 600; w->app.tick(); };
  // Bluetooth and Wi-Fi do not fit into the memory together
  CHECK(p.menu("Connect to Wi-Fi") && p.page() == Page::Confirm); h.esc(); CHECK(!w->did("restart for wifi"));
  p.openSettings(); p.setting(Set::Ssid); h.enter(); CHECK(p.page() == Page::Confirm); h.enter(); CHECK(w->did("restart for wifi") && f.set.link == Link::Bluetooth); h.esc();
  // after that start
  f.stat.link = Link::WiFi; f.nets = { { "Home", -50, false }, { "Cafe", -66, true }, { "Far", -85, false } };
  w->app.showNetworks(); w->app.tick(); CHECK(p.page() == Page::Wifi && w->did("search")); h.enter(); CHECK(p.page() == Page::Wifi);
  f.searching = false; tick(); p.legendKey(); CHECK(p.page() == Page::Legend); h.esc(); CHECK(p.page() == Page::Wifi);
  h.enter(); CHECK(p.page() == Page::Edit); h.type("short"); h.enter(); CHECK(p.page() == Page::Edit); h.type("-Wrong1"); h.enter(); CHECK(p.page() == Page::Wifi && w->did("join Home/short-Wrong1"));
  tick(); CHECK(p.page() == Page::Wifi); f.wlan = Wifi::BadPassword; tick(); CHECK(p.page() == Page::Edit && p.toast()[0]); SAME(p.field(), "short-Wrong1"); SAME(f.set.ssid, ""); CHECK(f.set.link == Link::Bluetooth); // nothing saved yet
  h.back(20); h.type("right-one"); h.enter(); f.wlan = Wifi::On; strcpy(f.stat.address, "192.168.1.57"); tick();
  CHECK(p.page() == Page::Qr && f.set.link == Link::WiFi); SAME(p.qr(), "http://192.168.1.57/"); SAME(f.set.ssid, "Home"); SAME(f.set.password, "right-one"); h.esc(); CHECK(p.page() == Page::Chats);
  // the one in use opens the page, an open one needs no password, giving up goes back to the saved one
  p.menu("Connect to Wi-Fi"); f.searching = false; h.enter(); CHECK(p.page() == Page::Qr); h.esc();
  p.menu("Connect to Wi-Fi"); f.searching = false; h.down(); h.enter(); CHECK(p.page() == Page::Wifi && w->did("join Cafe/"));
  f.wlan = Wifi::NoAnswer; tick(); CHECK(p.page() == Page::Wifi && p.toast()[0]); SAME(f.set.ssid, "Home"); f.log.clear(); h.esc(); CHECK(p.page() == Page::Chats && w->did("join Home/right-one"));
  // the saved one comes back on every way out, also when the attempt fails only later
  f.wlan = Wifi::On; p.menu("Connect to Wi-Fi"); f.searching = false; h.down(); h.enter(); f.wlan = Wifi::NoAnswer; tick(); f.log.clear();
  CHECK(p.menu("Find repeaters nearby") && p.page() == Page::Heard && w->did("join Home/right-one")); h.esc();
  f.wlan = Wifi::On; p.menu("Connect to Wi-Fi"); f.searching = false; h.down(); h.enter(); f.log.clear();
  CHECK(p.menu("Find repeaters nearby") && p.page() == Page::Heard && !w->did("join Home/right-one")); // it is still trying
  f.wlan = Wifi::BadPassword; tick(); CHECK(w->did("join Home/right-one") && p.toast()[0]); f.log.clear(); tick(); CHECK(!w->did("join Home/right-one")); h.esc();
  f.wlan = Wifi::On; p.menu("Connect to Wi-Fi"); f.log.clear(); p.menu("Find repeaters nearby"); CHECK(!w->did("join Home/right-one")); h.esc(); // never left it
  // stopping, a hidden one, and nothing in reach
  f.wlan = Wifi::Idle; p.menu("Connect to Wi-Fi"); f.searching = false; h.down(); h.enter(); f.log.clear(); h.esc(); CHECK(p.page() == Page::Wifi && w->did("search"));
  f.searching = false; f.nets.clear(); f.log.clear(); h.enter(); CHECK(w->did("search")); f.searching = false; h.down(); h.enter(); h.type("Secret"); h.enter(); h.type("password"); h.enter(); CHECK(w->did("join Secret/password")); h.esc();
  // no network at all: the way back
  f.searching = false; f.wlan = Wifi::Idle; f.set.link = Link::Bluetooth; f.log.clear(); h.esc(); CHECK(p.page() == Page::Confirm && !w->did("restart")); h.enter(); CHECK(w->did("restart"));
  delete w;
}

static void testRemove() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f;
  uint8_t marta[32], hiking[16]; memcpy(marta, f.list[2].key, 32); memcpy(hiking, f.chans[1].secret, 16);
  int rows = p.rows(); size_t people = f.list.size();
  // next to clearing the history, for people too
  w->app.openChat(false, marta); CHECK(!p.point("Remove this channel") && p.menu("Remove this chat") && p.page() == Page::Confirm);
  h.esc(); CHECK(p.page() == Page::Chat && f.store.find(false, marta)); // no means no
  h.type("wait"); h.enter(); // still on its way
  p.menu("Remove this chat"); h.enter(); CHECK(p.page() == Page::Chats && !f.store.find(false, marta) && p.rows() == rows - 1);
  CHECK(w->did("drop Marta") && !w->did("cancel Marta") && f.list.size() == people); // the contact stays
  { chat::Store again(f.files, "/c", "/d"); again.begin(); CHECK(!again.find(false, marta)); } // gone after a restart, too
  // straight from the list: what is chosen, not what came to its place meanwhile
  h.enter(); while (memcmp(p.chat(), hiking, 16)) { h.esc(); h.down(); h.enter(); } h.esc();
  f.t += 1000; f.store.add(true, f.chans[2].secret, demo::in(f, "Ola: first now", 0, -90, 20), false); w->app.changed(); w->app.tick();
  CHECK(p.point("Remove #hiking"));
  f.t += 1000; f.store.add(true, f.chans[0].secret, demo::in(f, "Ola: me too", 0, -90, 20), false); w->app.changed(); w->app.tick();
  h.enter(); CHECK(p.page() == Page::Confirm && strstr(p.question(), "#hiking")); h.enter();
  CHECK(!f.chans[1].name[0] && f.chans[0].name[0] && f.chans[2].name[0] && p.page() == Page::Chats);
  // a draft for another chat is not touched by the menu of the list
  w->app.openChat(true, f.chans[0].secret); h.type("a draft"); h.esc(); h.opt(); h.esc(); w->app.openChat(true, f.chans[0].secret); SAME(p.box(), "a draft"); h.back(20); h.esc();
  while (p.rows()) { h.opt(); h.enter(); h.enter(); } // the whole list
  h.opt(); CHECK(p.page() == Page::Menu); h.esc(); CHECK(p.page() == Page::Chats && f.list.size() == people);
  delete w;
}

static void testLegend() {
  auto *w = new World; auto &h = w->h; auto &p = w->p;
  auto press = [&](bool ctrl) { KeyInput i; i.key = Keyboard::KEY_H; i.mod.ctrl = ctrl; i.text = i.plain = "h"; w->app.key(i); w->app.tick(); };
  press(false); CHECK(p.page() == Page::Legend); h.up(); CHECK(p.legend() == 0); h.down(200); int end = p.legend(); h.down(); CHECK(end > 20 && p.legend() == end); h.opt(); CHECK(p.page() == Page::Legend);
  press(false); CHECK(p.page() == Page::Chats);
  press(false); h.esc(); CHECK(p.page() == Page::Chats);
  h.enter(); press(false); CHECK(p.page() == Page::Chat); SAME(p.box(), "h"); // a letter in a message
  press(true); CHECK(p.page() == Page::Legend && p.legend() > 0); h.esc(); CHECK(p.page() == Page::Chat); SAME(p.box(), "h"); h.back(); h.esc();
  h.tab(); press(false); CHECK(p.page() == Page::Legend); press(false); CHECK(p.page() == Page::Nodes); SAME(p.filter(), "");
  h.type("t"); press(false); CHECK(p.page() == Page::Nodes); SAME(p.filter(), "th"); // a letter once a search has begun
  press(true); CHECK(p.page() == Page::Legend); h.esc(); SAME(p.filter(), "th"); h.esc(); SAME(p.filter(), "");
  { KeyInput i; i.key = Keyboard::KEY_H; i.mod.shift = true; i.text = i.plain = "H"; w->app.key(i); w->app.tick(); CHECK(p.page() == Page::Nodes); SAME(p.filter(), "H"); h.esc(); } // begins one
  for (int i = 0; i < 3; i++) { h.tab(); press(false); CHECK(p.page() == Page::Legend); h.esc(); }
  p.openSettings(); p.setting(Set::Name); h.enter(); std::string before = p.field(); press(false); CHECK(p.page() == Page::Edit); SAME(p.field(), before + "h"); h.esc(); h.esc();
  CHECK(p.menu("Legend and keys") && p.page() == Page::Legend);
  delete w;
}

/** Lists change their order while somebody chooses from them. */
static void testMovingLists() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f; auto &app = w->app;
  const uint8_t *hiking = f.chans[1].secret;
  int row = 0; // of a chat further down
  for (; row < p.rows(); row++) { h.enter(); bool it = p.page() == Page::Chat && !memcmp(p.chat(), hiking, 16); h.esc(); if (it) break; h.down(); }
  CHECK(row > 0 && row < p.rows());
  f.t += 1000; f.store.add(true, f.chans[2].secret, demo::in(f, "Ola: first now", 0, -90, 20), false); app.changed(); app.tick();
  f.store.add(false, f.list[2].key, demo::in(f, "me too", 0, -90, 20), false); // and one that is not drawn yet
  h.enter(); CHECK(p.page() == Page::Chat && !memcmp(p.chat(), hiking, 16)); h.esc();

  h.esc(); f.t += 1000; f.store.add(true, hiking, demo::in(f, "Ola: newest", 0, -90, 20), false); app.changed(); app.tick();
  h.enter(); CHECK(!memcmp(p.chat(), hiking, 16)); h.esc(); // nobody has chosen: the top stays the top

  // a channel comes and goes on the phone, without a message
  int before = p.rows(); Channel c{}; strcpy(c.name, "Club"); c.secret[0] = 0x77; f.chans.push_back(c); app.changed(); app.tick(); CHECK(p.rows() == before + 1);
  f.chans.back().name[0] = 0; app.changed(); app.tick(); CHECK(p.rows() == before);

  h.tab(); h.down(2); h.enter(); uint8_t third[32]; memcpy(third, p.node(), 32); h.esc();
  f.get(third)->heard = 1; f.t += 6000; app.changed(); app.tick(); h.enter(); CHECK(p.page() == Page::Node && !memcmp(p.node(), third, 32)); h.esc();
  f.removeContact(third); h.enter(); CHECK(p.page() == Page::Nodes || memcmp(p.node(), third, 32)); // gone: never a stranger in its place
  delete w;
}

/** A phone or the web page changes things while a conversation is open. */
static void testChangedElsewhere() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f; auto &app = w->app;
  app.openChat(true, f.chans[1].secret); app.tick(); h.type("lost?"); std::string name = f.chans[1].name;
  Channel other{}; strcpy(other.name, "Stranger"); other.secret[0] = 0x55; f.chans[1] = other; // another one in the same place
  h.enter(); CHECK(!w->did("channel lost?")); SAME(p.box(), "lost?"); CHECK(p.toast()[0]);
  CHECK(p.menu("Remove this channel")); h.enter(); CHECK(!w->did("remove channel")); SAME(f.chans[1].name, "Stranger");
  // a longer name leaves less room, the text waits
  app.openChat(true, f.chans[0].secret); app.tick(); for (int i = 0; i < 149; i++) h.type("a");
  strcpy(f.set.name, "A very long name of a station"); app.settingsChanged(); h.enter(); CHECK(strlen(p.box()) == 149 && f.log.back().compare(0, 9, "channel a"));
  // the QR page shows the password that works now, not the one waiting for the restart
  f.stat.link = Link::Hotspot; strcpy(f.stat.address, "192.168.4.1"); strcpy(f.set.webKey, "new-password"); h.back(200); h.esc();
  p.menu("Open on phone or computer"); CHECK(strstr(p.qr(), "k7mw-2xpt") && strstr(p.note(), "k7mw-2xpt") && !strstr(p.qr(), "new-pass"));
  delete w;
}

static void testRead() {
  auto *w = new World; auto &h = w->h; auto &p = w->p; auto &f = w->f; auto &app = w->app;
  const uint8_t *marta = f.list[2].key;
  auto unread = [&] { chat::Store again{ f.files, "/c", "/d" }; again.begin(); auto c = again.find(false, marta); return c ? (int)c->unread : -1; }; // as after a restart
  app.openChat(false, marta); app.tick(); CHECK(unread() == 0);
  f.store.add(false, marta, demo::in(f, "seen at once", 0, -90, 20), true); CHECK(unread() == 0);
  f.store.add(false, marta, demo::in(f, "screen is off", 0, -90, 20), false); CHECK(unread() == 1);
  app.changed(); app.tick(); CHECK(unread() == 0 && !f.store.find(false, marta)->unread);
  f.store.add(false, marta, demo::in(f, "under the menu", 0, -90, 20), false); h.opt(); CHECK(unread() == 1); h.esc(); CHECK(p.page() == Page::Chat && unread() == 0);
  // the longest post in a room comes with its author
  std::string post = std::string(31, 'N') + ": " + std::string(151, 'x'); f.store.add(false, marta, demo::in(f, post.c_str(), 0, -90, 20), true);
  app.changed(); app.tick(); SAME(f.store.msg(f.store.count() - 1).text, post);
  { chat::Store again{ f.files, "/c", "/d" }; again.begin(); again.open(false, marta); SAME(again.msg(again.count() - 1).text, post); }
  delete w;
}

static void testKeysWithTwoMeanings() {
  auto *w = new World; auto &p = w->p; auto &f = w->f;
  w->app.openChat(false, f.list[2].key);
  int keys[] = { Keyboard::ARROW_UP, Keyboard::ARROW_RIGHT, Keyboard::ARROW_LEFT, Keyboard::ARROW_DOWN }; const char *signs[] = { ":", "?", "<", ">" };
  for (int i = 0; i < 4; i++) { w->h.back(9); KeyInput k; k.key = (Keyboard::Key)keys[i]; k.mod.shift = true; k.text = k.plain = signs[i]; w->app.key(k); w->app.tick(); SAME(p.box(), signs[i]); }
  delete w;
  // a changed connection is not forgotten when a message leads out of the settings
  w = new World; auto &q = w->p; q.openSettings(); q.setting(Set::Link); w->h.right(); w->app.openChat(false, w->f.list[2].key); CHECK(q.page() == Page::Chat);
  w->h.esc(); q.openSettings(); w->h.esc(); CHECK(q.page() == Page::Confirm);
  delete w;
}

/** Any keys in any order: nothing may break. */
static void testMonkey() {
  auto *w = new World; uint32_t r = 12345;
  const char *T[] = { "a", "ż", " ", "#", "1", "👍", ".", "/" };
  static const int K[] = { Keyboard::KEY_ESC, Keyboard::KEY_TAB, Keyboard::KEY_RETURN, Keyboard::KEY_RETURN, Keyboard::KEY_BACKSPACE, Keyboard::ARROW_UP, Keyboard::ARROW_DOWN, Keyboard::ARROW_LEFT, Keyboard::ARROW_RIGHT, Keyboard::KEY_Y, Keyboard::KEY_N };
  for (int i = 0; i < 60000; i++) {
    r = r * 1103515245 + 12345; uint32_t x = r >> 16;
    if (x % 9 == 0) w->h.opt();
    else if (x % 5 == 0) w->h.type(T[x / 5 % 8]);
    else w->h.key(K[x / 7 % 11], x % 11 == 0, x % 13 == 0);
    if (x % 97 == 0) w->f.store.add(x & 1, x & 1 ? w->f.chans[x / 97 % 3].secret : w->f.list.empty() ? w->f.stat.key : w->f.list[x / 97 % w->f.list.size()].key, demo::in(w->f, "Ola: ping", 1, -90, 20, { 0x33, 0xC6 }), false);
    if (x % 101 == 0) w->f.t += 40000;
    if (w->f.log.size() > 1000) w->f.log.clear();
  }
  CHECK(w->p.depth() >= 0 && w->p.depth() < 8 && w->p.tab() < 5);
  delete w;
}

// ------------------------------------------------------------------ web
struct Out : web::Sink { std::string s; int left = 1 << 30; bool send(const char *d, size_t n) override { s.append(d, n); return --left > 0; } };

/** Enough of a parser to notice broken JSON. */
static const char *skip(const char *p) {
  auto ws = [&] { while (*p == ' ') p++; };
  ws();
  if (*p == '"') { for (p++; *p && *p != '"'; p++) { if ((uint8_t)*p < 32) return nullptr; if (*p == '\\' && !*++p) return nullptr; } return *p ? p + 1 : nullptr; }
  if (*p == '{' || *p == '[') {
    char end = *p == '{' ? '}' : ']'; p++; ws(); if (*p == end) return p + 1;
    while (true) {
      if (end == '}') { ws(); if (*p != '"' || !(p = skip(p)) || *p++ != ':') return nullptr; }
      if (!(p = skip(p))) return nullptr;
      ws(); if (*p == end) return p + 1; if (*p++ != ',') return nullptr;
    }
  }
  if (!strncmp(p, "null", 4)) return p + 4;
  char *e; strtod(p, &e); return e == p ? nullptr : e;
}
static bool json(const std::string &s) { const char *e = skip(s.c_str()); return e && !*e; }
static std::string get(web::Api &a, const char *path, const std::string &q = "") { Out o; CHECK(a.get(path, q.c_str(), o)); CHECK(json(o.s)); return o.s; }

/** After switching on, the clock goes on from the newest contact, which then looks as if it had just been heard. */
static void testUnsureClock() {
  auto *w = new World; auto &f = w->f; web::Api api(f);
  auto times = [&] { std::string s = get(api, "/api/contacts"); int n = 0; for (size_t p = 0; (p = s.find("\"heard\":0", p)) != std::string::npos; p++) n++; return n; };
  int before = times(), silent = 0; Advert a; for (auto &c : f.list) silent += !f.advert(c.key, a);
  CHECK(silent > 0 && before < silent);
  f.stat.clockSure = false; CHECK(times() >= silent); // only what was heard since the start has a time
  CHECK(get(api, "/api/state").find("\"sure\":0") != std::string::npos);
  f.stat.clockSure = true; CHECK(times() == before);
  delete w;
}
static std::string value(const std::string &s, const std::string &key, size_t from = 0) { size_t p = s.find("\"" + key + "\":\"", from); if (p == std::string::npos) return ""; p += key.size() + 4; return s.substr(p, s.find('"', p) - p); }

static void testWeb() {
  auto *w = new World; auto &f = w->f; web::Api api(f);
  char b[24];
  CHECK(web::param("a=1&text=a%20b%2Bc+d&z=", "text", b, sizeof b)); SAME(b, "a b+c d");
  CHECK(web::param("a=1&z=", "z", b, sizeof b) && !b[0]);
  CHECK(!web::param("a=1", "text", b, sizeof b) && !web::param("text=%4", "text", b, sizeof b) && !web::param("text=%00x", "text", b, sizeof b) && !web::param("text=1234", "text", b, 4) && !web::param("mytext=1", "text", b, sizeof b));

  text::copy(f.list[5].name, 33, "\"<script>\\\n\xC5"); // names come from strangers
  std::string s = get(api, "/api/state");
  CHECK(s.find("<script>") == std::string::npos && s.find("k7mw") == std::string::npos);
  std::string secret = "0102000000000000"; // of #hiking
  for (const char *path : { "/api/state", "/api/contacts", "/api/heard", "/api/settings" }) { s = get(api, path); CHECK(s.find(secret) == std::string::npos && s.find("k7mw") == std::string::npos && s.find("<") == std::string::npos); }
  { Out o; CHECK(!api.get("/api/other", "", o) && o.s.empty()); }
  SAME(get(api, "/api/log").c_str(), "{\"files\":[]}");
  f.files.f["/meshcore_custom/log/2026-12-29.csv"] = std::string(3000, 'x'); f.files.f["/meshcore_custom/ui.txt"] = "hotspot_key=k7mw";
  SAME(get(api, "/api/log").c_str(), "{\"files\":[\"2026-12-29.csv\"]}");
  { Out o; CHECK(api.get("/api/log", "day=2026-12-29.csv", o) && o.s.size() == 3000); }
  for (const char *q : { "day=2026-12-28.csv", "day=../ui.txt", "day=..%2Fui.txt", "day=", "x=1" }) { Out o; CHECK(!api.get("/api/log", q, o) && o.s.empty()); }
  CHECK(get(api, "/api/state").find("\"nodes\":" + std::to_string(f.list.size())) != std::string::npos);
  { Out o; o.left = 1; api.get("/api/contacts", "", o); CHECK(o.s.size() < 3000); } // the browser went away

  s = get(api, "/api/state"); size_t at = s.find("\"chats\":");
  std::string id = value(s, "id", at), marta;
  { char h[65]; text::hex(h, f.list[2].key, 32); marta = h; }
  CHECK(id.substr(0, 3) == "c0-");
  s = get(api, "/api/chat", "id=" + id); CHECK(s.find("loud and clear") != std::string::npos && s.find("\"via\":[\"33C6\",\"A107\",\"5C01\"]") != std::string::npos);
  SAME(get(api, "/api/chat", "id=c0-00000000"), "{\"gone\":1}"); SAME(get(api, "/api/chat", "id=c99-1"), "{\"gone\":1}"); SAME(get(api, "/api/chat", ""), "{\"gone\":1}");
  auto act = [&](const std::string &form) { const char *e = api.act(form.c_str()); return std::string(e ? e : ""); };
  { size_t n = f.chans.size(); // a key that does not fit is a mistake, not a wish for a new one
    for (const char *k : { "00+11+22+33+44+55+66+77+88+99+aa+bb+cc+dd+ee+ff", "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff", "0011", "%4" }) CHECK(act(std::string("do=add&name=Club&secret=") + k) != "");
    CHECK(f.chans.size() == n); }
  SAME(act("do=settings&refresh=1"), ""); CHECK(f.set.refresh && get(api, "/api/settings").find("\"refresh\":1") != std::string::npos); SAME(act("do=settings&name=Me"), ""); CHECK(f.set.refresh); CHECK(act("do=settings&refresh=2") != ""); act("do=settings&refresh=0&name=Cardputer"); CHECK(!f.set.refresh);
  SAME(act("do=settings&log=1"), ""); CHECK(f.set.log && get(api, "/api/settings").find("\"log\":1") != std::string::npos); act("do=settings&log=0");
  SAME(act("do=send&id=" + id + "&text=Za%C5%BC%C3%B3%C5%82%C4%87"), ""); CHECK(w->did("channel Zażółć"));
  CHECK(act("do=send&id=" + id + "&text=" + std::string(150, 'a')) != "" && act("do=send&id=" + id + "&text=%0A") != "" && act("do=send&id=" + id + "&text=+") != "" && act("do=send&id=" + id + "&text=%C5") != "");
  SAME(act("do=send&id=" + marta + "&text=" + std::string(160, 'b')), ""); CHECK(act("do=send&id=" + marta + "&text=" + std::string(161, 'b')) != "");
  s = get(api, "/api/chat", "id=" + marta); CHECK(s.find("\"try\":2,\"of\":6") != std::string::npos);
  { char h[65]; text::hex(h, f.list[0].key, 32); CHECK(act(std::string("do=send&text=x&id=") + h) != ""); SAME(act(std::string("do=ping&id=") + h), ""); CHECK(f.tr.state == 1); get(api, "/api/state"); }
  f.store.add(true, f.chans[0].secret, demo::in(f, "Ola: x", 1, -90, 20), false); CHECK(f.store.find(true, f.chans[0].secret)->unread); SAME(act("do=read&id=" + id), ""); CHECK(!f.store.find(true, f.chans[0].secret)->unread);
  SAME(act("do=mute&on=1&id=" + id), ""); CHECK(f.muted(f.chans[0].secret));
  // another channel in the same place is not the one the page means
  f.chans[0].secret[0] ^= 1; CHECK(act("do=send&text=secret&id=" + id) != "" && !w->did("channel secret")); f.chans[0].secret[0] ^= 1;
  SAME(act("do=add&name=%23web"), ""); CHECK(act("do=add&name=%23web") != "" && act("do=add&name=") != "" && act("do=add&name=x&secret=12") != "");
  CHECK(act("") != "" && act("do=what") != "" && act("do=clock&time=5") != ""); SAME(act("do=clock&time=1798380300"), "");

  // settings: all or nothing
  SAME(act("do=settings&name=Roof&sf=9&light=1"), ""); SAME(f.set.name, "Roof"); CHECK(f.set.sf == 9 && f.set.light && f.set.cr == 8);
  for (const char *x : { "name=", "name=+", "sf=4", "sf=", "sf=nan", "sf=8x", "freq=433", "bw=77", "password=short", "webkey=short", "webkey=has+a+space", "link=1", "link=7", "name=a&power=30", "tz=99", "name=%C5" }) CHECK(act(std::string("do=settings&") + x) != "");
  SAME(f.set.name, "Roof"); CHECK(f.set.link == Link::Bluetooth);
  SAME(act("do=settings&ssid=Home&password=longenough&link=1"), ""); CHECK(f.set.link == Link::WiFi && get(api, "/api/settings").find("longenough") == std::string::npos);
  // only what is sent is checked, and a scope may be written with its sign
  f.set.ssid[0] = 0; SAME(act("do=settings&volume=3"), ""); CHECK(f.set.volume == 3 && act("do=settings&link=1") != "");
  SAME(act("do=settings&scope=%23alps"), ""); SAME(f.set.scope, "alps"); CHECK(act("do=settings&webkey=za%C5%BC%C3%B3%C5%82%C4%87123") != "");
  { radio::Origin x{}; x.len = 2; x.key[0] = 0xEE; x.key[1] = 0x01; f.table.note(x, -80, 20, f.t + 40); } // heard while the answer is being sent
  s = get(api, "/api/heard"); CHECK(s.find("\"age\":4294") == std::string::npos);
  delete w;

  web::Guard g; uint8_t r[16] = { 1, 2, 3 }; CHECK(!g.knows("") && !g.knows("x")); g.begin(r);
  CHECK(!g.login("wrong", "right", 0) && !g.login("", "right", 0) && !g.login("rightx", "right", 0) && !g.login("", "", 0) && g.login("right", "right", 0) && g.knows(g.cookie()) && !g.knows("01"));
  for (int i = 0; i < 5; i++) CHECK(!g.login("no", "right", 1000)); CHECK(g.locked(1001) && !g.login("right", "right", 30000) && g.login("right", "right", 31001) && !g.locked(31002));
  for (int i = 0; i < 9; i++) g.login("no", "right", 50000, 7); // somebody guesses all the time
  CHECK(g.locked(50001, 7) && !g.locked(50001, 8) && g.login("right", "right", 50001, 8) && g.locked(50002, 7));
  for (uint32_t who = 100; who < 130; who++) g.login("no", "right", 50003 + who, who); CHECK(g.login("right", "right", 50200, 8));
  CHECK(web::Guard::hostOk("192.168.1.5", "192.168.1.5") && web::Guard::hostOk("192.168.1.5:80", "192.168.1.5") && web::Guard::hostOk("MeshCore.local", "") && !web::Guard::hostOk("evil.example", "192.168.1.5") && !web::Guard::hostOk("", "") && !web::Guard::hostOk("192.168.1.50", "192.168.1.5"));
}

/** Letters have to stand on one line: a font made of single letters once had half of them a pixel lower. */
static void testLetters() {
  gfx::Canvas c; CHECK(gfx::begin(c));
  auto edges = [&](const gfx::Font &f, const char *t, int &top, int &bottom) {
    c.fillScreen((uint32_t)gfx::BG); gfx::put(c, f, 5, 40, t, gfx::TXT);
    top = 999; bottom = -1;
    for (int y = 0; y < 60; y++) for (int x = 0; x < 40; x++) if (c.readPixelValue(x, y) != (uint32_t)gfx::BG) { if (top == 999) top = y; bottom = y; }
  };
  for (const gfx::Font *f : { &gfx::XS, &gfx::S, &gfx::M, &gfx::L }) {
    int top, bottom, x, y;
    auto even = [&](const char *letters, const char *like, bool tops) {
      edges(*f, like, top, bottom);
      std::string bad;
      for (const char *p = letters; *p; p++) { char one[2] = { *p, 0 }; edges(*f, one, x, y); if (y != bottom || (tops && x != top)) bad += *p; }
      SAME(bad, "");
    };
    even("abcdehiklmnorstuvwxzABCDEFGHIKLMNOPRSTUVWXYZ0123456789", "H", false);
    even("acemnorsuvwxz", "x", true);
    even("ABCDEFGHIKLMNOPRSTUVWXYZ0123456789", "H", true);
    even("bdhkl", "l", true);
    even("gpqy", "p", true);
  }
}

static void testEmoji() {
  auto *w = new World; auto &app = w->app; auto &h = w->h; auto &c = app.canvas;
  uint32_t rgb[gfx::W];
  auto pixels = [&](int x0, int y0, int x1, int y1) { // how many differ from the plain canvas
    int n = 0;
    auto *p = c.getPalette();
    for (int y = y0; y < y1; y++) {
      gfx::row(c, y, rgb);
      for (int x = x0; x < x1; x++) { auto &k = p[c.readPixelValue(x, y) & 15]; n += rgb[x] != ((uint32_t)k.R8() << 16 | (uint32_t)k.G8() << 8 | k.B8()); }
    }
    return n;
  };
  gfx::clear(c); CHECK(!pixels(0, 0, gfx::W, gfx::H));
  gfx::put(c, gfx::S, 20, 60, "a😀b", gfx::TXT);
  int a = gfx::width(c, gfx::S, "a"), b = gfx::width(c, gfx::S, "b");
  CHECK(gfx::width(c, gfx::S, "a😀b") == a + 16 + b);
  int all = pixels(0, 0, gfx::W, gfx::H);
  CHECK(all > 100 && all <= 14 * 14 && pixels(20 + a + 1, 48, 20 + a + 15, 62) == all);        // in its place and nowhere else
  gfx::cover(40, 15); int left = pixels(0, 0, gfx::W, gfx::H); CHECK(left > 0 && left < all && pixels(0, 0, gfx::W, 55) == 0); // the upper half is hidden
  gfx::cover(50, 20); CHECK(!pixels(0, 0, gfx::W, gfx::H));
  gfx::clear(c); gfx::put(c, gfx::S, 20, 60, "😀😀😀😀", gfx::TXT, 40); all = pixels(0, 0, gfx::W, gfx::H); // shortened: one and dots
  CHECK(all > 100 && all <= 14 * 14);
  gfx::clear(c); c.setClipRect(0, 55, gfx::W, 20); gfx::put(c, gfx::S, 20, 60, "😀", gfx::TXT); c.clearClipRect();
  CHECK(pixels(0, 55, gfx::W, 75) > 0 && !pixels(0, 0, gfx::W, 55));
  gfx::clear(c); gfx::put(c, gfx::S, -7, 60, "😀", gfx::TXT); gfx::put(c, gfx::S, gfx::W - 8, 60, "😀", gfx::TXT); gfx::put(c, gfx::S, 9, 2, "😀", gfx::TXT); gfx::put(c, gfx::S, 9, gfx::H + 5, "😀", gfx::TXT);
  CHECK(pixels(0, 0, gfx::W, gfx::H) > 200); // over every edge
  for (int i = 0; i < 400; i++) gfx::put(c, gfx::S, i % 200, 20 + i % 100, "😀", gfx::TXT);
  CHECK(pixels(0, 0, gfx::W, gfx::H) > 200); // more than there is room for
  gfx::Line l[9]; char t[100]; text::drawable(t, sizeof t, "😀😀😀 😀😀😀");
  CHECK(gfx::wrap(c, gfx::S, t, 60, l, 9) == 2);
  // the caret stands behind what is shown, not behind what is stored
  auto typed = [&](const char *t) {
    h.back(200); h.type(t); app.changed(); app.tick();
    std::string r;
    for (int y = gfx::H - 18; y < gfx::H; y++) for (int x = 0; x < gfx::W - 34; x++) r += (char)('a' + c.readPixelValue(x, y));
    return r;
  };
  app.openChat(true, w->f.chans[0].secret);
  CHECK(typed("zażółć") == typed("zazólc") && typed("zazólc") != typed("zazól"));
  h.back(200);
  delete w;
}

int main() {
  testEmoji(); testLetters(); testChat(); testArrivals(); testShortNames(); testNodes(); testChannels(); testRemove(); testLegend(); testSettings(); testWebPage(); testUnsureClock(); testWebKey(); testWifi(); testMovingLists(); testChangedElsewhere(); testRead(); testKeysWithTwoMeanings(); testMonkey(); testWeb();
  printf("app and web: %d checks, %d failed\n", done, bad);
  return bad ? 1 : 0;
}
