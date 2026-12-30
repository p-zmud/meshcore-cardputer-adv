#include "Api.h"

#include "core/geo.h"
#include "core/presets.h"
#include "core/radiolog.h"

#include <math.h>
#include <stdlib.h>
#include <strings.h>
#include <type_traits>

namespace web {

// ------------------------------------------------------------------ JSON
Json &Json::f(const char *format, ...) {
  char t[160];
  va_list a;
  va_start(a, format);
  vsnprintf(t, sizeof t, format, a);
  va_end(a);
  return raw(t);
}

Json &Json::str(const char *s) {
  put('"');
  while (*s) {
    size_t l = text::charLen(s);
    uint32_t u = text::codeAt(s, l);
    if (u < 32 || u == '"' || u == '\\' || u == '<' || u == 127) f("\\u%04x", (unsigned)u);
    else if (u == 0xFFFD) raw("\xEF\xBF\xBD"); // broken text from the air
    else for (size_t i = 0; i < l; i++) put(s[i]);
    s += l;
  }
  put('"');
  return *this;
}

Json &Json::hex(const uint8_t *p, size_t len) {
  char h[3];
  put('"');
  while (len--) { text::hex(h, p++, 1); raw(h); }
  put('"');
  return *this;
}

Json &Json::num(double v, int digits) { return isfinite(v) ? f("%.*f", digits, v) : raw("null"); }

// ------------------------------------------------------------------ requests
/** Whether the form has that value at all, also one that param() refuses. */
static bool given(const char *form, const char *name) {
  size_t l = strlen(name);
  for (const char *p = form; p; p = strchr(p, '&'), p = p ? p + 1 : p) if (!strncmp(p, name, l) && p[l] == '=') return true;
  return false;
}

bool param(const char *form, const char *name, char *dst, size_t size) {
  size_t l = strlen(name), o = 0;
  const char *p = form;
  dst[0] = 0;
  while (p && !(!strncmp(p, name, l) && p[l] == '=')) { p = strchr(p, '&'); if (p) p++; }
  if (!p) return false;
  for (p += l + 1; *p && *p != '&'; p++) {
    char ch = *p == '+' ? ' ' : *p;
    if (*p == '%') {
      int hi = p[1] ? text::hexVal(p[1]) : -1, lo = hi < 0 ? -1 : text::hexVal(p[2]);
      if (lo < 0) { dst[0] = 0; return false; }
      ch = hi << 4 | lo;
      p += 2;
    }
    if (!ch || o + 1 >= size) { dst[0] = 0; return false; }
    dst[o++] = ch;
  }
  dst[o] = 0;
  return true;
}

static bool same(const char *a, const char *b) { // takes equally long for every wrong guess
  size_t n = strlen(b);
  uint8_t d = strlen(a) != n;
  for (size_t i = 0, k = 0; i < n; i++) { d |= a[k] ^ b[i]; if (a[k]) k++; }
  return !d && n;
}

bool Guard::login(const char *given, const char *password, uint32_t now, uint32_t who) {
  if (locked(now, who)) return false;
  Tries *mine = nullptr, *spare = tries; // an unused place, otherwise the oldest
  for (auto &t : tries) {
    if (t.fails && t.who == who) mine = &t;
    if (spare->fails && (!t.fails || now - t.at > now - spare->at)) spare = &t;
  }
  if (same(given, password)) { if (mine) mine->fails = 0; return true; }
  if (!mine) { mine = spare; mine->who = who; mine->fails = 0; }
  if (mine->fails < 5) mine->fails++;
  mine->at = now;
  return false;
}
bool Guard::knows(const char *cookie) const { return token[0] && same(cookie, token); }

bool Guard::hostOk(const char *host, const char *address) {
  size_t n = strcspn(host, ":");
  auto is = [&](const char *t) { return *t && strlen(t) == n && !strncasecmp(host, t, n); };
  return is(address) || is("meshcore.local");
}

// ------------------------------------------------------------------ names of conversations
/** Tells two channels in the same place apart without giving their key away. */
uint32_t Api::tag(const uint8_t *secret) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < 16; i++) h = (h ^ secret[i]) * 16777619u;
  return h;
}

void Api::chatId(Json &j, bool channel, int slot, const uint8_t *key) {
  if (channel) j.f("\"c%d-%08x\"", slot, (unsigned)tag(key));
  else j.hex(key, 32);
}

bool Api::find(const char *id, Target &t) {
  memset(&t, 0, sizeof t);
  if (*id == 'c' && strchr(id, '-')) {
    Channel ch;
    t.channel = true;
    t.slot = atoi(id + 1);
    if (t.slot < 0 || t.slot >= b.channelSlots() || !b.channel(t.slot, ch) || strtoul(strchr(id, '-') + 1, nullptr, 16) != tag(ch.secret)) return false;
    memcpy(t.key, ch.secret, 16);
    text::copy(t.name, sizeof t.name, ch.name);
    return true;
  }
  if (text::unhex(t.key, 32, id) != 32) return false;
  text::hex(t.name, t.key, 4);
  int n = b.contacts();
  for (int i = 0; i < n; i++) if (b.contact(i, c) && !memcmp(c.key, t.key, 32)) { t.type = c.type; text::copy(t.name, sizeof t.name, c.name); return true; }
  return b.chats().find(false, t.key);
}

// ------------------------------------------------------------------ answers
bool Api::get(const char *path, const char *query, Sink &out) {
  Json j(out);
  if (!strcmp(path, "/api/state")) state(j);
  else if (!strcmp(path, "/api/chat")) chat(query, j);
  else if (!strcmp(path, "/api/contacts")) contacts(j);
  else if (!strcmp(path, "/api/heard")) heard(j);
  else if (!strcmp(path, "/api/settings")) settings(j);
  else if (!strcmp(path, "/api/log")) return log(query, j, out);
  else return false;
  return true;
}

void Api::state(Json &j) {
  b.status(st);
  b.settings(s);
  int p = radio::presetOf(s.freq, s.bw, s.sf, s.cr);
  j.raw("{\"version\":").str(st.version).f(",\"now\":%u,\"clock\":%d,\"sure\":%d,\"tz\":%d,\"name\":", (unsigned)b.now(), text::clockSet(b.now()), st.clockSure, s.tz).str(s.name).raw(",\"key\":").hex(st.key, 32);
  j.f(",\"battery\":%d,\"mv\":%u,\"gps\":%d,\"fix\":%d,\"sats\":%d,\"lat\":", st.battery, st.millivolts, st.gpsOn, st.gpsFix, st.satellites).num(st.lat, 6).raw(",\"lon\":").num(st.lon, 6);
  j.f(",\"link\":%d,\"app\":%d,\"address\":", (int)st.link, st.phone).str(st.address);
  j.raw(",\"radio\":{\"preset\":").str(p < 0 ? "" : radio::PRESETS[p].name).raw(",\"freq\":").num(s.freq, 3).raw(",\"bw\":").num(s.bw, 2).f(",\"sf\":%u,\"cr\":%u,\"power\":%d,\"noise\":%d}", s.sf, s.cr, s.power, st.noise);
  j.f(",\"rx\":%u,\"tx\":%u,\"bad\":%u,\"air\":%u,\"up\":%u,\"ram\":%u,\"rev\":%u,\"nodes\":%d", (unsigned)st.received, (unsigned)st.sent, (unsigned)st.errors, (unsigned)st.airtimeTx, (unsigned)st.uptime, (unsigned)st.freeRam, (unsigned)b.chats().rev(), b.contacts());

  const Trace &t = b.trace();
  j.f(",\"trace\":{\"state\":%u,\"key\":", t.state).hex(t.key, 32).f(",\"ms\":%u,\"hops\":[", (unsigned)t.ms);
  for (int i = 0; i < t.hops && (i + 1) * t.hashSize <= (int)sizeof t.hash; i++) { if (i) j.raw(","); j.hex(t.hash + i * t.hashSize, t.hashSize); }
  j.raw("],\"snr\":[");
  if (t.state == 2) for (int i = 0; i <= t.hops && i < 17; i++) j.f("%s%.2f", i ? "," : "", t.snr4[i] / 4.0);
  j.raw("]},\"chats\":[");

  bool first = true;
  auto item = [&](bool channel, int slot, const uint8_t *key, const char *name, int type, const chat::Chat *h, bool muted) {
    j.raw(first ? "{\"id\":" : ",{\"id\":");
    first = false;
    chatId(j, channel, slot, key);
    j.f(",\"ch\":%d,\"type\":%d,\"muted\":%d,\"name\":", channel, type, muted).str(name);
    if (h) j.f(",\"unread\":%u,\"mention\":%d,\"time\":%u,\"order\":%u,\"out\":%d,\"state\":%d,\"repeats\":%u,\"text\":", h->unread, h->mention, (unsigned)h->time, (unsigned)h->touched, h->out, (int)h->state, h->repeats).str(h->preview);
    j.raw("}");
    j.breathe();
  };
  Channel ch;
  for (int i = 0; i < b.channelSlots() && j.alive; i++) if (b.channel(i, ch)) item(true, i, ch.secret, ch.name, 0, b.chats().find(true, ch.secret), b.muted(ch.secret));
  for (int i = 0; i < chat::Store::CHATS && j.alive; i++) {
    const chat::Chat *h = b.chats().at(i);
    if (!h || h->channel) continue;
    char id[65];
    Target who;
    text::hex(id, h->key, 32);
    find(id, who);
    item(false, 0, h->key, who.name, who.type, h, false);
  }
  j.raw("]}");
}

void Api::chat(const char *query, Json &j) {
  char id[72], n[12];
  Target t;
  if (!param(query, "id", id, sizeof id) || !find(id, t)) { j.raw("{\"gone\":1}"); return; }
  param(query, "before", n, sizeof n);
  b.settings(s);
  b.chats().read(t.channel, t.key, strtoul(n, nullptr, 10), page);
  j.f("{\"rev\":%u,\"max\":%d,\"older\":%u,\"name\":", (unsigned)b.chats().rev(), 160 - (t.channel ? (int)strlen(s.name) + 2 : 0), page.older && page.count() ? (unsigned)page.at(0) : 0).str(t.name).raw(",\"list\":[");
  for (int i = 0; i < page.count() && j.alive; i++) {
    const chat::Message &m = page.msg(i);
    uint8_t attempt = 0, total = 0;
    bool busy = m.out && m.id && b.sending(m.id, attempt, total);
    j.f("%s{\"at\":%u,\"out\":%d,\"time\":%u,\"state\":%d,\"rtt\":%u,\"rssi\":%d,\"snr\":%.2f", i ? "," : "", (unsigned)page.at(i), m.out, (unsigned)m.time, busy ? (int)chat::State::Sending : (int)m.state, m.rtt, m.rssi, m.snr4 / 4.0);
    if (busy) j.f(",\"try\":%u,\"of\":%u", attempt, total);
    int size = m.out ? 3 : m.hashSize, hops = m.hops;
    if (size) {
      j.f(",\"hops\":%d,\"via\":[", hops);
      for (int k = 0; k < hops && (k + 1) * size <= chat::VIA_MAX; k++) {
        const uint8_t *h = m.via + k * size;
        int len = size;
        if (m.out) while (len > 1 && !h[len - 1]) len--; // stored with zeros behind
        if (k) j.raw(",");
        j.hex(h, len);
      }
      j.raw("]");
    }
    j.raw(",\"text\":").str(m.text).raw("}");
  }
  j.raw("]}");
}

void Api::contacts(Json &j) {
  Advert a;
  b.status(st);
  j.raw("[");
  bool first = true;
  for (int i = 0; i < b.contacts() && j.alive; i++) {
    if (!b.contact(i, c)) continue;
    if (!st.clockSure && !b.advert(c.key, a)) c.heard = 0; // how long ago is not known
    j.raw(first ? "{\"key\":" : ",{\"key\":").hex(c.key, 32).raw(",\"name\":").str(c.name).f(",\"type\":%u,\"fav\":%d,\"heard\":%u", c.type, c.fav, (unsigned)c.heard);
    first = false;
    if (geo::valid(c.lat6 / 1e6, c.lon6 / 1e6)) j.raw(",\"lat\":").num(c.lat6 / 1e6, 6).raw(",\"lon\":").num(c.lon6 / 1e6, 6);
    auto route = [&](const char *name, uint8_t len, const uint8_t *path, size_t room) {
      size_t hops = len & 63, size = (len >> 6) + 1;
      j.f(",\"%s\":[", name);
      for (size_t k = 0; k < hops && (k + 1) * size <= room; k++) { if (k) j.raw(","); j.hex(path + k * size, size); }
      j.raw("]");
    };
    if (c.pathLen != 0xFF) route("route", c.pathLen, c.path, sizeof c.path);
    if (b.advert(c.key, a)) { route("came", a.pathLen, a.path, sizeof a.path); j.f(",\"came_hops\":%u", a.pathLen & 63); }
    j.raw("}");
    j.breathe();
  }
  j.raw("]");
}

void Api::heard(Json &j) {
  uint32_t now = b.ms();
  auto age = [&](uint32_t t) { return (int32_t)(now - t) < 0 ? 0u : (unsigned)((now - t) / 1000); }; // it may have been heard while sending
  uint8_t idx[radio::HeardTable::MAX];
  b.settings(s);
  b.feed().step(now);
  auto &table = b.heard();
  int n = table.sorted(idx);
  j.raw("{\"stations\":[");
  for (int i = 0; i < n && j.alive; i++) {
    const radio::Station &x = table.at(idx[i]);
    j.raw(i ? ",{\"key\":" : "{\"key\":").hex(x.key, x.len).f(",\"relay\":%d,\"rssi\":%d,\"best\":%d,\"snr\":%.2f,\"bars\":%d,\"age\":%u,\"count\":%u", x.relay, x.rssi, x.best, x.snr4 / 4.0, radio::bars(x.snr4 / 4.0f, s.sf), age(x.last), (unsigned)x.count);
    if (x.answered) j.f(",\"back\":%.2f", x.back4 / 4.0);
    j.raw(",\"history\":[");
    for (int k = 0; k < x.histCount; k++) j.f("%s%.1f", k ? "," : "", x.hist[k] / 4.0);
    j.raw("]}");
    j.breathe();
  }
  j.raw("],\"packets\":[");
  auto &feed = b.feed();
  uint32_t top = feed.all();
  for (int i = 0; i < feed.count() && j.alive; i++) {
    int k = i + (int)(feed.all() - top); // more may have come while sending
    if (k >= feed.count()) break;
    const radio::PacketNote &p = feed.latest(k);
    j.f("%s{\"n\":%u,\"age\":%u,\"type\":\"%s\",\"hops\":%u,\"len\":%u,\"flood\":%d,\"rssi\":%d,\"snr\":%.2f,\"relay\":%d,\"from\":", i ? "," : "", (unsigned)(top - i), age(p.ms), radio::typeName(p.type), p.hops, p.len, p.flood, p.rssi, p.snr4 / 4.0, p.from.relay).hex(p.from.key, p.from.len).raw("}");
    j.breathe();
  }
  j.raw("],\"minutes\":["); // the current one last
  for (int i = radio::Feed::MINUTES - 1; i >= 0; i--) j.f("%u%s", feed.inMinute(i), i ? "," : "");
  j.raw("]}");
}

void Api::settings(Json &j) {
  b.settings(s);
  j.raw("{\"name\":").str(s.name).f(",\"position\":%d,\"tz\":%d,\"freq\":", s.sharePosition, s.tz).num(s.freq, 3).raw(",\"bw\":").num(s.bw, 2);
  j.f(",\"sf\":%u,\"cr\":%u,\"power\":%d,\"hash\":%u,\"scope\":", s.sf, s.cr, s.power, s.hashSize).str(s.scope);
  j.f(",\"brightness\":%u,\"off\":%u,\"light\":%d,\"wake\":%d,\"volume\":%u,\"clicks\":%d,\"link\":%d,\"ssid\":", s.brightness, s.screenOff, s.light, s.wake, s.volume, s.clicks, (int)s.link).str(s.ssid);
  // passwords are never shown here
  j.f(",\"has_password\":%d,\"apps\":%d,\"gps\":%d,\"sleep\":%d,\"autoadd\":%d,\"refresh\":%d,\"log\":%d,\"presets\":[", s.password[0] != 0, s.apps, s.gps, s.sleep, s.autoAdd, s.refresh, s.log);
  for (int i = 0; i < radio::PRESET_COUNT; i++) {
    const radio::Preset &p = radio::PRESETS[i];
    j.raw(i ? ",{\"name\":" : "{\"name\":").str(p.name).raw(",\"freq\":").num(p.freq, 3).raw(",\"bw\":").num(p.bw, 2).f(",\"sf\":%u,\"cr\":%u,\"hash\":%u}", p.sf, p.cr, p.hash);
  }
  j.raw("]}");
}

/** The names of the files, or with day=... one of them as it is on the card. */
bool Api::log(const char *query, Json &j, Sink &out) {
  chat::Files &files = b.logs();
  char day[24], path[80];
  if (!query[0]) {
    struct Names { Json &j; bool any; } names{ j, false };
    j.raw("{\"files\":[");
    files.list(RadioLog::FOLDER, [](void *arg, const char *name) {
      auto &n = *(Names *)arg;
      if (const char *slash = strrchr(name, '/')) name = slash + 1;
      if (!RadioLog::isName(name)) return;
      if (n.any) n.j.raw(",");
      n.j.str(name);
      n.any = true;
    }, &names);
    j.raw("]}");
    return true;
  }
  if (!param(query, "day", day, sizeof day) || !RadioLog::isName(day)) return false;
  snprintf(path, sizeof path, "%s/%s", RadioLog::FOLDER, day);
  if (files.size(path) < 0) return false;
  char piece[512];
  int n;
  for (uint32_t at = 0; (n = files.read(path, at, piece, sizeof piece)) > 0; at += n) if (!out.send(piece, n)) break; // the radio works in between
  return true;
}

// ------------------------------------------------------------------ actions
static bool readable(const char *t) { // whole characters, no control codes
  for (size_t l; *t; t += l) { l = text::charLen(t); uint32_t u = text::codeAt(t, l); if (u < 32 || u == 127 || u == 0xFFFD) return false; }
  return true;
}
static bool blank(const char *t) { while (*t == ' ') t++; return !*t; }

const char *Api::act(const char *form) {
  static const char FAILED[] = "Sending failed, try again in a moment";
  char a[16], id[72], v[200];
  Target t;
  if (!param(form, "do", a, sizeof a)) return "What?";
  auto is = [&](const char *x) { return !strcmp(a, x); };

  if (is("advert")) { param(form, "far", v, sizeof v); return b.sendAdvert(v[0] == '1') ? nullptr : FAILED; }
  if (is("discover")) return b.discover() ? nullptr : FAILED;
  if (is("settings")) return change(form);
  if (is("restart")) { b.restart(); return nullptr; }
  if (is("clock")) {
    if (!param(form, "time", v, sizeof v) || strtoul(v, nullptr, 10) < text::CLOCK_OK) return "Not a time";
    b.setClock(strtoul(v, nullptr, 10));
    return nullptr;
  }
  if (is("add")) {
    char name[33], key[40];
    uint8_t secret[16];
    if (!param(form, "name", name, 32) || blank(name) || !readable(name)) return "The channel needs a name of up to 31 bytes";
    bool fits = param(form, "secret", key, sizeof key) || !given(form, "secret");
    if (name[0] == '#') b.hashtagSecret(name, secret);
    else if (fits && !key[0]) b.hashtagSecret("", secret); // a new random one
    else if (!fits || text::unhex(secret, 16, key) != 16) return "The key has 32 digits 0-9, a-f";
    Channel ch;
    for (int i = 0; i < b.channelSlots(); i++) if (b.channel(i, ch) && !memcmp(ch.secret, secret, 16)) return "You already have this channel";
    return b.addChannel(name, secret) ? nullptr : "No free place for a channel";
  }

  if (!param(form, "id", id, sizeof id) || !find(id, t)) return "It is not there any more";
  if (is("read")) { b.chats().markRead(t.channel, t.key); return nullptr; }
  if (is("clear")) { b.chats().forget(t.channel, t.key); return nullptr; }
  if (is("send")) {
    b.settings(s);
    size_t max = 160 - (t.channel ? strlen(s.name) + 2 : 0);
    if (!param(form, "text", v, sizeof v) || blank(v) || !readable(v)) return "Nothing to send, or too long";
    if (strlen(v) > max) return "The message is too long";
    if (!t.channel && t.type != 1 && t.type != 3) return "Not in your contacts";
    return (t.channel ? b.sendChannel(t.slot, v) : b.sendDirect(t.key, v)) ? nullptr : "Still busy sending, try again in a moment";
  }
  if (is("mute")) { param(form, "on", v, sizeof v); if (!t.channel) return "Only channels can be muted"; b.setMuted(t.key, v[0] == '1'); return nullptr; }
  if (t.channel) return is("remove") && b.removeChannel(t.slot) ? nullptr : "That did not work";
  if (is("remove")) return b.removeContact(t.key) ? nullptr : "That did not work";
  if (is("ping")) return b.startTrace(t.key) ? nullptr : FAILED;
  if (is("route")) { b.forgetRoute(t.key); return nullptr; }
  if (is("star")) { param(form, "on", v, sizeof v); b.setFavourite(t.key, v[0] == '1'); return nullptr; }
  if (is("login")) { if (!param(form, "password", v, 16)) return "The password has at most 15 characters"; return b.login(t.key, v) ? nullptr : FAILED; }
  return "What?";
}

/** Only what the form names is changed. Everything is checked before anything is used. */
const char *Api::change(const char *form) {
  char v[80];
  const char *bad = nullptr;
  b.settings(s);
  auto given = [&](const char *name) { return web::given(form, name); };
  auto number = [&](const char *name, double lo, double hi, auto &dst) {
    if (!given(name)) return;
    char *e;
    double x = param(form, name, v, sizeof v) ? strtod(v, &e) : NAN;
    if (!(x >= lo && x <= hi) || e == v || *e) bad = name;
    else dst = (typename std::remove_reference<decltype(dst)>::type)x;
  };
  auto words = [&](const char *name, char *dst, size_t size, size_t least) {
    if (!given(name)) return;
    if (!param(form, name, v, size) || !readable(v) || (strlen(v) < least)) bad = name;
    else strcpy(dst, v);
  };
  words("name", s.name, sizeof s.name, 1);
  if (given("name") && blank(s.name)) bad = "name";
  number("position", 0, 1, s.sharePosition);
  number("tz", -12, 14, s.tz);
  number("freq", 860, 928, s.freq);
  number("bw", 7.8, 500, s.bw);
  number("sf", 5, 12, s.sf);
  number("cr", 5, 8, s.cr);
  number("power", -9, 22, s.power);
  number("hash", 1, 3, s.hashSize);
  words("scope", s.scope, sizeof s.scope, 0);
  if (s.scope[0] == '#') memmove(s.scope, s.scope + 1, strlen(s.scope)); // the sign is added when the key is made
  number("brightness", 1, 10, s.brightness);
  number("off", 0, 3600, s.screenOff);
  number("light", 0, 1, s.light);
  number("wake", 0, 1, s.wake);
  number("volume", 0, 10, s.volume);
  number("clicks", 0, 1, s.clicks);
  words("ssid", s.ssid, sizeof s.ssid, 0);
  words("password", s.password, sizeof s.password, 0);
  if (given("password") && s.password[0] && strlen(s.password) < 8) bad = "password";
  words("webkey", s.webKey, sizeof s.webKey, 8);
  if (given("webkey")) for (const char *p = s.webKey; *p; p++) if (*p <= 32 || *p > 126) bad = "webkey"; // phones have to accept it for the hotspot
  int link = (int)s.link;
  number("link", 0, 2, link);
  s.link = (Link)link;
  if ((given("link") || given("ssid")) && s.link == Link::WiFi && !s.ssid[0]) bad = "ssid";
  number("apps", 0, 1, s.apps);
  number("gps", 0, 1, s.gps);
  number("sleep", 0, 1, s.sleep);
  number("autoadd", 0, 1, s.autoAdd);
  number("refresh", 0, 1, s.refresh);
  number("log", 0, 1, s.log);
  static const float BW[] = { 7.8f, 10.4f, 15.6f, 20.8f, 31.25f, 41.7f, 62.5f, 125, 250, 500 };
  bool known = false;
  for (float x : BW) if (fabsf(x - s.bw) < 0.05f) { s.bw = x; known = true; }
  if (given("bw") && !known) bad = "bw";
  if (bad) {
    static char t[40];
    snprintf(t, sizeof t, "Please check: %s", bad);
    return t;
  }
  b.apply(s, true);
  return nullptr;
}

} // namespace web
