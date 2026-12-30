#include "App.h"

#include "core/geo.h"
#include "core/presets.h"

#include <algorithm>
#include <stdlib.h>

using namespace Keyboard;
using gfx::Color;

static const uint16_t OFF_TIMES[] = { 15, 30, 60, 120, 300, 0 };
static const float BANDWIDTHS[] = { 7.8f, 10.4f, 15.6f, 20.8f, 31.25f, 41.7f, 62.5f, 125, 250, 500 };
template <typename T, size_t N> constexpr int len(const T (&)[N]) { return N; }

bool App::begin() {
  if (!gfx::begin(canvas)) return false;
  b.settings(s);
  gfx::theme(canvas, s.light);
  filter.limit(24);
  return true;
}

// ------------------------------------------------------------------ pages
void App::push(Page p) {
  if (depth < len(stack) - 1) depth++;
  stack[depth] = p;
  textScroll = action = 0;
  dirty = true;
}

void App::pop() {
  bool ask = page() == Page::Settings && restartNeeded && !goingHome; // on the way to another page it is asked the next time
  if (page() == Page::Settings) saveSettings();
  if (page() == Page::Chat) b.chats().close();
  if (depth) depth--;
  textScroll = 0;
  dirty = true;
  if (ask) { restartNeeded = false; confirm("The new connection works after a restart. Restart now?", Do::Restart); }
}

void App::home() {
  bool choosing = false;
  goingHome = true;
  while (depth) { choosing |= page() == Page::Wifi; pop(); }
  goingHome = false;
  if (choosing && !joining) rejoin();
}

void App::setTab(int t) {
  tab = (t + TABS) % TABS;
  stack[0] = (Page)tab;
  filter.clear();
  textScroll = 0;
  orderAt = 0;
  dirty = true;
}

void App::toast(const char *t, Color c, uint32_t ms) {
  text::copy(toastText, sizeof toastText, t);
  toastColor = c;
  toastUntil = b.ms() + ms;
  toastOn = dirty = true;
}

bool App::showsChat(bool channel, const uint8_t *key) const {
  return page() == Page::Chat && channel == isChannel && !memcmp(key, chatKey, channel ? 16 : 32) && !b.chats().newer(); // among old messages a new one is not seen
}

void App::messageArrived(bool channel, const uint8_t *key, const char *title, const char *msg, bool mention) {
  dirty = true;
  if (showsChat(channel, key)) return;
  char t[96];
  snprintf(t, sizeof t, "%.24s: %.68s", title, msg);
  toast(t, mention ? gfx::WARN : gfx::ACC, 5000);
}

bool App::tick() {
  uint32_t now = b.ms();
  if (toastOn && (int32_t)(now - toastUntil) >= 0) { toastOn = false; dirty = true; }
  if (unsaved && (int32_t)(now - saveAt) >= 0) saveSettings();
  if (joining) watchJoining();
  uint32_t every = page() == Page::Wifi ? 500 : page() == Page::Heard || page() == Page::Live || page() == Page::Status || page() == Page::Node ? 1000 : 10000;
  if (now - lastDraw >= every) dirty = true;
  if (!dirty) return false;
  dirty = false;
  lastDraw = now;
  draw();
  return true;
}

// ------------------------------------------------------------------ lists
void App::moveIn(ListPos &p, int count, int visible, int delta) {
  if (count <= 0) { p.sel = p.top = 0; return; }
  int to = p.sel + delta;
  if (delta == 1 && to >= count) to = 0; // single steps go round
  else if (delta == -1 && to < 0) to = count - 1;
  p.sel = std::max(0, std::min(count - 1, to));
  if (p.sel < p.top) p.top = p.sel;
  if (p.sel >= p.top + visible) p.top = p.sel - visible + 1;
  p.top = std::max(0, std::min(p.top, count - visible));
}

bool App::listKey(const KeyInput &k, ListPos &p, int count, int visible) {
  if ((int)k.key == ARROW_UP) moveIn(p, count, visible, k.mod.fn ? -visible : -1);
  else if ((int)k.key == ARROW_DOWN) moveIn(p, count, visible, k.mod.fn ? visible : 1);
  else return false;
  p.moved = true;
  return true;
}

void App::buildRows() {
  auto &st = b.chats();
  Channel ch;
  uint32_t rev = st.rev() * 2654435761u; // of the messages and of the list of channels
  auto mix = [&](const void *d, size_t n) { while (n--) rev = (rev ^ ((const uint8_t *)d)[n]) * 16777619u; };
  for (int i = 0; i < b.channelSlots(); i++) if (b.channel(i, ch)) { mix(&i, sizeof i); mix(ch.secret, 16); mix(ch.name, strlen(ch.name)); }
  uint32_t now = b.now(), day = now / 86400;
  mix(&day, sizeof day); // which times can be true
  if (rowsRev == rev && rowCount) return;
  rowsRev = rev;
  uint32_t key[MAXROWS], tie[MAXROWS];
  rowCount = 0;
  auto put = [&](int16_t ref, const chat::Chat *c) {
    uint32_t t = c && text::known(c->time, now) ? c->time : 0, o = c ? c->touched : 0;
    if (rowCount == MAXROWS) return;
    int j = rowCount++;
    while (j && (t > key[j - 1] || (t == key[j - 1] && o > tie[j - 1]))) { rows[j] = rows[j - 1]; key[j] = key[j - 1]; tie[j] = tie[j - 1]; j--; }
    rows[j] = ref; key[j] = t; tie[j] = o;
  };
  for (int i = 0; i < b.channelSlots(); i++) if (b.channel(i, ch)) put(i, st.find(true, ch.secret));
  for (int i = 0; i < chat::Store::CHATS; i++) {
    chat::Chat *c = st.at(i);
    if (c && !c->channel) put(-1 - i, c);
  }
}

/** Something new waits in Chats. The history of a removed channel does not count, nobody could open it. */
bool App::anyUnread() {
  Channel ch;
  for (int i = 0; i < chat::Store::CHATS; i++) {
    const chat::Chat *c = b.chats().at(i);
    if (!c || !c->unread) continue;
    if (!c->channel) return true;
    for (int k = 0; k < b.channelSlots(); k++) if (b.channel(k, ch) && !memcmp(ch.secret, c->key, 16)) return true;
  }
  return false;
}

void App::chatRowKey(int i, uint8_t k[8]) {
  Channel ch;
  memset(k, 0xFF, 8);
  if (rows[i] >= 0) { if (b.channel(rows[i], ch)) memcpy(k, ch.secret, 8); }
  else if (chat::Chat *c = b.chats().at(-1 - rows[i])) memcpy(k, c->key, 8);
}
void App::nodeRowKey(int i, uint8_t k[8]) {
  static Contact c;
  memset(k, 0xFF, 8);
  if (b.contact(order[i], c)) memcpy(k, c.key, 8);
}

static bool contains(const char *text, const char *part) {
  size_t n = strlen(part);
  auto low = [](char c) { return c >= 'A' && c <= 'Z' ? c + 32 : (int)(uint8_t)c; };
  for (; *text; text++) {
    size_t i = 0;
    while (i < n && low(text[i]) == low(part[i])) i++;
    if (i == n) return true;
  }
  return !n;
}

void App::buildNodes() {
  static Contact c, d;
  int total = std::min(b.contacts(), (int)MAXC);
  orderCount = 0;
  for (int i = 0; i < total; i++) {
    if (!b.contact(i, c)) continue;
    if (showOnly == Do::ShowPeople && c.type != 1) continue;
    if (showOnly == Do::ShowRepeaters && c.type != 2) continue;
    if (showOnly == Do::ShowRooms && c.type != 3) continue;
    if (!filter.empty() && !contains(c.name, filter.c_str())) continue;
    double km;
    uint32_t k = sortBy == Do::SortDistance ? (distanceTo(c, km) ? (uint32_t)(km * 1000) : 0xFFFFFFFF) : 0xFFFFFFFF - c.heard;
    if (c.fav && sortBy == Do::SortRecent) k /= 4; // stars first
    orderKey[i] = k;
    order[orderCount++] = i;
  }
  if (sortBy == Do::SortName) {
    std::sort(order, order + orderCount, [&](uint16_t x, uint16_t y) {
      b.contact(x, c);
      b.contact(y, d);
      int r = strcasecmp(c.name, d.name);
      return r ? r < 0 : x < y;
    });
  } else {
    std::sort(order, order + orderCount, [&](uint16_t x, uint16_t y) { return orderKey[x] != orderKey[y] ? orderKey[x] < orderKey[y] : x < y; });
  }
  orderAt = b.ms() | 1;
}

void App::heardKey(const radio::Station &st, uint8_t k[8]) {
  memset(k, 0, 8);
  memcpy(k, st.key, std::min<size_t>(st.len, sizeof st.key));
  k[6] = st.len;
  k[7] = st.relay;
}

// ------------------------------------------------------------------ keys
void App::key(const KeyInput &k) {
  dirty = true;
  if (k.key == KEY_NONE) {
    if (k.mod.opt && page() != Page::Menu && page() != Page::Edit && page() != Page::Confirm && page() != Page::Legend) openMenu();
    else if (k.mod.opt && page() == Page::Menu) pop();
    return;
  }
  const int key = k.key;
  const bool esc = key == KEY_ESC, enter = key == KEY_RETURN, left = key == ARROW_LEFT, right = key == ARROW_RIGHT;

  // h explains the screen and its signs. Where letters are text it needs Ctrl; in Nodes only once a search has begun, and Shift begins one with h
  if (key == KEY_H && page() == Page::Legend) { pop(); return; }
  if (key == KEY_H && page() != Page::Menu && page() != Page::Edit && page() != Page::Confirm && page() != Page::Qr
      && (k.mod.ctrl || (page() == Page::Nodes ? filter.empty() && !k.mod.shift : page() != Page::Chat))) { openLegend(); return; }

  if (depth == 0) {
    if (key == KEY_TAB) { setTab(tab + (k.mod.shift ? -1 : 1)); return; }
    if (left) { setTab(tab - 1); return; }
    if (right) { setTab(tab + 1); return; }
    if (esc && filter.empty()) { if (tab) setTab(0); else chatsPos = ListPos(); return; }
  } else if (esc && page() == Page::Wifi) {
    leaveWifi();
    return;
  } else if (esc && page() != Page::Chat) {
    pop();
    return;
  }

  switch (page()) {
    case Page::Chats: {
      buildRows();
      auto key = [&](int i, uint8_t *k) { chatRowKey(i, k); };
      bool there = follow(chatsPos, rowCount, key, true);
      if (listKey(k, chatsPos, rowCount, 4)) { hold(chatsPos, rowCount, key); return; }
      if (!enter || !there || chatsPos.sel >= rowCount) return;
      int r = rows[chatsPos.sel];
      Channel ch;
      if (r >= 0) { if (b.channel(r, ch)) openChat(true, ch.secret); }
      else if (chat::Chat *c = b.chats().at(-1 - r)) openChat(false, c->key);
      return;
    }
    case Page::Nodes: {
      auto key = [&](int i, uint8_t *k) { nodeRowKey(i, k); };
      bool there = follow(nodesPos, orderCount, key, true);
      if (listKey(k, nodesPos, orderCount, 7)) { hold(nodesPos, orderCount, key); return; }
      if (enter && !there) { orderAt = 0; return; }
      if (enter) {
        static Contact c;
        if (nodesPos.sel < orderCount && b.contact(order[nodesPos.sel], c)) openNode(c.key, 32);
        return;
      }
      if (esc) filter.clear();
      else if (k.key == KEY_BACKSPACE) filter.backspace();
      else if (!k.text[0] || k.mod.ctrl || !filter.insert(k.text)) return;
      nodesPos = ListPos();
      buildNodes();
      return;
    }
    case Page::Heard: {
      uint8_t idx[radio::HeardTable::MAX];
      int n = b.heard().sorted(idx);
      auto key = [&](int i, uint8_t *k) { heardKey(b.heard().at(idx[i]), k); };
      bool there = follow(heardPos, n, key, true);
      if (listKey(k, heardPos, n, 4)) { hold(heardPos, n, key); return; }
      if (enter && !there) return;
      if (enter && n) { const auto &st = b.heard().at(idx[std::min(heardPos.sel, n - 1)]); openNode(st.key, st.len, st.relay); }
      else if (enter) run(Do::Discover);
      return;
    }
    case Page::Live: return;
    case Page::Status:
      if (key == ARROW_UP) textScroll = std::max(0, textScroll - 16);
      if (key == ARROW_DOWN) textScroll += 16;
      if (enter) run(Do::ShowQr);
      return;

    case Page::Chat: {
      auto &st = b.chats();
      keepSelection();
      const bool nav = !k.mod.shift && (box.empty() ? !k.mod.fn : k.mod.fn); // with text typed, arrows need Fn; Shift types : ? < >
      if (k.mod.ctrl && key == ARROW_UP) { if (box.empty()) box.set(lastSent); return; }
      if (k.mod.ctrl && key == KEY_T) { run(Do::CancelSending); return; }
      if (nav && key == ARROW_UP) {
        if (sel < 0) sel = st.count() - 1;
        else if (sel > 0) sel--;
        else { int i = st.loadOlder(); if (i > 0) sel = i - 1; }
        return;
      }
      if (nav && key == ARROW_DOWN) {
        if (sel < 0) return;
        if (sel < st.count() - 1) sel++;
        else if (st.newer()) { int i = st.loadNewer(); sel = i >= 0 && i + 1 < st.count() ? i + 1 : st.count() - 1; }
        else sel = -1;
        return;
      }
      if (nav && left) { box.left(); return; }
      if (nav && right) { box.right(); return; }
      if (esc) {
        if (sel < 0) { pop(); return; }
        sel = -1;
        if (st.newer()) st.latest();
        return;
      }
      if (key == KEY_BACKSPACE) { box.backspace(); return; }
      if (enter) {
        if (box.empty() && sel >= 0 && sel < st.count()) { picked = st.msg(sel); push(Page::Message); messageActions(); }
        else send();
        return;
      }
      if (key == KEY_TAB || k.mod.ctrl || !k.text[0]) return;
      if (!box.insert(k.text)) toast("The message is full", gfx::WARN, 1200);
      return;
    }

    case Page::Message:
    case Page::Node:
      refreshActions(); // the menu uses the same list
      if (key == ARROW_UP) textScroll = std::max(0, textScroll - 16);
      else if (key == ARROW_DOWN) textScroll += 16;
      else if (itemCount && (left || right || key == KEY_TAB)) action = (action + (left ? itemCount - 1 : 1)) % itemCount;
      else if (enter && action < itemCount) run(items[action].what);
      return;

    case Page::Qr: pop(); return;
    case Page::Legend:
      if (key == ARROW_UP || key == ARROW_DOWN) scrollLegend((key == ARROW_UP ? -1 : 1) * (k.mod.fn ? 7 : 1));
      else if (enter) pop();
      return;

    case Page::Wifi: {
      int n = b.networks();
      if (joining || n < 0 || listKey(k, wifiPos, n + 2, 7) || !enter) return;
      Network net;
      if (wifiPos.sel == n) searchNetworks();
      else if (wifiPos.sel > n) run(Do::WifiHidden);
      else if (b.network(wifiPos.sel, net)) {
        b.settings(s);
        bool known = !strcmp(net.name, s.ssid);
        if (known && b.wifi() == Wifi::On) { pop(); showWebPage(); return; }
        text::copy(netName, sizeof netName, net.name);
        text::copy(netPassword, sizeof netPassword, known && !net.open ? s.password : "");
        if (net.open) join(); else askWifiPassword();
      }
      return;
    }

    case Page::Menu:
      if (listKey(k, menuPos, itemCount, 7) || !enter || menuPos.sel >= itemCount) return;
      { Do what = items[menuPos.sel].what; pop(); run(what); }
      return;

    case Page::Settings: {
      const int n = (int)Set::COUNT;
      int d = key == ARROW_UP ? -1 : key == ARROW_DOWN ? 1 : 0;
      if (d) {
        do moveIn(setPos, n, 7, d); while (isHeader((Set)setPos.sel));
        if (setPos.sel == 1) setPos.top = 0; // keep the first heading in view
      } else if (left || right) settingStep((Set)setPos.sel, right ? 1 : -1);
      else if (enter) settingEnter((Set)setPos.sel);
      return;
    }
    case Page::Pick:
      if (listKey(k, pickPos, pickCount(), 7) || !enter) return;
      pickTake(pickPos.sel);
      pop();
      return;

    case Page::Edit:
      if (enter) editDone();
      else if (key == KEY_BACKSPACE) field.backspace();
      else if (k.mod.fn && left) field.left();
      else if (k.mod.fn && right) field.right();
      else if (!k.mod.ctrl && k.text[0] && key != KEY_TAB) field.insert(k.text);
      return;

    case Page::Confirm:
      if (enter || key == KEY_Y) { pop(); confirmed = true; run(confirmWhat); confirmed = false; }
      else if (key == KEY_N) pop();
      return;
  }
}

// ------------------------------------------------------------------ conversation
bool App::loadChatInfo() {
  box.limit(isChannel ? 160 - strlen(s.name) - 2 : 160); // our name goes with every channel message
  chatSlot = -1;
  chatType = 0;
  if (isChannel) {
    Channel ch;
    for (int i = 0; i < b.channelSlots(); i++) {
      if (b.channel(i, ch) && !memcmp(ch.secret, chatKey, 16)) { chatSlot = i; text::copy(chatName, sizeof chatName, ch.name); return true; }
    }
  } else {
    static Contact c;
    int n = b.contacts();
    for (int i = 0; i < n; i++) {
      if (b.contact(i, c) && !memcmp(c.key, chatKey, 32)) { chatType = c.type; text::copy(chatName, sizeof chatName, c.name); return true; }
    }
  }
  text::hex(chatName, chatKey, 4);
  return false;
}

void App::openChat(bool channel, const uint8_t *k) {
  uint8_t copy[32] = { 0 };
  memcpy(copy, k, channel ? 16 : 32);
  home();
  memcpy(chatKey, copy, 32);
  isChannel = channel;
  b.settings(s);
  loadChatInfo();
  if (draftChannel != channel || memcmp(draftKey, chatKey, 32)) box.clear(); // a draft waits for its own conversation
  draftChannel = channel;
  memcpy(draftKey, chatKey, 32);
  sel = -1;
  scroll = 0;
  dropped = b.chats().dropped;
  b.chats().open(channel, chatKey);
  b.chats().markRead(channel, chatKey);
  push(Page::Chat);
}

void App::send() {
  if (box.empty()) return;
  bool blank = true;
  for (const char *p = box.c_str(); *p; p++) blank &= *p == ' ';
  if (blank) { box.clear(); return; }
  loadChatInfo(); // a phone or the web page may have changed the channels
  if (box.size() > box.limit()) { char t[48]; snprintf(t, sizeof t, "Too long by %u bytes", (unsigned)(box.size() - box.limit())); toast(t, gfx::WARN); return; }
  if (isChannel ? chatSlot < 0 : chatType != 1 && chatType != 3) { toast(isChannel ? "This channel was removed" : "Not in your contacts", gfx::WARN); return; }
  bool ok = isChannel ? b.sendChannel(chatSlot, box.c_str()) : b.sendDirect(chatKey, box.c_str());
  if (!ok) { toast("Still busy sending, try again in a moment", gfx::WARN); return; }
  text::copy(lastSent, sizeof lastSent, box.c_str());
  box.clear();
  sel = -1;
  if (b.chats().newer()) b.chats().latest();
}

void App::keepSelection() {
  auto &st = b.chats();
  int gone = st.dropped - dropped;
  dropped = st.dropped;
  if (sel >= 0) sel = std::max(0, sel - gone);
}

// ------------------------------------------------------------------ details
void App::openNode(const uint8_t *k, uint8_t n, bool relay) {
  uint8_t copy[32] = { 0 };
  memcpy(copy, k, n);
  push(Page::Node);
  memcpy(nodeKey, copy, 32);
  nodeKeyLen = n;
  nodeRelay = relay;
  char name[33];
  uint8_t full[32];
  if (n < 32 && b.match(nodeKey, n, relay, name, sizeof name, full) == 1) { memcpy(nodeKey, full, 32); nodeKeyLen = 32; }
}

void App::add(const char *label, Do what) { if (itemCount < len(items)) items[itemCount++] = { label, what }; }

void App::nodeActions(const Contact *c) {
  itemCount = 0;
  if (!c) return;
  if (c->type == 1 || c->type == 3) add("Message", Do::Message);
  if (c->type == 3) add("Join", Do::Join);
  if (c->type == 2 || c->type == 3) add("Ping", Do::Ping);
  add(c->fav ? "Unstar" : "Star", c->fav ? Do::Unstar : Do::Star);
  if (c->pathLen != 0xFF) add("Forget route", Do::ForgetRoute);
  add("Delete", Do::RemoveContact);
  if (action >= itemCount) action = itemCount - 1;
}

void App::refreshActions() {
  if (page() == Page::Message) { messageActions(); return; }
  static Contact c;
  bool known = false;
  if (nodeKeyLen == 32) for (int i = 0; i < b.contacts() && !known; i++) known = b.contact(i, c) && !memcmp(c.key, nodeKey, 32);
  nodeActions(known ? &c : nullptr);
}

void App::messageActions() {
  itemCount = 0;
  if (picked.out) add("Send again", Do::Resend);
  else add("Reply", Do::Reply);
  add("Copy to message", Do::ToBox);
}

void App::confirm(const char *t, Do what) {
  text::copy(confirmText, sizeof confirmText, t);
  push(Page::Confirm);
  confirmWhat = what;
}

void App::openMenu() {
  itemCount = 0;
  menuPos = ListPos();
  switch (page()) {
    case Page::Chats: { // the chosen chat can go without opening it
      buildRows();
      if (!follow(chatsPos, rowCount, [&](int i, uint8_t *k) { chatRowKey(i, k); }, true) || chatsPos.sel >= rowCount) break;
      int r = rows[chatsPos.sel];
      Channel ch;
      chat::Chat *c = r < 0 ? b.chats().at(-1 - r) : nullptr;
      if (r >= 0 ? !b.channel(r, ch) : !c) break;
      isChannel = r >= 0;
      memset(chatKey, 0, sizeof chatKey);
      memcpy(chatKey, isChannel ? ch.secret : c->key, isChannel ? 16 : 32);
      loadChatInfo();
      snprintf(removeLabel, sizeof removeLabel, "Remove %s", chatName);
      add(removeLabel, isChannel ? Do::RemoveChannel : Do::RemoveChat);
      break;
    }
    case Page::Chat:
      if (b.chats().count()) { uint8_t x, y; for (int i = 0; i < b.chats().count(); i++) if (b.sending(b.chats().msg(i).id, x, y)) { add("Stop sending", Do::CancelSending); break; } }
      if (isChannel) {
        add(b.muted(chatKey) ? "Unmute this channel" : "Mute this channel", b.muted(chatKey) ? Do::Unmute : Do::Mute);
        add("Share this channel (QR)", Do::ChannelQr);
        add("Clear this history", Do::ClearHistory);
        add("Remove this channel", Do::RemoveChannel);
      } else {
        add("Contact details", Do::NodeInfo);
        add("Clear this history", Do::ClearHistory);
        add("Remove this chat", Do::RemoveChat);
      }
      break;
    case Page::Nodes:
      add("Sort by last heard", Do::SortRecent);
      add("Sort by name", Do::SortName);
      add("Sort by distance", Do::SortDistance);
      add("Show all", Do::ShowAll);
      add("Show people only", Do::ShowPeople);
      add("Show repeaters only", Do::ShowRepeaters);
      add("Show rooms only", Do::ShowRooms);
      break;
    case Page::Wifi:
      add("Search again", Do::WifiSearch);
      add("Hidden network", Do::WifiHidden);
      break;
    default: break;
  }
  add("Find repeaters nearby", Do::Discover);
  add("Announce me to everyone", Do::AdvertFlood);
  add("Announce me nearby only", Do::AdvertNear);
  add("Add a channel", Do::AddChannel);
  add("Show my contact (QR)", Do::ShowQr);
  add("Open on phone or computer", Do::WebPage);
  if (page() != Page::Wifi) add("Connect to Wi-Fi", Do::Wifi);
  add("Legend and keys", Do::Legend);
  add("Settings", Do::OpenSettings);
  add("Restart", Do::Restart);
  add("Power off", Do::PowerOff);
  push(Page::Menu);
}

void App::run(Do what) {
  char t[120];
  switch (what) {
    case Do::None: return;
    case Do::AdvertFlood: toast(b.sendAdvert(true) ? "Announced, repeaters pass it on" : "Sending failed", gfx::GOOD); return;
    case Do::AdvertNear: toast(b.sendAdvert(false) ? "Announced to stations nearby" : "Sending failed", gfx::GOOD); return;
    case Do::Discover:
      if (!b.discover()) { toast("Sending failed", gfx::BAD); return; }
      home();
      setTab(2);
      heardPos = ListPos();
      toast("Asking who is nearby...", gfx::ACC, 6000);
      return;
    case Do::AddChannel: openEdit(Ask::ChannelName, "Add a channel", "#name joins a public topic, any other name a private channel", "", 31); return;
    case Do::ShowQr: {
      Status st;
      b.status(st);
      b.settings(s);
      char hex[65], name[97];
      text::hex(hex, st.key, 32);
      size_t o = 0;
      for (const char *p = s.name; *p && o < sizeof name - 4; p++) {
        if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || strchr("-_.~", *p)) name[o++] = *p;
        else o += snprintf(name + o, 4, "%%%02X", (uint8_t)*p);
      }
      name[o] = 0;
      char url[sizeof qrText];
      if (snprintf(url, sizeof url, "meshcore://contact/add?name=%s&public_key=%s&type=1", name, hex) >= (int)sizeof url)
        snprintf(url, sizeof url, "meshcore://contact/add?name=Cardputer&public_key=%s&type=1", hex);
      showQr(s.name, url, "Scan it in the MeshCore app");
      return;
    }
    case Do::ChannelQr: {
      char hex[33], url[sizeof qrText], name[97];
      text::hex(hex, chatKey, 16);
      size_t o = 0;
      for (const char *p = chatName; *p && o < sizeof name - 4; p++) {
        if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) name[o++] = *p;
        else o += snprintf(name + o, 4, "%%%02X", (uint8_t)*p);
      }
      name[o] = 0;
      snprintf(url, sizeof url, "meshcore://channel/add?name=%s&secret=%s", name, hex);
      showQr(chatName, url, "Scan it in the MeshCore app");
      return;
    }
    case Do::WebPage: showWebPage(); return;
    case Do::WebSwitch: // asked by showWebPage
      b.settings(s);
      s.link = s.ssid[0] ? Link::WiFi : Link::Hotspot;
      b.apply(s, true);
      b.restart();
      return;
    case Do::Wifi: openWifi(); return;
    case Do::WifiSwitch: saveSettings(); b.restartForWifi(); return; // asked by openWifi
    case Do::WifiSearch: searchNetworks(); return;
    case Do::WifiHidden: joining = false; openEdit(Ask::WifiName, "Hidden network", "Its exact name, capital letters count", "", 32); return;
    case Do::OpenSettings: openSettings(); return;
    case Do::Restart: saveSettings(); b.restart(); return;
    case Do::PowerOff:
      if (!confirmed) { confirm("Switch the Cardputer off? Messages will not be received.", Do::PowerOff); return; }
      saveSettings();
      b.powerOff();
      return;

    case Do::SortRecent: case Do::SortName: case Do::SortDistance: sortBy = what; nodesPos = ListPos(); buildNodes(); return;
    case Do::ShowAll: case Do::ShowPeople: case Do::ShowRepeaters: case Do::ShowRooms: showOnly = what; nodesPos = ListPos(); buildNodes(); return;

    case Do::NodeInfo: openNode(chatKey, 32); return;
    case Do::Mute: b.setMuted(chatKey, true); toast("Muted: no sound, no pop-up"); return;
    case Do::Unmute: b.setMuted(chatKey, false); toast("Sounds and pop-ups are back"); return;
    case Do::RemoveChannel:
      if (!confirmed) { snprintf(t, sizeof t, "Remove %s? You need its key to join again. The history stays on the card.", chatName); confirm(t, what); return; }
      if (!loadChatInfo()) { home(); toast("It was removed already"); return; }
      if (b.removeChannel(chatSlot)) { home(); rowsRev = 0xFFFFFFFF; rowCount = 0; toast("Channel removed"); }
      return;
    case Do::RemoveChat:
      if (!confirmed) { snprintf(t, sizeof t, "Remove %s from Chats? Its messages are deleted, the contact stays.", chatName); confirm(t, what); return; }
      b.dropSending(chatKey);
      b.chats().forget(false, chatKey);
      home();
      rowsRev = 0xFFFFFFFF;
      rowCount = 0;
      toast("Chat removed");
      return;
    case Do::Legend: openLegend(); return;
    case Do::ClearHistory:
      if (!confirmed) { snprintf(t, sizeof t, "Delete all messages of %s from the card?", chatName); confirm(t, what); return; }
      b.chats().forget(isChannel, chatKey);
      sel = -1;
      return;
    case Do::CancelSending: toast(!isChannel && b.cancelSending(chatKey) ? "Stopped sending" : "Nothing is on its way"); return;

    case Do::Message: { uint8_t k[32]; memcpy(k, nodeKey, 32); openChat(false, k); return; }
    case Do::Ping: if (!b.startTrace(nodeKey)) toast("Sending failed", gfx::BAD); textScroll = 1000; return;
    case Do::Join: openEdit(Ask::RoomPassword, "Join the room", "Room password, often empty or 'hello'", "", 15); return;
    case Do::ForgetRoute: b.forgetRoute(nodeKey); toast("Route forgotten, the next message goes everywhere"); return;
    case Do::Star: b.setFavourite(nodeKey, true); return;
    case Do::Unstar: b.setFavourite(nodeKey, false); return;
    case Do::RemoveContact:
      if (!confirmed) { snprintf(t, sizeof t, "Delete this contact? It comes back with its next announcement."); confirm(t, what); return; }
      if (b.removeContact(nodeKey)) { pop(); orderAt = 0; toast("Deleted"); }
      return;

    case Do::Reply: {
      char name[33];
      text::splitSender(picked.text, name, sizeof name);
      pop();
      sel = -1;
      if (isChannel && name[0]) { snprintf(t, sizeof t, "@[%s] ", name); box.set(t); }
      return;
    }
    case Do::Resend: pop(); sel = -1; box.set(picked.text); send(); return;
    case Do::ToBox: { char name[33]; const char *m = isChannel && !picked.out ? text::splitSender(picked.text, name, sizeof name) : picked.text; pop(); sel = -1; box.set(m); return; }
  }
}

void App::showWebPage() {
  Status st;
  char t[120], url[sizeof qrText];
  b.status(st);
  b.settings(s);
  if (st.link == Link::Bluetooth) {
    snprintf(t, sizeof t, "The web page needs %.40s instead of Bluetooth. Restart with it now?", s.ssid[0] ? "Wi-Fi" : "a hotspot");
    confirm(t, Do::WebSwitch);
  } else if (st.link == Link::Hotspot) {
    // the format phones know, special characters are escaped
    size_t o = snprintf(url, sizeof url, "WIFI:T:WPA;S:");
    for (int part = 0; part < 2; part++) {
      for (const char *p = part ? st.webKey : st.hotspot; *p && o < sizeof url - 12; p++) { if (strchr("\\;,:\"", *p)) url[o++] = '\\'; url[o++] = *p; }
      o += snprintf(url + o, sizeof url - o, part ? ";;" : ";P:");
    }
    snprintf(t, sizeof t, "Join with the password %s and open %s", st.webKey, st.address);
    showQr(st.hotspot, url, t);
  } else if (!st.address[0]) toast("Not connected to Wi-Fi yet", gfx::WARN);
  else {
    snprintf(url, sizeof url, "http://%s/", st.address);
    snprintf(t, sizeof t, "On the same Wi-Fi. Password: %s", st.webKey);
    showQr(st.address, url, t);
  }
}

// ------------------------------------------------------------------ Wi-Fi networks
void App::openWifi() {
  Status st;
  b.status(st);
  if (st.link == Link::WiFi) { showNetworks(); return; }
  confirm(st.link == Link::Hotspot ? "This switches the hotspot off. Restart and show the Wi-Fi networks?" : "This switches Bluetooth off. Restart and show the Wi-Fi networks?", Do::WifiSwitch);
}

void App::showNetworks() {
  push(Page::Wifi);
  searchNetworks();
}

void App::searchNetworks() {
  joining = false;
  wifiPos = ListPos();
  b.settings(s); // which one is saved
  b.findNetworks();
}

void App::askWifiPassword() { openEdit(Ask::WifiPassword, netName, "Wi-Fi password. Empty for an open network", netPassword, 63); }

void App::join() {
  joining = true;
  b.joinNetwork(netName, netPassword);
}

/** A network is saved only once it works, so a typing mistake never leaves the device without a connection. */
void App::watchJoining() {
  Wifi w = b.wifi();
  if (w == Wifi::Joining || w == Wifi::Idle) return;
  joining = false;
  dirty = true;
  bool here = page() == Page::Wifi;
  if (w == Wifi::On) {
    b.settings(s);
    text::copy(s.ssid, sizeof s.ssid, netName);
    text::copy(s.password, sizeof s.password, netPassword);
    s.link = Link::WiFi;
    b.apply(s, true);
    unsaved = false;
    if (here) { pop(); showWebPage(); } else toast("Connected to Wi-Fi", gfx::GOOD);
  } else {
    if (here && w == Wifi::BadPassword) askWifiPassword();
    toast(w == Wifi::BadPassword ? "Refused. Check the password" : "No answer from this network", gfx::BAD, 4000);
    bool choosing = false; // below a menu or the settings it is still open
    for (int i = 0; i <= depth; i++) choosing |= stack[i] == Page::Wifi;
    if (!choosing) rejoin();
  }
}

/** Back to the network that is saved. False when there is none. */
bool App::rejoin() {
  if (b.wifi() == Wifi::On) return true;
  b.settings(s);
  if (s.link != Link::WiFi || !s.ssid[0]) return false;
  b.joinNetwork(s.ssid, s.password);
  return true;
}

void App::leaveWifi() {
  if (joining) { searchNetworks(); return; }
  pop();
  toastOn = false; // it would cover the question
  if (!rejoin()) confirm(s.link == Link::Hotspot ? "No network chosen. Restart with the hotspot?" : "No network chosen. Restart with Bluetooth?", Do::Restart);
}

void App::showQr(const char *title, const char *t, const char *note) {
  text::copy(qrNote, sizeof qrNote, note);
  text::copy(qrTitle, sizeof qrTitle, title);
  text::copy(qrText, sizeof qrText, t);
  push(Page::Qr);
}

// ------------------------------------------------------------------ questions
void App::openEdit(Ask a, const char *title, const char *hint, const char *value, size_t limit) {
  ask = a;
  text::copy(editTitle, sizeof editTitle, title);
  text::copy(editHint, sizeof editHint, hint);
  field.limit(limit);
  field.set(value);
  push(Page::Edit);
}

static bool number(const char *t, float lo, float hi, float &v) {
  char *e;
  float x = strtof(t, &e);
  if (e == t || *e || !(x >= lo && x <= hi)) return false;
  v = x;
  return true;
}

void App::editDone() {
  const char *t = field.c_str();
  if (ask == Ask::ChannelName) {
    if (field.empty()) return;
    text::copy(newChannel, sizeof newChannel, t);
    if (t[0] == '#') {
      uint8_t secret[16];
      b.hashtagSecret(t, secret);
      pop();
      bool ok = b.addChannel(newChannel, secret);
      if (ok) openChat(true, secret);
      else toast("No free place for a channel", gfx::BAD);
      return;
    }
    pop();
    openEdit(Ask::ChannelKey, newChannel, "32 hex digits of its key. Leave empty to make a new one", "", 32);
    return;
  }
  if (ask == Ask::ChannelKey) {
    uint8_t secret[16];
    if (field.empty()) b.hashtagSecret("", secret); // a new random one
    else if (text::unhex(secret, 16, t) != 16) { toast("The key has 32 digits 0-9, a-f", gfx::BAD); return; }
    pop();
    bool ok = b.addChannel(newChannel, secret);
    if (ok) openChat(true, secret);
    else toast("No free place for a channel", gfx::BAD);
    return;
  }
  if (ask == Ask::WifiName) {
    if (field.empty()) return;
    text::copy(netName, sizeof netName, t);
    netPassword[0] = 0;
    pop();
    askWifiPassword();
    return;
  }
  if (ask == Ask::WifiPassword) {
    if (!field.empty() && field.size() < 8) { toast("It has at least 8 characters", gfx::BAD); return; }
    text::copy(netPassword, sizeof netPassword, t);
    pop();
    join();
    return;
  }
  if (ask == Ask::RoomPassword) {
    char pass[16];
    text::copy(pass, sizeof pass, t);
    pop();
    toast(b.login(nodeKey, pass) ? "Asking the room to let you in..." : "Sending failed", gfx::ACC, 8000);
    return;
  }

  float v;
  bool ok = true;
  switch (editing) {
    case Set::Name: ok = !field.empty(); if (ok) text::copy(s.name, sizeof s.name, t); break;
    case Set::Freq: ok = number(t, 860, 928, v); if (ok) s.freq = v; break;
    case Set::Scope: text::copy(s.scope, sizeof s.scope, t[0] == '#' ? t + 1 : t); break;
    case Set::Password: ok = field.empty() || field.size() >= 8; if (ok) { text::copy(s.password, sizeof s.password, t); restartNeeded = true; } break;
    case Set::WebKey: ok = field.size() >= 8; for (const char *p = t; *p; p++) ok &= *p > 32 && *p < 127; if (ok) text::copy(s.webKey, sizeof s.webKey, t); break;
    case Set::Pin: ok = number(t, 0, 999999, v) && (v == 0 || field.size() == 6) && t[0] != '-'; if (ok) { s.pin = strtoul(t, nullptr, 10); restartNeeded = true; } break;
    case Set::Battery: ok = number(t, 3000, 4400, v) && b.calibrateBattery((uint16_t)v); break;
    case Set::Clock: {
      int y, mo, d, h, mi;
      ok = sscanf(t, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) == 5 && y >= 2026 && y < 2100 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 && h >= 0 && h < 24 && mi >= 0 && mi < 60;
      if (ok) {
        int yy = y - (mo <= 2), yoe = yy % 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        int64_t days = (int64_t)(yy / 400) * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
        b.setClock((uint32_t)(days * 86400 + h * 3600 + mi * 60 - s.tz * 3600));
      }
      break;
    }
    default: break;
  }
  if (!ok) { toast("That does not look right", gfx::BAD); return; }
  settingChanged();
  pop();
  if (editing == Set::WebKey) { // works at once
    Status st;
    b.status(st);
    if (st.link == Link::Hotspot) toast("Join the hotspot again with the new password", gfx::GOOD, 5000);
    else if (st.link == Link::WiFi) toast("Log in again with the new password", gfx::GOOD, 5000);
  }
}

// ------------------------------------------------------------------ settings
bool App::isHeader(Set i) { return i == Set::HYou || i == Set::HRadio || i == Set::HScreen || i == Set::HSound || i == Set::HLink || i == Set::HDevice; }

void App::openSettings() {
  b.settings(s);
  setPos = ListPos();
  setPos.sel = 1;
  push(Page::Settings);
}

void App::settingChanged() {
  b.apply(s, false);
  gfx::theme(canvas, s.light);
  unsaved = dirty = true;
  saveAt = b.ms() + 1500;
}

void App::settingsChanged() {
  if (unsaved) return; // what is being typed here wins
  Settings now;
  b.settings(now);
  if (!memcmp((void *)&now, (void *)&s, sizeof s)) return;
  s = now;
  gfx::theme(canvas, s.light);
  dirty = true;
}

void App::saveSettings() {
  if (!unsaved) return;
  unsaved = false;
  b.apply(s, true);
}

void App::settingValue(Set i, char *t, size_t n) {
  auto yes = [&](bool v) { snprintf(t, n, "%s", v ? "On" : "Off"); };
  switch (i) {
    case Set::Name: snprintf(t, n, "%s", s.name); break;
    case Set::SharePos: yes(s.sharePosition); break;
    case Set::Tz: snprintf(t, n, "UTC%+d", s.tz); break;
    case Set::Clock: text::when(t, n, b.now(), b.now(), s.tz); if (!t[0]) snprintf(t, n, "not set"); break;
    case Set::Preset: { int p = radio::presetOf(s.freq, s.bw, s.sf, s.cr); snprintf(t, n, "%s", p < 0 ? "own" : radio::PRESETS[p].name); break; }
    case Set::Freq: snprintf(t, n, "%.3f MHz", s.freq); break;
    case Set::Bw: snprintf(t, n, "%g kHz", s.bw); break;
    case Set::Sf: snprintf(t, n, "%u", s.sf); break;
    case Set::Cr: snprintf(t, n, "%u", s.cr); break;
    case Set::Power: snprintf(t, n, "%d dBm", s.power); break;
    case Set::Hash: snprintf(t, n, "%u byte%s", s.hashSize, s.hashSize > 1 ? "s" : ""); break;
    case Set::Scope: snprintf(t, n, "%s", s.scope[0] ? s.scope : "none"); break;
    case Set::Bright: snprintf(t, n, "%u of 10", s.brightness); break;
    case Set::Off: if (!s.screenOff) snprintf(t, n, "never"); else if (s.screenOff < 60) snprintf(t, n, "%u s", s.screenOff); else snprintf(t, n, "%u min", s.screenOff / 60); break;
    case Set::Theme: snprintf(t, n, "%s", s.light ? "Light" : "Dark"); break;
    case Set::Wake: yes(s.wake); break;
    case Set::Volume: if (s.volume) snprintf(t, n, "%u of 10", s.volume); else snprintf(t, n, "silent"); break;
    case Set::Clicks: yes(s.clicks); break;
    case Set::Link: snprintf(t, n, "%s", s.link == Link::WiFi ? "Wi-Fi" : s.link == Link::Hotspot ? "Own hotspot" : "Bluetooth"); break;
    case Set::Ssid: snprintf(t, n, "%s", s.ssid[0] ? s.ssid : "not set"); break;
    case Set::Password: snprintf(t, n, "%s", s.password[0] ? "********" : "none"); break;
    case Set::WebKey: snprintf(t, n, "%s", s.webKey); break;
    case Set::Apps: yes(s.apps); break;
    case Set::Pin: if (s.pin) snprintf(t, n, "%06u", (unsigned)s.pin); else snprintf(t, n, "new each start"); break;
    case Set::Gps: yes(s.gps); break;
    case Set::Sleep: yes(s.sleep); break;
    case Set::AutoAdd: yes(s.autoAdd); break;
    case Set::Refresh: yes(s.refresh); break;
    case Set::Log: yes(s.log); break;
    case Set::Battery: { Status st; b.status(st); snprintf(t, n, "%u mV", st.millivolts); break; }
    default: t[0] = 0;
  }
}

void App::settingStep(Set i, int d) {
  auto step = [&](auto &v, int lo, int hi) { int x = (int)v + d; if (x < lo || x > hi) return; v = x; settingChanged(); };
  auto flip = [&](bool &v) { v = !v; settingChanged(); };
  switch (i) {
    case Set::SharePos: flip(s.sharePosition); break;
    case Set::Tz: step(s.tz, -12, 14); break;
    case Set::Sf: step(s.sf, 5, 12); break;
    case Set::Cr: step(s.cr, 5, 8); break;
    case Set::Power: step(s.power, -9, 22); break;
    case Set::Hash: step(s.hashSize, 1, 3); break;
    case Set::Bw: { int k = 0; while (k < len(BANDWIDTHS) - 1 && BANDWIDTHS[k] < s.bw - 0.05f) k++; k += d; if (k < 0 || k >= len(BANDWIDTHS)) break; s.bw = BANDWIDTHS[k]; settingChanged(); break; }
    case Set::Bright: step(s.brightness, 1, 10); break;
    case Set::Off: { int k = 0; while (k < len(OFF_TIMES) - 1 && OFF_TIMES[k] != s.screenOff) k++; k += d; if (k < 0 || k >= len(OFF_TIMES)) break; s.screenOff = OFF_TIMES[k]; settingChanged(); break; }
    case Set::Theme: flip(s.light); break;
    case Set::Wake: flip(s.wake); break;
    case Set::Volume: step(s.volume, 0, 10); b.sound(Sound::Good); break;
    case Set::Clicks: flip(s.clicks); break;
    case Set::Link:
      s.link = (Link)(((int)s.link + d + (int)Link::COUNT) % (int)Link::COUNT);
      if (s.link == Link::WiFi && !s.ssid[0]) {
        s.link = d > 0 ? Link::Hotspot : Link::Bluetooth;
        toast("First choose one under Wi-Fi network", gfx::WARN);
      }
      restartNeeded = true;
      settingChanged();
      break;
    case Set::Apps:
      restartNeeded = true;
      flip(s.apps);
      if (s.apps) toast("Anyone on your Wi-Fi can use it, there is no password", gfx::WARN, 5000);
      break;
    case Set::Gps: flip(s.gps); break;
    case Set::Sleep: flip(s.sleep); break;
    case Set::AutoAdd: flip(s.autoAdd); break;
    case Set::Refresh:
      flip(s.refresh);
      if (s.refresh) toast("The receiver starts anew every 4 s, against deafness", gfx::ACC, 5000);
      break;
    case Set::Log:
      flip(s.log);
      if (s.log) toast("Signals and your position are kept on the card", gfx::WARN, 5000);
      break;
    case Set::Preset: case Set::Name: case Set::Freq: case Set::Scope: case Set::Ssid: case Set::Password: case Set::WebKey: case Set::Pin: case Set::Battery: case Set::Clock: if (d > 0) settingEnter(i); break;
    default: break;
  }
}

void App::settingEnter(Set i) {
  char t[40];
  editing = i;
  switch (i) {
    case Set::Name: openEdit(Ask::Setting, "Your name", "Everybody on the mesh sees it", s.name, 31); break;
    case Set::Freq: snprintf(t, sizeof t, "%.3f", s.freq); openEdit(Ask::Setting, "Frequency in MHz", "Must be the same as in the network around you", t, 8); break;
    case Set::Scope: openEdit(Ask::Setting, "Region scope", "Only repeaters of this region pass your messages on. Empty: all", s.scope, 30); break;
    case Set::Ssid: openWifi(); break;
    case Set::Password: openEdit(Ask::Setting, "Wi-Fi password", "Empty for an open network, else at least 8 characters", s.password, 63); break;
    case Set::WebKey: openEdit(Ask::Setting, "Web and hotspot password", "8 to 16 letters, digits or signs, no spaces", s.webKey, 16); break;
    case Set::Pin: snprintf(t, sizeof t, "%06u", (unsigned)s.pin); openEdit(Ask::Setting, "Bluetooth PIN", "Six digits, or 0 for a new one at every start", s.pin ? t : "0", 6); break;
    case Set::Battery: { Status st; b.status(st); snprintf(t, sizeof t, "%u", st.millivolts); openEdit(Ask::Setting, "Real battery voltage", "In millivolts, measured with a meter", t, 4); break; }
    case Set::Clock: {
      uint32_t n = b.now();
      int64_t z = ((int64_t)n + s.tz * 3600) / 86400 + 719468, era = z / 146097;
      unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
      unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, sec = (unsigned)(((int64_t)n + s.tz * 3600) % 86400);
      unsigned mo = mp < 10 ? mp + 3 : mp - 9;
      snprintf(t, sizeof t, "%04u-%02u-%02u %02u:%02u", (unsigned)(yoe + era * 400 + (mo <= 2)), mo, doy - (153 * mp + 2) / 5 + 1, sec / 3600, sec / 60 % 60);
      openEdit(Ask::Setting, "Date and time", "GPS or a phone sets it too", t, 16);
      break;
    }
    case Set::Preset: pickFor = i; pickPos = ListPos(); { int p = radio::presetOf(s.freq, s.bw, s.sf, s.cr); moveIn(pickPos, pickCount(), 7, p < 0 ? 0 : p); } push(Page::Pick); break;
    default: settingStep(i, 1);
  }
}

int App::pickCount() const { return radio::PRESET_COUNT; }

void App::pickLabel(int i, char *t, size_t n) const { snprintf(t, n, "%s", radio::PRESETS[i].name); }

void App::pickTake(int i) {
  const radio::Preset &p = radio::PRESETS[i];
  s.freq = p.freq;
  s.bw = p.bw;
  s.sf = p.sf;
  s.cr = p.cr;
  if (p.hash) s.hashSize = p.hash;
  settingChanged();
  toast("The radio uses it already", gfx::GOOD);
}

// ------------------------------------------------------------------ words
void App::hashName(const uint8_t *hash, uint8_t n, char *t, size_t size, bool relay) {
  char name[33];
  int hits = b.match(hash, n, relay, name, sizeof name);
  if (hits == 1) snprintf(t, size, n == 1 ? "%.30s?" : "%.32s", name); // one byte fits many stations, so only probably
  else { char h[9]; text::hex(h, hash, n > 4 ? 4 : n); snprintf(t, size, "%s", h); }
}

void App::routeText(uint8_t pathLen, const uint8_t *path, size_t room, char *t, size_t size) {
  int hops = pathLen & 63, hs = (pathLen >> 6) + 1;
  size_t o = 0;
  t[0] = 0;
  for (int i = 0; i < hops; i++) {
    char name[40];
    if ((size_t)((i + 1) * hs) > room) { snprintf(t + o, size - o, "%s\xE2\x80\xA6", i ? " \xE2\x80\xBA " : ""); return; }
    hashName(path + i * hs, hs, name, sizeof name);
    int w = snprintf(t + o, size - o, "%s%s", i ? " \xE2\x80\xBA " : "", name);
    if (w < 0 || o + w >= size) return;
    o += w;
  }
}

void App::hopsText(uint8_t pathLen, char *t, size_t n) {
  int h = pathLen & 63;
  if (pathLen == 0xFF) snprintf(t, n, "no route");
  else if (!h) snprintf(t, n, "direct");
  else snprintf(t, n, "%d hop%s", h, h > 1 ? "s" : "");
}

void App::ago(uint32_t ms, char *t, size_t n) { text::age(t, n, (b.ms() - ms) / 1000); }

bool App::ownPosition(double &lat, double &lon) {
  Status st;
  b.status(st);
  lat = st.lat;
  lon = st.lon;
  return geo::valid(lat, lon);
}

bool App::distanceTo(const Contact &c, double &km, double *deg) {
  static double lat, lon;
  static uint32_t at = 0;
  static bool ok = false;
  if (!at || b.ms() - at > 2000) { ok = ownPosition(lat, lon); at = b.ms() | 1; }
  double la = c.lat6 / 1e6, lo = c.lon6 / 1e6;
  if (!ok || !geo::valid(la, lo)) return false;
  km = geo::km(lat, lon, la, lo);
  if (deg) *deg = geo::bearing(lat, lon, la, lo);
  return true;
}

gfx::Icon App::typeIcon(uint8_t t) { return t == 2 ? gfx::TOWER : t == 3 ? gfx::ROOM : t == 4 ? gfx::SENSOR : gfx::PERSON; }
const char *App::typeName(uint8_t t) { return t == 1 ? "Person" : t == 2 ? "Repeater" : t == 3 ? "Room" : t == 4 ? "Sensor" : "Unknown"; }
Color App::snrColor(int n) { return n >= 3 ? gfx::GOOD : n == 2 ? gfx::WARN : gfx::BAD; }
