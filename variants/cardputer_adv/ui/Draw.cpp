#include "App.h"
#include "core/geo.h"
#include "core/presets.h"

#include <algorithm>
#include <lgfx/utility/lgfx_qrcode.h>

using namespace gfx;

static constexpr int TOP = 18; // height of the header
static constexpr int ACTIONS = 8;
#define DOT " \xC2\xB7 "

void App::draw() {
  clear(canvas);
  switch (page()) {
    case Page::Chats: drawChats(); break;
    case Page::Nodes: drawNodes(); break;
    case Page::Heard: drawHeard(); break;
    case Page::Live: drawLive(); break;
    case Page::Status: drawStatus(); break;
    case Page::Chat: drawChat(); break;
    case Page::Message: drawMessage(); break;
    case Page::Node: drawNode(); break;
    case Page::Qr: drawQr(); break;
    case Page::Menu: drawMenu(); break;
    case Page::Settings: drawSettings(); break;
    case Page::Pick: drawPick(); break;
    case Page::Edit: drawEdit(); break;
    case Page::Confirm: drawConfirm(); break;
    case Page::Legend: drawLegend(); break;
    case Page::Wifi: drawWifi(); break;
  }
  if (toastOn) drawToast();
}

void App::header(const char *title, const char *side) {
  char t[24];
  Status st;
  b.status(st);
  cover(0, TOP - 1);
  canvas.fillRect(0, 0, W, TOP - 1, (uint32_t)BAR);
  int x = W - 25;
  battery(canvas, x, 4, st.battery, st.usb);
  text::when(t, sizeof t, b.now(), b.now(), s.tz);
  if (t[0]) x -= 5 + put(canvas, S, x - 4, 13, st.clockSure ? t : "--:--", st.clockSure ? TXT : DIM, 60, RIGHT);
  if (st.phone || st.link != Link::Bluetooth) { x -= 14; icon(canvas, st.link == Link::Bluetooth ? PHONE : WIFI, x, 3, st.phone ? GOOD : st.address[0] ? DIM : WARN); }
  if (depth == 0) {
    if (s.sleep) { x -= 14; icon(canvas, MOON, x, 3, DIM); }
    if (!s.volume) { x -= 14; icon(canvas, MUTE, x, 3, DIM); }
    if (st.gpsOn) { x -= 14; icon(canvas, SAT, x, 3, st.gpsFix ? GOOD : WARN); }
    int used = put(canvas, M, 5, 13, title, TXT, x - 50);
    for (int i = 0; i < TABS; i++) {
      bool unread = i == 0 && tab && anyUnread();
      int dx = 5 + used + 9 + i * 8;
      if (i == tab) canvas.fillRect(dx - 1, 6, 6, 6, (uint32_t)ACC);
      else canvas.fillRect(dx, 7, 4, 4, (uint32_t)(unread ? WARN : FAINT));
    }
  } else {
    if (side) x -= 8 + put(canvas, XS, x - 5, 13, side, DIM, 90, RIGHT);
    put(canvas, M, 5, 13, title, TXT, x - 12);
  }
}

void App::splash(const char *note, bool problem) {
  char t[160];
  Line l[4];
  clear(canvas);
  put(canvas, L, W / 2, problem ? 28 : 52, "MeshCore Plus", problem ? TXT : ACC, W, CENTER);
  text::drawable(t, sizeof t, note);
  int n = wrap(canvas, problem ? M : S, t, W - 24, l, 4);
  for (int i = 0; i < n; i++) line(canvas, problem ? M : S, 12, (problem ? 54 : 84) + i * 18, t, l[i], problem ? WARN : DIM);
  dirty = true;
}

void App::drawToast() {
  char t[200];
  Line l[2];
  text::drawable(t, sizeof t, toastText);
  int n = wrap(canvas, S, t, W - 22, l, 2), h = 6 + n * 16;
  cover(21, h);
  canvas.fillRoundRect(4, 21, W - 8, h, 4, (uint32_t)BAR);
  canvas.drawRoundRect(4, 21, W - 8, h, 4, (uint32_t)toastColor);
  for (int i = 0; i < n; i++) line(canvas, S, 11, 35 + i * 16, t, l[i], TXT);
}

void App::emptyNote(const char *big, const char *small) {
  char t[160];
  Line l[4];
  put(canvas, L, W / 2, 62, big, DIM, W - 10, CENTER);
  text::drawable(t, sizeof t, small);
  int n = wrap(canvas, S, t, W - 24, l, 4);
  for (int i = 0; i < n; i++) {
    char one[96];
    snprintf(one, sizeof one, "%.*s", l[i].len, t + l[i].at);
    put(canvas, S, W / 2, 84 + i * 16, one, DIM, W, CENTER);
  }
}

void App::scrollbar(int count, int visible, int top, int y0, int h) {
  if (count <= visible) return;
  int bar = std::max(8, h * visible / count);
  canvas.fillRect(W - 2, y0, 2, h, (uint32_t)BAR);
  canvas.fillRect(W - 2, y0 + (h - bar) * top / (count - visible), 2, bar, (uint32_t)DIM);
}

// ------------------------------------------------------------------ tabs
void App::drawChats() {
  buildRows();
  auto key = [&](int i, uint8_t *k) { chatRowKey(i, k); };
  follow(chatsPos, rowCount, key, false);
  moveIn(chatsPos, rowCount, 4, 0);
  hold(chatsPos, rowCount, key);
  header("Chats");
  auto &st = b.chats();
  if (!rowCount) { emptyNote("No chats yet", "Opt opens the menu: add a channel, or pick a person in Nodes"); return; }
  static Contact ct;
  for (int i = 0; i < 4 && chatsPos.top + i < rowCount; i++) {
    int r = rows[chatsPos.top + i], y = TOP + i * 29;
    if (chatsPos.top + i == chatsPos.sel) canvas.fillRect(0, y, W - 3, 29, (uint32_t)SEL);
    chat::Chat *c = nullptr;
    char name[40] = "", t[80], when[16] = "";
    Icon ic = HASH;
    bool quiet = false;
    if (r >= 0) {
      Channel ch;
      if (!b.channel(r, ch)) continue;
      text::copy(name, sizeof name, ch.name);
      c = st.find(true, ch.secret);
      quiet = b.muted(ch.secret);
    } else {
      c = st.at(-1 - r);
      if (!c) continue;
      ic = PERSON;
      uint8_t full[32];
      if (b.match(c->key, 32, false, name, sizeof name, full) != 1) text::hex(name, c->key, 4);
      else for (int k = 0; k < b.contacts(); k++) if (b.contact(k, ct) && !memcmp(ct.key, c->key, 32)) { ic = typeIcon(ct.type); break; }
    }
    icon(canvas, ic, 5, y + 3, nameColor(name));
    int right = W - 7;
    if (c) text::when(when, sizeof when, c->time, b.now(), s.tz);
    if (when[0]) right -= 6 + put(canvas, S, right, y + 12, when, DIM, 80, RIGHT);
    if (quiet) { right -= 13; icon(canvas, MUTE, right, y + 3, DIM); }
    put(canvas, M, 21, y + 12, name, TXT, right - 21);

    if (!c) { put(canvas, S, 21, y + 26, "No messages", FAINT); continue; }
    int left = 21;
    right = W - 7;
    if (c->unread) {
      snprintf(t, sizeof t, c->unread > 99 ? "99+" : "%u", c->unread);
      int w = std::max(16, width(canvas, S, t) + 7);
      pill(canvas, right - w, y + 13, w, 14, c->mention ? WARN : ACC);
      put(canvas, S, right - w / 2, y + 26, t, BG, w, CENTER);
      right -= w + 5;
    }
    if (c->out) {
      bool ok = c->state == chat::State::Delivered, bad = c->state == chat::State::Failed;
      if (c->repeats && !ok && !bad) snprintf(t, sizeof t, "\xE2\x86\x91%u", c->repeats);
      else snprintf(t, sizeof t, "%s", ok ? "\xE2\x9C\x93" : bad ? "\xE2\x9C\x97" : c->state == chat::State::Sending ? "\xE2\x80\xA6" : "\xE2\x86\x91");
      left += 4 + put(canvas, S, left, y + 26, t, ok || c->repeats ? GOOD : bad ? BAD : DIM);
    }
    text::mentionsPlain(t, sizeof t, c->preview);
    put(canvas, S, left, y + 26, t, c->unread ? TXT : DIM, right - left);
  }
  scrollbar(rowCount, 4, chatsPos.top, TOP, 4 * 29);
}

void App::drawNodes() {
  if (!orderAt || b.ms() - orderAt > (sortBy == Do::SortName ? 30000u : 5000u)) buildNodes();
  auto key = [&](int i, uint8_t *k) { nodeRowKey(i, k); };
  follow(nodesPos, orderCount, key, false);
  moveIn(nodesPos, orderCount, 7, 0);
  hold(nodesPos, orderCount, key);
  char t[48];
  if (filter.empty()) snprintf(t, sizeof t, "%s %d", showOnly == Do::ShowPeople ? "People" : showOnly == Do::ShowRepeaters ? "Repeaters" : showOnly == Do::ShowRooms ? "Rooms" : "Nodes", orderCount);
  else snprintf(t, sizeof t, "%s_ %d", filter.c_str(), orderCount);
  header(t);
  if (!orderCount) {
    if (filter.empty() && showOnly == Do::ShowAll) emptyNote("Nobody yet", "Stations appear here after their first announcement, often within a few hours");
    else emptyNote("No match", "Esc clears the search, Opt changes what is shown");
    return;
  }
  static Contact c;
  Status st;
  b.status(st);
  for (int i = 0; i < 7 && nodesPos.top + i < orderCount; i++) {
    if (!b.contact(order[nodesPos.top + i], c)) continue;
    int y = TOP + i * 16 + 1;
    if (nodesPos.top + i == nodesPos.sel) canvas.fillRect(0, y, W - 3, 16, (uint32_t)SEL);
    icon(canvas, typeIcon(c.type), 5, y + 2, nameColor(c.name));
    text::age(t, sizeof t, b.now() - c.heard);
    if (!text::known(c.heard, b.now()) || b.now() < c.heard) snprintf(t, sizeof t, "-");
    Advert latest;
    if (!st.clockSure && !b.advert(c.key, latest)) snprintf(t, sizeof t, "-"); // how long the device was off is not known
    put(canvas, S, W - 6, y + 13, t, TXT, 40, RIGHT);
    double km;
    if (sortBy == Do::SortDistance && distanceTo(c, km)) geo::distance(t, sizeof t, km);
    else if (c.pathLen == 0xFF) { Advert a; if (b.advert(c.key, a)) hopsText(a.pathLen, t, sizeof t); else t[0] = 0; }
    else hopsText(c.pathLen, t, sizeof t);
    int right = W - 40;
    if (t[0]) right -= 5 + put(canvas, XS, right, y + 12, t, DIM, 60, RIGHT);
    if (c.fav) { right -= 13; icon(canvas, STAR, right, y + 2, WARN); }
    put(canvas, S, 21, y + 13, c.name, TXT, right - 21);
  }
  scrollbar(orderCount, 7, nodesPos.top, TOP, 7 * 16);
}

void App::drawHeard() {
  uint8_t idx[radio::HeardTable::MAX];
  auto &tab = b.heard();
  int n = tab.sorted(idx);
  char t[96], a[16];
  auto key = [&](int i, uint8_t *k) { heardKey(tab.at(idx[i]), k); };
  follow(heardPos, n, key, false);
  moveIn(heardPos, n, 4, 0);
  hold(heardPos, n, key);
  snprintf(t, sizeof t, "Heard %d", n);
  header(t);
  if (!n) {
    snprintf(t, sizeof t, "Listening on %.3f MHz. Enter asks who is nearby", s.freq);
    emptyNote("Silence so far", t);
    return;
  }
  for (int i = 0; i < 4 && heardPos.top + i < n; i++) {
    const radio::Station &st = tab.at(idx[heardPos.top + i]);
    int y = TOP + i * 29;
    uint32_t old = b.ms() - st.last;
    if (heardPos.top + i == heardPos.sel) canvas.fillRect(0, y, W - 3, 29, (uint32_t)SEL);
    int k = radio::bars(st.snr4 / 4.0f, s.sf);
    bars(canvas, 5, y + 3, k, old > 1800000 ? DIM : snrColor(k));
    ago(st.last, a, sizeof a);
    int right = W - 7 - 6 - put(canvas, S, W - 7, y + 12, a, old < 60000 ? GOOD : TXT, 40, RIGHT);
    hashName(st.key, st.len, t, sizeof t, st.relay);
    put(canvas, M, 25, y + 12, t, TXT, right - 25);
    if (st.answered) snprintf(t, sizeof t, "hears you" DOT "%d dBm" DOT "%ux", st.rssi, (unsigned)st.count); // the bars show the SNR
    else snprintf(t, sizeof t, "%d dBm" DOT "SNR %.1f" DOT "%ux", st.rssi, st.snr4 / 4.0, (unsigned)st.count);
    put(canvas, S, 25, y + 26, t, st.answered ? GOOD : DIM, W - 32);
  }
  scrollbar(n, 4, heardPos.top, TOP, 4 * 29);
}

static Color packetColor(uint8_t t) {
  switch (t) {
    case radio::T_ADVERT: return C3;
    case radio::T_GROUP: case radio::T_GROUP_DATA: return ACC;
    case radio::T_TEXT: return GOOD;
    case radio::T_ACK: case radio::T_PATH: case radio::T_MULTI: return DIM;
    case radio::T_TRACE: case radio::T_CONTROL: return C2;
    default: return C1;
  }
}

void App::drawLive() {
  auto &f = b.feed();
  f.step(b.ms());
  header("Live");
  uint32_t top = 1;
  for (int i = 0; i < radio::Feed::MINUTES; i++) top = std::max<uint32_t>(top, f.inMinute(i));
  const int base = 42, h = 22;
  for (int i = 0; i < radio::Feed::MINUTES; i++) {
    int v = f.inMinute(i), x = W - 8 - i * 8, bar = v ? std::max<int>(2, v * h / top) : 1;
    canvas.fillRect(x, base - bar, 7, bar, (uint32_t)(v ? i ? ACC : GOOD : BAR));
  }
  char t[64];
  snprintf(t, sizeof t, "%u packet%s in 30 min" DOT "peak %u/min", (unsigned)f.lastHalfHour(), f.lastHalfHour() == 1 ? "" : "s", (unsigned)(f.lastHalfHour() ? top : 0));
  put(canvas, XS, 5, 52, t, DIM, W - 10);
  if (!f.count()) { put(canvas, S, W / 2, 92, "Every packet the radio", DIM, W, CENTER); put(canvas, S, W / 2, 108, "receives shows up here", DIM, W, CENTER); return; }
  for (int i = 0; i < 5 && i < f.count(); i++) {
    const auto &p = f.latest(i);
    int y = 67 + i * 16;
    ago(p.ms, t, sizeof t);
    put(canvas, XS, 22, y, t, DIM, 22, RIGHT);
    put(canvas, S, 26, y, radio::typeName(p.type), packetColor(p.type), 66);
    if (p.from.len) hashName(p.from.key, p.from.len, t, sizeof t, p.from.relay);
    else snprintf(t, sizeof t, p.flood ? "unknown" : "routed");
    put(canvas, S, 95, y, t, p.from.len ? TXT : FAINT, 84);
    if (p.flood) hopsText(p.hops, t, sizeof t); else t[0] = 0;
    put(canvas, XS, 213, y, t, DIM, 34, RIGHT);
    snprintf(t, sizeof t, "%.0f", p.snr4 / 4.0);
    put(canvas, S, W - 5, y, t, snrColor(radio::bars(p.snr4 / 4.0f, s.sf)), 28, RIGHT);
  }
}

// ------------------------------------------------------------------ text pages
void App::paraBegin(int bottom) {
  paraBottom = bottom;
  if (textHeight) textScroll = std::min(textScroll, std::max(0, textHeight - (bottom - TOP)));
  paraY = TOP + 2 - textScroll;
  canvas.setClipRect(0, TOP, W, bottom - TOP);
}

void App::para(const char *label, const char *t, Color c, const Font &f) {
  char d[420];
  Line l[24];
  text::drawable(d, sizeof d, t);
  int x = label ? 66 : 6, step = &f == &L ? 26 : 16;
  int n = wrap(canvas, f, d, W - x - 8, l, 24);
  if (label && paraY > TOP - 16 && paraY < paraBottom) put(canvas, S, 6, paraY + 13, label, DIM, 58);
  for (int i = 0; i < n; i++, paraY += step) {
    if (paraY > TOP - step && paraY < paraBottom) line(canvas, f, x, paraY + step - 3, d, l[i], c);
  }
  paraY += 1;
}

void App::paraEnd() {
  canvas.clearClipRect();
  int h = paraY + textScroll - TOP + 3, view = paraBottom - TOP;
  bool moved = h != textHeight && textScroll > std::max(0, h - view);
  textHeight = h;
  if (moved) dirty = true; // the page got shorter, draw it again in place
  scrollbar(h, view, textScroll, TOP, view);
}

void App::drawStatus() {
  Status st;
  char t[160], u[40];
  b.status(st);
  b.settings(s);
  header("Status");
  paraBegin(H);
  para(nullptr, s.name, nameColor(s.name), M);
  int p = radio::presetOf(s.freq, s.bw, s.sf, s.cr);
  snprintf(t, sizeof t, "%s%s%.3f MHz SF%u BW%g CR%u, %d dBm", p < 0 ? "" : radio::PRESETS[p].name, p < 0 ? "" : ": ", s.freq, s.sf, s.bw, s.cr, s.power);
  para("Radio", t);
  snprintf(t, sizeof t, "%u in, %u out, %u bad since the start", (unsigned)st.received, (unsigned)st.sent, (unsigned)st.errors);
  para("Packets", t);
  if (st.link != Link::Bluetooth) snprintf(t, sizeof t, "%s %s%s", st.link == Link::Hotspot ? "hotspot" : "Wi-Fi", st.address[0] ? st.address : "connecting...", st.phone ? ", app connected" : "");
  else if (st.phone) snprintf(t, sizeof t, "connected over Bluetooth");
  else snprintf(t, sizeof t, "Bluetooth, PIN %06u", (unsigned)st.pin);
  para("Phone", t, st.phone ? GOOD : TXT);
  if (!st.gpsOn) snprintf(t, sizeof t, "off");
  else if (st.gpsFix) snprintf(t, sizeof t, "%.5f, %.5f" DOT "%d sat", st.lat, st.lon, st.satellites);
  else snprintf(t, sizeof t, "searching" DOT "%d sat", st.satellites);
  para("GPS", t, st.gpsOn && !st.gpsFix ? WARN : TXT);
  snprintf(t, sizeof t, "%d%%" DOT "%.2f V%s", st.battery, st.millivolts / 1000.0, st.usb ? DOT "USB" : "");
  para("Battery", t);
  text::age(u, sizeof u, st.uptime);
  snprintf(t, sizeof t, "%s" DOT "sent for %u s", u, (unsigned)st.airtimeTx);
  para("Uptime", t);
  snprintf(t, sizeof t, "%d dBm" DOT "%u KB free", st.noise, (unsigned)(st.freeRam / 1024));
  para("Noise", t);
  text::hex(u, st.key, 8);
  para("Key", u);
  para("Version", st.version);
  paraEnd();
}

void App::drawActions() {
  if (!itemCount) return;
  const int y = H - 18;
  canvas.fillRect(0, y, W, 18, (uint32_t)BAR);
  int x = 4, ws[ACTIONS], total = 4;
  for (int i = 0; i < itemCount && i < ACTIONS; i++) total += (ws[i] = width(canvas, S, items[i].label) + 12) + 3;
  if (total > W) {
    int end = 4;
    for (int i = 0; i <= action; i++) end += ws[i] + 3;
    if (end + 20 > W) x -= std::min(total - W, end + 20 - W);
  }
  for (int i = 0; i < itemCount && i < ACTIONS; i++) {
    if (i == action) pill(canvas, x, y + 1, ws[i], 16, ACC);
    put(canvas, S, x + ws[i] / 2, y + 14, items[i].label, i == action ? BG : DIM, ws[i], CENTER);
    x += ws[i] + 3;
  }
}

void App::drawNode() {
  static Contact c;
  bool known = false;
  if (nodeKeyLen == 32) for (int i = 0; i < b.contacts() && !known; i++) known = b.contact(i, c) && !memcmp(c.key, nodeKey, 32);
  char t[420], u[200], a[16];
  if (known) text::copy(t, sizeof t, c.name);
  else hashName(nodeKey, std::min<int>(nodeKeyLen, 4), t, sizeof t, nodeRelay);
  header(t, known ? typeName(c.type) : "Not in contacts");
  nodeActions(known ? &c : nullptr);
  paraBegin(itemCount ? H - 18 : H);

  const radio::Station *st = b.heard().find(nodeKey, std::min<int>(nodeKeyLen, 6));
  if (st) {
    ago(st->last, a, sizeof a);
    snprintf(t, sizeof t, "%s ago" DOT "%d dBm" DOT "SNR %.1f" DOT "%u packet%s", a, st->rssi, st->snr4 / 4.0, (unsigned)st->count, st->count == 1 ? "" : "s");
    int k = radio::bars(st->snr4 / 4.0f, s.sf);
    para("Heard", t, snrColor(k));
    if (st->answered) { snprintf(t, sizeof t, "you, with SNR %.1f", st->back4 / 4.0); para("It hears", t, GOOD); }
  } else para("Heard", "never directly since the start", DIM);

  Advert ad;
  if (b.advert(nodeKey, ad)) {
    ago(ad.ms, a, sizeof a);
    int hops = ad.pathLen & 63;
    if (hops) {
      routeText(ad.pathLen, ad.path, sizeof ad.path, u, sizeof u);
      snprintf(t, sizeof t, "%s ago over %d hop%s: %s", a, hops, hops > 1 ? "s" : "", u);
    } else snprintf(t, sizeof t, "%s ago, straight from it", a);
    para("Advert", t);
  }
  if (known) {
    if (!b.advert(nodeKey, ad) && text::known(c.heard, b.now())) { text::when(a, sizeof a, c.heard, b.now(), s.tz); para("Advert", a); }
    if (c.pathLen == 0xFF) para("Route", "unknown, messages go everywhere");
    else if (!(c.pathLen & 63)) para("Route", "direct");
    else { routeText(c.pathLen, c.path, sizeof c.path, t, sizeof t); para("Route", t); }
    double km, deg;
    if (distanceTo(c, km, &deg)) { geo::distance(a, sizeof a, km); snprintf(t, sizeof t, "%s %s", a, geo::compass(deg)); para("Away", t); }
    else if (geo::valid(c.lat6 / 1e6, c.lon6 / 1e6)) { snprintf(t, sizeof t, "%.5f, %.5f", c.lat6 / 1e6, c.lon6 / 1e6); para("Position", t); }
  }
  const Trace &tr = b.trace();
  if (tr.state && !memcmp(tr.key, nodeKey, 32)) {
    if (tr.state == 1) para("Ping", "waiting...", ACC);
    else if (tr.state == 3) para("Ping", "no answer", BAD);
    else {
      size_t o = snprintf(t, sizeof t, "%.1f s, SNR on the way: ", tr.ms / 1000.0);
      for (int i = 0; i <= tr.hops && o < sizeof t - 60; i++) {
        if (i < tr.hops) hashName(tr.hash + i * tr.hashSize, tr.hashSize, u, sizeof u);
        else snprintf(u, sizeof u, "you");
        o += snprintf(t + o, sizeof t - o, "%s%s %.1f", i ? " \xE2\x80\xBA " : "", u, tr.snr4[i] / 4.0);
      }
      para("Ping", t, GOOD);
    }
  }
  text::hex(u, nodeKey, std::min<int>(nodeKeyLen, 16));
  para("Key", u, DIM);
  paraEnd();
  drawActions();
}

void App::drawMessage() {
  const chat::Message &m = picked;
  char t[420], u[200], name[40] = "";
  const char *body = isChannel && !m.out ? text::splitSender(m.text, name, sizeof name) : m.text;
  messageActions();
  header(m.out ? "Your message" : name[0] ? name : chatName);
  paraBegin(H - 18);
  para(nullptr, body);
  paraY += 3;
  text::when(u, sizeof u, m.time, b.now(), s.tz);
  if (!m.id) para(nullptr, "Written by an older version, no details kept", DIM);
  else if (m.out) {
    para("Time", u[0] ? u : "clock not set");
    if (!isChannel) {
      uint8_t at, of;
      const chat::Message *live = &m;
      for (int i = 0; i < b.chats().count(); i++) if (b.chats().msg(i).out && b.chats().msg(i).id == m.id) live = &b.chats().msg(i);
      if (live->state == chat::State::Delivered) { snprintf(t, sizeof t, "yes, confirmed after %.1f s", live->rtt / 10.0); para("Arrived", t, GOOD); }
      else if (b.sending(m.id, at, of)) { snprintf(t, sizeof t, "not yet, try %u of %u", at, of); para("Arrived", t, WARN); }
      else para("Arrived", "no confirmation came back", BAD);
    }
    if (m.hops) {
      size_t o = snprintf(t, sizeof t, "%u station%s: ", m.hops, m.hops > 1 ? "s" : "");
      for (int i = 0; i < m.hops && o < sizeof t - 45; i++) {
        const uint8_t *h = m.via + 3 * i;
        hashName(h, h[2] ? 3 : h[1] ? 2 : 1, u, sizeof u);
        o += snprintf(t + o, sizeof t - o, "%s%s", i ? ", " : "", u);
      }
      para("Relays", t, GOOD);
    } else para("Relays", "nobody we could hear", DIM);
  } else {
    para("Time", u[0] ? u : "clock not set");
    if (m.rssi) {
      snprintf(t, sizeof t, "%d dBm" DOT "SNR %.1f", m.rssi, m.snr4 / 4.0);
      para("Signal", t, snrColor(radio::bars(m.snr4 / 4.0f, s.sf)));
    }
    if (!m.hashSize && m.hops) { snprintf(t, sizeof t, "%u hops, the stations were not kept", m.hops); para("Route", t, DIM); }
    else if (!m.hashSize) para("Route", "a set route, not shown to us", DIM);
    else if (!m.hops) para("Route", "straight from the sender");
    else {
      routeText((m.hashSize - 1) << 6 | m.hops, m.via, sizeof m.via, u, sizeof u);
      snprintf(t, sizeof t, "%u hop%s: %s", m.hops, m.hops > 1 ? "s" : "", u);
      para("Route", t);
    }
  }
  paraEnd();
  drawActions();
}

// ------------------------------------------------------------------ conversation
void App::bubbleText(int i, char *t, size_t n, char *name, size_t nameSize) {
  const chat::Message &m = b.chats().msg(i);
  name[0] = 0;
  const char *body = isChannel && !m.out ? text::splitSender(m.text, name, nameSize) : m.text;
  char plain[chat::TEXT_MAX];
  text::mentionsPlain(plain, sizeof plain, body);
  text::drawable(t, n, plain);
}

void App::bubbleMeta(const chat::Message &m, char *t, size_t n, Color &c) {
  char when[16] = { 0 };
  if (text::known(m.time, b.now())) text::when(when, sizeof when, m.time, m.time, s.tz);
  c = DIM;
  const char *gap = when[0] ? " " : "";
  if (!m.out || !m.id) { snprintf(t, n, "%s", when); return; }
  uint8_t at, of; // not on the card, so after opening the conversation again only the outbox knows
  if (m.state == chat::State::Sent && !isChannel && b.sending(m.id, at, of)) { snprintf(t, n, "%s%stry %u", when, gap, at); c = WARN; return; }
  switch (m.state) {
    case chat::State::Delivered: snprintf(t, n, "%s%s\xE2\x9C\x93", when, gap); c = GOOD; break;
    case chat::State::Failed: snprintf(t, n, "%s%s\xE2\x9C\x97", when, gap); c = BAD; break;
    case chat::State::Sending: snprintf(t, n, "%s%stry %u", when, gap, m.attempt ? m.attempt : 1); c = WARN; break;
    default: if (m.hops) { snprintf(t, n, "%s%s\xE2\x86\x91%u", when, gap, m.hops); c = GOOD; } else snprintf(t, n, "%s%s\xE2\x86\x91", when, gap);
  }
}

static constexpr int BUBBLE = 206, STEP = 16;

App::Bubble App::measure(int i, Line *lines) {
  Bubble r{};
  auto &st = b.chats();
  const chat::Message &m = st.msg(i);
  char t[340], name[33], prev[33], meta[24];
  Color c;
  bubbleText(i, t, sizeof t, name, sizeof name);
  r.lines = wrap(canvas, S, t, BUBBLE - 12, lines, 12);
  bubbleMeta(m, meta, sizeof meta, c);
  r.cut = r.lines == 12 && t[lines[11].at + lines[11].len + strspn(t + lines[11].at + lines[11].len, " ")];
  int mw = meta[0] ? width(canvas, XS, meta) + (strstr(meta, "\xE2\x9C") ? 10 : 6) : 0, last = 0;
  for (int k = 0; k < r.lines; k++) {
    char one[200];
    snprintf(one, sizeof one, "%.*s", lines[k].len, t + lines[k].at);
    last = width(canvas, S, one);
    r.w = std::max(r.w, last);
  }
  if (r.cut) last = r.w = BUBBLE - 12;
  if (last + mw <= BUBBLE - 12) r.w = std::max(r.w, last + mw);
  else { r.metaBelow = true; r.w = std::max(r.w, mw); }
  if (name[0]) {
    r.name = true;
    if (i && !st.msg(i - 1).out) { text::splitSender(st.msg(i - 1).text, prev, sizeof prev); r.name = strcmp(prev, name) != 0; }
    if (r.name) r.w = std::max(r.w, std::min(width(canvas, S, name), BUBBLE - 12));
  }
  int32_t day = (int32_t)(((int64_t)m.time + s.tz * 3600) / 86400);
  int32_t before = i ? (int32_t)(((int64_t)st.msg(i - 1).time + s.tz * 3600) / 86400) : 0;
  r.day = text::known(m.time, b.now()) && day != before && (i || !st.older());
  r.w += 12;
  r.h = r.lines * STEP + 5 + (r.metaBelow ? 11 : 0) + (r.name ? 15 : 0) + (r.day ? 15 : 0) + 3;
  return r;
}

void App::drawBubble(int i, int y, bool selected) {
  auto &st = b.chats();
  const chat::Message &m = st.msg(i);
  Line l[12];
  Bubble r = measure(i, l);
  char t[340], name[33], meta[24];
  Color mc;
  bubbleText(i, t, sizeof t, name, sizeof name);
  bubbleMeta(m, meta, sizeof meta, mc);
  if (r.day) {
    uint32_t today = b.now();
    int32_t ago = (int32_t)(((int64_t)today + s.tz * 3600) / 86400 - ((int64_t)m.time + s.tz * 3600) / 86400);
    char d[24];
    if (ago == 0) snprintf(d, sizeof d, "Today");
    else if (ago == 1) snprintf(d, sizeof d, "Yesterday");
    else { text::when(d, sizeof d, m.time, today, s.tz); if (ago > 0 && ago < 7) d[3] = 0; }
    put(canvas, XS, W / 2, y + 11, d, DIM, 100, CENTER);
    y += 15;
  }
  int h = r.h - (r.day ? 15 : 0) - 3, x = m.out ? W - 6 - r.w : 4;
  canvas.fillRoundRect(x, y, r.w, h, 4, (uint32_t)(m.out ? MINE : THEIRS));
  if (selected) canvas.drawRoundRect(x, y, r.w, h, 4, (uint32_t)TXT);
  else if (!m.out && text::mentions(m.text, s.name)) canvas.drawRoundRect(x, y, r.w, h, 4, (uint32_t)WARN);
  int ty = y + 2;
  if (r.name) { put(canvas, S, x + 6, ty + 12, name, nameColor(name), r.w - 12); ty += 15; }
  for (int k = 0; k < r.lines; k++, ty += STEP) {
    if (r.cut && k == r.lines - 1) put(canvas, S, x + 6, ty + 13, t + l[k].at, TXT, BUBBLE - 12); // ends with dots, the details show all of it
    else line(canvas, S, x + 6, ty + 13, t, l[k], TXT);
  }
  int my = r.metaBelow ? ty + 9 : ty - 3, mx = x + r.w - 6;
  char *mark = strstr(meta, "\xE2\x9C"); // the tick is too thin in the smallest font
  if (mark) { mx -= put(canvas, S, mx, my, mark, mc, 14, RIGHT); *mark = 0; }
  put(canvas, XS, mx, my, meta, mc, r.w, RIGHT);
}

void App::drawChat() {
  auto &st = b.chats();
  char t[48] = "";
  keepSelection();
  if (!st.newer()) st.markRead(isChannel, chatKey); // also what came while a menu or a dark screen covered it
  loadChatInfo();
  if (!isChannel) {
    static Contact c;
    for (int i = 0; i < b.contacts(); i++) if (b.contact(i, c) && !memcmp(c.key, chatKey, 32)) { hopsText(c.pathLen, t, sizeof t); break; }
  } else if (chatSlot < 0) snprintf(t, sizeof t, "removed");

  // what is being typed, up to three lines with the caret in view
  char typed[260], part[260], raw[TextBox::MAX + 1];
  Line tl[12];
  text::drawable(typed, sizeof typed, box.c_str());
  snprintf(raw, sizeof raw, "%.*s", (int)box.caret(), box.c_str());
  text::drawable(part, sizeof part, raw);
  const size_t caret = std::min(strlen(part), strlen(typed));
  int lines = box.empty() ? 1 : wrap(canvas, S, typed, W - 34, tl, 12), at = lines - 1;
  if (!box.empty()) while (at > 0 && caret < tl[at].at) at--;
  int shown = std::min(lines, 3), firstLine = std::max(0, std::min(at - shown + 1 + (at < lines - 1 ? 1 : 0), lines - shown));
  int inputTop = H - shown * 16 - 3, view = inputTop - TOP;

  int n = st.count();
  if (sel >= n) sel = n - 1;
  if (!n) emptyNote("", isChannel ? "No messages yet. Type and press Enter" : "Say hello. Type and press Enter");
  int hs[chat::Store::WINDOW], total = 0;
  Line l[12];
  for (int i = 0; i < n; i++) total += hs[i] = measure(i, l).h;
  if (sel < 0) scroll = 0;
  else {
    int below = 0;
    for (int i = n - 1; i > sel; i--) below += hs[i];
    int head = below + hs[sel];
    if (below < scroll) scroll = below;
    if (head > scroll + view) scroll = hs[sel] > view ? below : head - view;
  }
  canvas.setClipRect(0, TOP, W, view);
  int y = total < view ? TOP + 2 : inputTop + scroll - total;
  for (int i = 0; i < n; y += hs[i++]) if (y + hs[i] > TOP && y < inputTop) drawBubble(i, y, i == sel);
  canvas.clearClipRect();
  header(chatName, t);
  if (st.newer() || (sel >= 0 && scroll > 0)) put(canvas, S, W / 2, inputTop - 3, "\xE2\x86\x93", ACC, 20, CENTER);

  canvas.fillRect(0, inputTop, W, H - inputTop, (uint32_t)BAR);
  if (box.empty()) {
    const char *hint = sel >= 0 ? "Enter: details   Esc: back" : "Write a message";
    put(canvas, S, 6, H - 5, hint, DIM, W - 12);
    if (sel < 0) canvas.fillRect(4, H - 17, 1, 14, (uint32_t)ACC);
    return;
  }
  for (int k = 0; k < shown; k++) {
    const Line &r = tl[firstLine + k];
    int by = inputTop + 14 + k * 16;
    line(canvas, S, 6, by, typed, r, TXT);
    if (firstLine + k == at) {
      snprintf(part, sizeof part, "%.*s", (int)(caret - std::min<size_t>(caret, r.at)), typed + r.at);
      canvas.fillRect(6 + width(canvas, S, part), by - 12, 1, 14, (uint32_t)ACC);
    }
  }
  int left = (int)box.limit() - (int)box.size();
  snprintf(t, sizeof t, "%d", left);
  put(canvas, XS, W - 4, H - 5, t, left < 20 ? WARN : DIM, 26, RIGHT);
}

// ------------------------------------------------------------------ menus and questions
void App::drawMenu() {
  header("Menu");
  moveIn(menuPos, itemCount, 7, 0);
  for (int i = 0; i < 7 && menuPos.top + i < itemCount; i++) {
    int y = TOP + i * 16 + 1, k = menuPos.top + i;
    if (k == menuPos.sel) canvas.fillRect(0, y, W - 3, 16, (uint32_t)SEL);
    put(canvas, S, 10, y + 13, items[k].label, TXT, W - 34);
    if (items[k].what == sortBy || items[k].what == showOnly) put(canvas, S, W - 12, y + 13, "\xE2\x9C\x93", GOOD, 14, RIGHT);
  }
  scrollbar(itemCount, 7, menuPos.top, TOP, 7 * 16);
}

void App::drawSettings() {
  static const char *N[] = { "You", "Name", "Position in announcements", "Time zone", "Date and time", "Radio", "Country", "Frequency", "Bandwidth", "Spreading factor", "Coding rate", "Power",
                             "Path hash size", "Region scope", "Refresh receiver", "Screen", "Brightness", "Turn off after", "Colours", "Light up for messages", "Sound", "Volume", "Key clicks", "Phone and web",
                             "Connection", "Wi-Fi network", "Wi-Fi password", "Web password", "Apps over Wi-Fi", "Bluetooth PIN", "Device", "GPS", "Sleep with screen off", "Save new stations", "Radio log on the card", "Battery voltage" };
  static_assert(sizeof N / sizeof *N == (size_t)Set::COUNT, "a label for every setting");
  header(restartNeeded ? "Settings: restart" : "Settings");
  char t[48];
  for (int i = 0; i < 7 && setPos.top + i < (int)Set::COUNT; i++) {
    int k = setPos.top + i, y = TOP + i * 16 + 1;
    if (isHeader((Set)k)) { put(canvas, S, 6, y + 13, N[k], ACC); canvas.fillRect(12 + width(canvas, S, N[k]), y + 8, W - 20 - width(canvas, S, N[k]), 1, (uint32_t)FAINT); continue; }
    if (k == setPos.sel) canvas.fillRect(0, y, W - 3, 16, (uint32_t)SEL);
    settingValue((Set)k, t, sizeof t);
    int w = put(canvas, S, W - 8, y + 13, t, k == setPos.sel ? TXT : DIM, 118, RIGHT);
    put(canvas, S, 10, y + 13, N[k], TXT, W - 26 - w);
  }
  scrollbar((int)Set::COUNT, 7, setPos.top, TOP, 7 * 16);
}

void App::drawPick() {
  header("Country");
  char t[48];
  int n = pickCount();
  for (int i = 0; i < 7 && pickPos.top + i < n; i++) {
    int k = pickPos.top + i, y = TOP + i * 16 + 1;
    if (k == pickPos.sel) canvas.fillRect(0, y, W - 3, 16, (uint32_t)SEL);
    pickLabel(k, t, sizeof t);
    int w = put(canvas, S, 10, y + 13, t, k == radio::presetOf(s.freq, s.bw, s.sf, s.cr) ? GOOD : TXT, 128);
    snprintf(t, sizeof t, "%.3f SF%u", radio::PRESETS[k].freq, radio::PRESETS[k].sf);
    put(canvas, S, W - 8, y + 13, t, DIM, W - 20 - w, RIGHT);
  }
  scrollbar(n, 7, pickPos.top, TOP, 7 * 16);
}

void App::drawEdit() {
  header(editTitle);
  char t[200], part[200];
  Line l[4];
  text::drawable(t, sizeof t, editHint);
  int n = wrap(canvas, S, t, W - 16, l, 3);
  for (int i = 0; i < n; i++) line(canvas, S, 8, 33 + i * 16, t, l[i], DIM);
  canvas.drawRoundRect(5, 72, W - 10, 24, 4, (uint32_t)ACC);
  const char *from = field.c_str(); // the caret stays in view
  while (true) {
    snprintf(part, sizeof part, "%.*s", (int)(field.c_str() + field.caret() - from), from);
    if (width(canvas, M, part) <= W - 26 || from >= field.c_str() + field.caret()) break;
    from += text::charLen(from);
  }
  put(canvas, M, 11, 89, from, TXT, W - 22);
  canvas.fillRect(11 + width(canvas, M, part), 77, 1, 14, (uint32_t)ACC);
  put(canvas, S, 8, H - 8, "Enter: done", DIM);
  put(canvas, S, W - 8, H - 8, "Esc: cancel", DIM, 100, RIGHT);
}

void App::drawConfirm() {
  header("Are you sure?");
  char t[200];
  Line l[4];
  text::drawable(t, sizeof t, confirmText);
  int n = wrap(canvas, M, t, W - 24, l, 4);
  for (int i = 0; i < n; i++) line(canvas, M, 12, 42 + i * 17, t, l[i], TXT);
  put(canvas, S, 12, H - 10, "Enter: yes", WARN);
  put(canvas, S, W - 12, H - 10, "Esc: no", GOOD, 100, RIGHT);
}

void App::drawWifi() {
  header("Wi-Fi networks");
  if (joining) { emptyNote(netName, "Connecting, this can take 20 seconds. Esc: stop"); return; }
  int n = b.networks();
  if (n < 0) { emptyNote("Searching...", "Takes a few seconds"); return; }
  moveIn(wifiPos, n + 2, 7, 0);
  for (int i = 0; i < 7 && wifiPos.top + i < n + 2; i++) {
    int k = wifiPos.top + i, y = TOP + i * 16 + 1;
    if (k == wifiPos.sel) canvas.fillRect(0, y, W - 3, 16, (uint32_t)SEL);
    Network net;
    if (k >= n || !b.network(k, net)) { put(canvas, S, 28, y + 13, k == n ? "Search again" : "Hidden network", ACC, W - 40); continue; }
    int strength = net.rssi >= -60 ? 4 : net.rssi >= -70 ? 3 : net.rssi >= -80 ? 2 : 1;
    bars(canvas, 8, y + 3, strength, snrColor(strength));
    bool known = !strcmp(net.name, s.ssid), on = known && b.wifi() == Wifi::On;
    int w = on || known || net.open ? put(canvas, S, W - 8, y + 13, on ? "\xE2\x9C\x93" : known ? "saved" : "open", on ? GOOD : known ? DIM : WARN, 40, RIGHT) : 0;
    put(canvas, S, 28, y + 13, net.name, TXT, W - (w ? 44 : 34) - w);
  }
  if (!n) put(canvas, S, 10, TOP + 3 * 16 + 14, "No 2.4 GHz network found", DIM, W - 20);
  scrollbar(n + 2, 7, wifiPos.top, TOP, 7 * 16);
}

// ------------------------------------------------------------------ legend
namespace {
struct Sign {
  enum Kind : uint8_t { HEAD, ICON, TEXT, BARS, PILL, BATTERY, TAB, FRAME, NOTE } kind;
  uint8_t arg; // icon, bars or percent
  Color color;
  const char *mark, *means;
};
constexpr Sign SIGNS[] = {
  { Sign::HEAD, 0, ACC, "", "Chats" },
  { Sign::ICON, HASH, C1, "", "Channel, a group chat" },
  { Sign::ICON, PERSON, C2, "", "Person" },
  { Sign::ICON, ROOM, C3, "", "Room, a shared board" },
  { Sign::ICON, TOWER, C4, "", "Repeater, relays packets" },
  { Sign::ICON, SENSOR, C1, "", "Sensor" },
  { Sign::TEXT, 0, DIM, "colour", "Only tells names apart" },
  { Sign::ICON, MUTE, DIM, "", "Muted channel" },
  { Sign::PILL, 0, ACC, "3", "Unread messages" },
  { Sign::PILL, 0, WARN, "3", "Unread, you are named" },
  { Sign::HEAD, 0, ACC, "", "Messages you sent" },
  { Sign::TEXT, 0, WARN, "try 2", "On its way, second try" },
  { Sign::TEXT, 0, DIM, "\xE2\x80\xA6", "Still on its way" },
  { Sign::TEXT, 0, GOOD, "\xE2\x9C\x93", "Delivered and confirmed" },
  { Sign::TEXT, 0, BAD, "\xE2\x9C\x97", "No confirmation" },
  { Sign::TEXT, 0, DIM, "\xE2\x86\x91", "Sent, no relay heard yet" },
  { Sign::TEXT, 0, GOOD, "\xE2\x86\x91" "3", "3 stations relayed it" },
  { Sign::FRAME, 0, WARN, "", "It names you" },
  { Sign::HEAD, 0, ACC, "", "Nodes" },
  { Sign::NOTE, 0, DIM, "", "Stations that announced" },
  { Sign::NOTE, 0, DIM, "", "themselves, also from afar." },
  { Sign::NOTE, 0, DIM, "", "Type letters to search." },
  { Sign::NOTE, 0, DIM, "", "Enter: details, write, ping." },
  { Sign::NOTE, 0, DIM, "", "Opt: sort, show only some." },
  { Sign::ICON, STAR, WARN, "", "Your favourite" },
  { Sign::TEXT, 0, DIM, "direct", "No repeater in between" },
  { Sign::TEXT, 0, DIM, "2 hop", "Over two repeaters" },
  { Sign::TEXT, 0, TXT, "5m", "Last heard 5 minutes ago" },
  { Sign::TEXT, 0, TXT, "-", "Not known, clock not set" },
  { Sign::HEAD, 0, ACC, "", "Heard" },
  { Sign::NOTE, 0, DIM, "", "Stations your own radio picks" },
  { Sign::NOTE, 0, DIM, "", "up, no repeater in between." },
  { Sign::NOTE, 0, DIM, "", "0: none since switching on." },
  { Sign::NOTE, 0, DIM, "", "Can take hours. To ask now:" },
  { Sign::NOTE, 0, DIM, "", "Opt, Find repeaters nearby." },
  { Sign::BARS, 4, GOOD, "", "Signal, 4 bars is best" },
  { Sign::BARS, 3, DIM, "", "Grey: silent for 30 min" },
  { Sign::TEXT, 0, GOOD, "hears", "It hears you too" },
  { Sign::TEXT, 0, DIM, "dBm", "Strength, -80 beats -110" },
  { Sign::TEXT, 0, DIM, "SNR", "Signal over noise" },
  { Sign::TEXT, 0, DIM, "12x", "Packets received from it" },
  { Sign::HEAD, 0, ACC, "", "Live" },
  { Sign::NOTE, 0, DIM, "", "Every packet your radio gets," },
  { Sign::NOTE, 0, DIM, "", "also ones not meant for you." },
  { Sign::NOTE, 0, DIM, "", "Bars: packets per minute." },
  { Sign::NOTE, 0, DIM, "", "Row: age, kind, station," },
  { Sign::NOTE, 0, DIM, "", "hops, signal (SNR)." },
  { Sign::TEXT, 0, C3, "Adv.", "A station announces itself" },
  { Sign::TEXT, 0, ACC, "Chan.", "Message in a channel" },
  { Sign::TEXT, 0, GOOD, "Mess.", "Message to one person" },
  { Sign::TEXT, 0, DIM, "Ack", "Confirms a message" },
  { Sign::TEXT, 0, C2, "Trace", "Ping on its way" },
  { Sign::TEXT, 0, GOOD, "6", "Right side: the SNR" },
  { Sign::HEAD, 0, ACC, "", "Top bar" },
  { Sign::TAB, 0, ACC, "", "This screen, of five" },
  { Sign::TAB, 1, WARN, "", "Unread in Chats" },
  { Sign::ICON, SAT, GOOD, "", "GPS has a position" },
  { Sign::ICON, SAT, WARN, "", "GPS is searching" },
  { Sign::ICON, MUTE, DIM, "", "Sound is off" },
  { Sign::ICON, MOON, DIM, "", "Sleeps with screen off" },
  { Sign::ICON, PHONE, GOOD, "", "Phone is connected" },
  { Sign::ICON, WIFI, DIM, "", "Wi-Fi or hotspot is ready" },
  { Sign::ICON, WIFI, GOOD, "", "An app is connected" },
  { Sign::ICON, WIFI, WARN, "", "Wi-Fi not connected yet" },
  { Sign::BATTERY, 80, GOOD, "", "Battery" },
  { Sign::BATTERY, 20, WARN, "", "Below 26%, red at 10%" },
  { Sign::BATTERY, 80, GOOD, "usb", "Powered by a computer" },
  { Sign::HEAD, 0, ACC, "", "Wi-Fi networks" },
  { Sign::NOTE, 0, DIM, "", "Choose one, type its password." },
  { Sign::NOTE, 0, DIM, "", "A QR code then opens the web" },
  { Sign::NOTE, 0, DIM, "", "page. The phone must be on" },
  { Sign::NOTE, 0, DIM, "", "the same network." },
  { Sign::NOTE, 0, DIM, "", "Only 2.4 GHz can be found." },
  { Sign::TEXT, 0, GOOD, "\xE2\x9C\x93", "Connected to it now" },
  { Sign::TEXT, 0, DIM, "saved", "Used the last time" },
  { Sign::TEXT, 0, WARN, "open", "No password, no secrecy" },
  { Sign::HEAD, 0, ACC, "", "Keys" },
  { Sign::TEXT, 0, TXT, "Tab", "Next screen" },
  { Sign::TEXT, 0, TXT, "Enter", "Open, send" },
  { Sign::TEXT, 0, TXT, "Esc", "Back" },
  { Sign::TEXT, 0, TXT, "Opt", "Menu of this screen" },
  { Sign::TEXT, 0, TXT, "h", "This legend" },
  { Sign::TEXT, 0, TXT, "Ctrl H", "Legend while you type" },
  { Sign::TEXT, 0, TXT, "Ctrl T", "Stop sending" },
};
constexpr int SIGN_COUNT = sizeof SIGNS / sizeof *SIGNS;
}

void App::scrollLegend(int d) { legendTop = std::max(0, std::min(SIGN_COUNT - 7, legendTop + d)); }

/** Starts with the part about the screen it was opened from. */
void App::openLegend() {
  const char *part = "Top bar";
  switch (page()) {
    case Page::Chats: part = "Chats"; break;
    case Page::Chat: case Page::Message: part = "Messages you sent"; break;
    case Page::Nodes: case Page::Node: part = "Nodes"; break;
    case Page::Heard: part = "Heard"; break;
    case Page::Live: part = "Live"; break;
    case Page::Wifi: part = "Wi-Fi networks"; break;
    default: break;
  }
  legendTop = 0;
  for (int i = 0; i < SIGN_COUNT; i++) if (SIGNS[i].kind == Sign::HEAD && !strcmp(SIGNS[i].means, part)) scrollLegend(i);
  push(Page::Legend);
}

void App::drawLegend() {
  header("Legend");
  for (int i = 0; i < 7 && legendTop + i < SIGN_COUNT; i++) {
    const Sign &g = SIGNS[legendTop + i];
    int y = TOP + i * 16 + 1;
    if (g.kind == Sign::HEAD) { int w = put(canvas, S, 6, y + 13, g.means, g.color); canvas.fillRect(12 + w, y + 8, W - 20 - w, 1, (uint32_t)FAINT); continue; }
    if (g.kind == Sign::NOTE) { put(canvas, S, 6, y + 13, g.means, TXT, W - 12); continue; }
    switch (g.kind) {
      case Sign::ICON: icon(canvas, (Icon)g.arg, 17, y + 3, g.color); break;
      case Sign::BARS: bars(canvas, 15, y + 3, g.arg, g.color); break;
      case Sign::BATTERY: battery(canvas, 12, y + 3, g.arg, *g.mark); break;
      case Sign::PILL: pill(canvas, 14, y + 1, 16, 14, g.color); put(canvas, S, 22, y + 13, g.mark, BG, 16, CENTER); break;
      case Sign::TAB: if (g.arg) canvas.fillRect(20, y + 7, 4, 4, (uint32_t)g.color); else canvas.fillRect(19, y + 6, 6, 6, (uint32_t)g.color); break;
      case Sign::FRAME: canvas.fillRoundRect(10, y + 2, 24, 12, 4, (uint32_t)THEIRS); canvas.drawRoundRect(10, y + 2, 24, 12, 4, (uint32_t)g.color); break;
      default: put(canvas, S, 22, y + 13, g.mark, g.color, 44, CENTER);
    }
    put(canvas, S, 48, y + 13, g.means, TXT, W - 54);
  }
  scrollbar(SIGN_COUNT, 7, legendTop, TOP, 7 * 16);
}

void App::drawQr() {
  uint8_t *mod = nullptr;
  QRCode q;
  for (int v = 5; v <= 12; v++) {
    mod = (uint8_t *)malloc(lgfx_qrcode_getBufferSize(v));
    if (mod && !lgfx_qrcode_initText(&q, mod, v, 0, qrText)) break;
    free(mod);
    mod = nullptr;
  }
  if (!mod) { emptyNote("Too long", "This does not fit into a QR code"); return; }
  int px = (H - 8) / q.size, x0 = 4 + (H - 8 - px * q.size) / 2, y0 = (H - px * q.size) / 2;
  // black on white in both themes, phones expect it
  canvas.fillRect(0, 0, H, H, (uint32_t)(s.light ? BG : TXT));
  for (int y = 0; y < q.size; y++) for (int x = 0; x < q.size; x++) if (lgfx_qrcode_getModule(&q, x, y)) canvas.fillRect(x0 + x * px, y0 + y * px, px, px, (uint32_t)(s.light ? TXT : BG));
  free(mod);
  char t[120];
  Line l[4];
  text::drawable(t, sizeof t, qrTitle);
  const Font &big = !strchr(t, ' ') && width(canvas, M, t) > W - H - 12 ? XS : M; // an address stays in one piece
  int n = wrap(canvas, big, t, W - H - 12, l, 4);
  for (int i = 0; i < n; i++) line(canvas, big, H + 8, 22 + i * 17, t, l[i], TXT);
  int y = 22 + n * 17 + 4;
  text::drawable(t, sizeof t, qrNote);
  Line m[6];
  n = wrap(canvas, S, t, W - H - 12, m, 6);
  for (int i = 0; i < n; i++) line(canvas, S, H + 8, y + i * 16, t, m[i], DIM);
}
