#include "CardputerMesh.h"

void CardputerMesh::begin() {
  uint32_t kept = rtc_clock.getCurrentTime(); // survives a restart, but MeshCore replaces it with the time of the newest contact
  MyMesh::begin();
  for (int i = 0; i < contactCount(); i++) _clock.saved(contactAt(i)->last_advert_timestamp);
  uint32_t newest = rtc_clock.getCurrentTime();
  _clock.sure = rtc_clock.sure; // then it beats the contacts: some stations are days ahead
  rtc_clock.guess(_clock.sure ? kept : _clock.start(std::max(kept, newest)));
  repairContacts();
  _store.loadCustomPrefs(custom);
  if (!_store.loadUiPrefs(ui) && getNodePrefs()->buzzer_quiet) ui.volume = 0; // first start after the original firmware
  memset(_raw, 0, sizeof _raw);
  memset(_seen, 0, sizeof _seen);
  memset(_adverts, 0, sizeof _adverts);
  chats.begin();
  setLog(ui.log);
}

bool CardputerMesh::clockSure() const { return rtc_clock.known || _clock.sure; }

/** Contacts saved while the clock was ahead would bring the wrong time back at the next start. */
void CardputerMesh::repairContacts() {
  uint32_t now = rtc_clock.getCurrentTime();
  bool changed = false;
  for (int i = 0; i < contactCount(); i++) {
    ContactInfo *c = contactAt(i);
    bool signedOk = text::clockSet(c->last_advert_timestamp) && c->last_advert_timestamp <= now + 60;
    if (c->lastmod <= now + 60 && !(c->lastmod == 1 && signedOk && clockSure())) continue;
    c->lastmod = signedOk ? c->last_advert_timestamp : 1; // 1: unknown, phones never ask for 0
    changed = true;
  }
  if (changed) _store.saveContacts(this, [](const ContactInfo &x) { return x.type != ADV_TYPE_NONE; });
}

void CardputerMesh::savePrefs() {
  MyMesh::savePrefs();
  _store.saveCustomPrefs(custom);
  _store.saveUiPrefs(ui);
}

void CardputerMesh::setLog(bool on) {
  if (on == log.on) return;
  if (!on) log.flush();
  log.on = on;
  if (!on) return;
  log.loop(getRTCClock()->getCurrentTime(), clockSure(), millis());
  _damaged = radio_driver.getPacketsRecvErrors();
  logRadio();
}

void CardputerMesh::logRadio() {
  const NodePrefs &p = *getNodePrefs();
  char t[100];
  snprintf(t, sizeof t, "%s %.3f MHz SF%u BW%g CR%u %d dBm gain %s refresh %u s reset %d", PLUS_VERSION, p.freq, p.sf, p.bw, p.cr, p.tx_power_dbm, radio_driver.getRxBoostedGainMode() ? "boosted" : "normal", p.agc_reset_interval * 4u, (int)esp_reset_reason());
  log.note("start", t);
}

void CardputerMesh::flush() {
  log.flush();
  if (hasPendingWork()) _store.saveContacts(this, [](const ContactInfo &c) { return c.type != ADV_TYPE_NONE; });
}

void CardputerMesh::loop() {
  log.loop(getRTCClock()->getCurrentTime(), clockSure(), millis());
  MyMesh::loop();
  uint32_t now = millis(), clock = getRTCClock()->getCurrentTime(), damaged = radio_driver.getPacketsRecvErrors();
  if (damaged != _damaged) log.damaged(_damaged = damaged);
  if ((rtc_clock.known && !_clockWasKnown) || (clockSure() && !rtc_clock.sure) || clock + 60 < _lastClock) repairContacts(); // GPS, a phone, the owner or other stations have corrected it
  _clockWasKnown = rtc_clock.known;
  _lastClock = clock;
  rtc_clock.sure = clockSure();
  _outbox.loop(now);
  if (trace.state == 1 && now - _traceAt > 15000) { trace.state = 3; _ui.changed(); }
  if (_loginUntil && (int32_t)(now - _loginUntil) >= 0) { _loginUntil = 0; _ui.loginResult(false, false); }
}

bool CardputerMesh::idle() const {
  return !_outbox.busy() && !hasPendingWork() && trace.state != 1 && !_loginUntil && millis() - _lastRx > 3000 && _radio->isInRecvMode();
}

// ------------------------------------------------------------------ receiving
void CardputerMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {
  MyMesh::logRxRaw(snr, rssi, raw, len);
  uint32_t now = _lastRx = millis();
  static mesh::Packet p;
  if (len < 3 || !p.readFrom(raw, len)) return;

  radio::PacketNote n;
  n.ms = now;
  n.rssi = rssi;
  n.snr4 = snr * 4;
  n.type = p.getPayloadType();
  n.hops = p.getPathHashCount();
  n.len = len;
  n.flood = p.isRouteFlood();
  n.from = radio::originOf(n.flood, n.type, p.path_len, p.path, p.payload, p.payload_len);
  feed.add(n);
  log.received(n);
  heard.note(n.from, n.rssi, n.snr4, now);

  Heard &h = _raw[_nextRaw++ % 8];
  memcpy(h.head, p.payload, sizeof h.head);
  h.len = p.payload_len;
  h.path = p.path_len;
  h.rssi = rssi;
  _ui.changed();
}

void CardputerMesh::logTx(mesh::Packet *pkt, int len) {
  MyMesh::logTx(pkt, len);
  log.sent(pkt->getPayloadType(), pkt->getPathHashCount(), len, pkt->isRouteFlood(), true);
}
void CardputerMesh::logTxFail(mesh::Packet *pkt, int len) {
  MyMesh::logTxFail(pkt, len);
  log.sent(pkt->getPayloadType(), pkt->getPathHashCount(), len, pkt->isRouteFlood(), false);
}

mesh::DispatcherAction CardputerMesh::onRecvPacket(mesh::Packet *pkt) {
  uint8_t type = pkt->getPayloadType(), hops = pkt->getPathHashCount(), size = pkt->getPathHashSize();
  if (pkt->isRouteFlood() && hops && (type == PAYLOAD_TYPE_GRP_TXT || type == PAYLOAD_TYPE_TXT_MSG)) {
    uint8_t hash[MAX_HASH_SIZE], by[3] = { 0 };
    pkt->calculatePacketHash(hash);
    for (auto &s : _sent) {
      if (!s.id || memcmp(s.hash, hash, sizeof hash)) continue;
      memcpy(by, pkt->path + (hops - 1) * size, size > 3 ? 3 : size); // the last station on the path is the one we hear
      bool known = s.count == 8;
      for (int i = 0; i < s.count; i++) known |= !memcmp(s.by[i], by, 3);
      if (known) break;
      memcpy(s.by[s.count++], by, 3);
      chats.repeated(s.channel, s.key, s.id, by, size);
      log.repeated(by, size);
      _ui.changed();
      break;
    }
  }
  return MyMesh::onRecvPacket(pkt);
}

bool CardputerMesh::isRepeat(const uint8_t *key, uint32_t sent, const char *text) {
  uint32_t h = 2166136261u;
  for (const char *p = text; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
  for (auto &s : _seen) if (s.sent == sent && s.text == h && !memcmp(s.key, key, 4)) return true;
  Seen &s = _seen[_nextSeen++ % 10];
  memcpy(s.key, key, 4);
  s.sent = sent;
  s.text = h;
  return false;
}

void CardputerMesh::receive(bool channel, const uint8_t *key, const char *title, const mesh::Packet *pkt, const char *msg) {
  chat::Message m;
  m.clear();
  text::copy(m.text, sizeof m.text, msg);
  m.id = 1;
  m.time = getRTCClock()->getCurrentTime();
  m.snr4 = pkt->_snr;
  for (int i = 1; i <= 8; i++) {
    const Heard &h = _raw[(_nextRaw + 8 - i) % 8];
    if (h.len == pkt->payload_len && h.path == pkt->path_len && !memcmp(h.head, pkt->payload, sizeof h.head)) { m.rssi = h.rssi; break; }
  }
  if (pkt->isRouteFlood()) {
    m.hashSize = pkt->getPathHashSize();
    m.hops = pkt->getPathHashCount();
    memcpy(m.via, pkt->path, std::min<size_t>(sizeof m.via, m.hashSize * m.hops));
  }
  bool mention = text::mentions(m.text, getNodePrefs()->node_name);
  bool ok = chats.add(channel, key, m, _ui.showing(channel, key), mention);
  _ui.arrived(channel, key, title, m.text, mention);
  saved(ok, false);
}
/** Says when messages get lost: always to whoever writes one, for received ones once a minute. */
void CardputerMesh::saved(bool ok, bool sent) {
  if (ok || (!sent && _lostAt && millis() - _lostAt < 60000)) return;
  _lostAt = millis() | 1;
  _ui.notSaved();
}

void CardputerMesh::onMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sent, const char *msg) {
  MyMesh::onMessageRecv(from, pkt, sent, msg);
  if (!isRepeat(from.id.pub_key, sent, msg)) receive(false, from.id.pub_key, from.name, pkt, msg);
}

void CardputerMesh::onSignedMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sent, const uint8_t *author, const char *msg) {
  MyMesh::onSignedMessageRecv(from, pkt, sent, author, msg);
  if (isRepeat(from.id.pub_key, sent, msg)) return;
  // a post in a room: shown with its author, like on a channel
  char name[33], line[chat::TEXT_MAX + 36];
  ContactInfo *c = lookupContactByPubKey(author, 4);
  if (!memcmp(author, self_id.pub_key, 4)) text::copy(name, sizeof name, getNodePrefs()->node_name);
  else if (c && c->type != ADV_TYPE_NONE) text::copy(name, sizeof name, c->name);
  else text::hex(name, author, 4);
  snprintf(line, sizeof line, "%s: %s", name, msg);
  receive(false, from.id.pub_key, from.name, pkt, line);
}

void CardputerMesh::onChannelMessageRecv(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint32_t sent, const char *msg) {
  MyMesh::onChannelMessageRecv(channel, pkt, sent, msg);
  ChannelDetails d;
  int idx = findChannelIdx(channel);
  if (idx < 0 || !getChannel(idx, d)) strcpy(d.name, "Channel");
  receive(true, channel.secret, d.name, pkt, msg);
}

void CardputerMesh::onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t *path) {
  MyMesh::onDiscoveredContact(contact, is_new, path_len, path);
  if (path && !rtc_clock.known) {
    uint32_t t = _clock.heard(contact.id.pub_key, contact.last_advert_timestamp, rtc_clock.getCurrentTime(), esp_timer_get_time() / 1000000);
    if (t) {
      rtc_clock.guess(t);
      contact.lastmod = std::min(contact.lastmod, t);
      repairContacts();
    }
  }
  if (path && mesh::Packet::isValidPathLen(path_len)) {
    Advert *a = &_adverts[0];
    for (auto &x : _adverts) {
      if (x.ms && !memcmp(x.key, contact.id.pub_key, sizeof x.key)) { a = &x; break; }
      if (a->ms && (!x.ms || (int32_t)(x.ms - a->ms) < 0)) a = &x;
    }
    memcpy(a->key, contact.id.pub_key, sizeof a->key);
    a->pathLen = path_len;
    memcpy(a->path, path, std::min<size_t>(sizeof a->path, (path_len & 63) * ((path_len >> 6) + 1)));
    a->ms = millis() | 1;
  }
  _ui.changed();
}

bool CardputerMesh::advertOf(const uint8_t *key, Advert &a) const {
  for (auto &x : _adverts) if (x.ms && !memcmp(x.key, key, sizeof x.key)) { a = x; return true; }
  return false;
}

// ------------------------------------------------------------------ sending
uint16_t CardputerMesh::newId() {
  uint16_t id = getRTCClock()->getCurrentTimeUnique(); // 0 and 1 mean something else in the history
  return id > 1 ? id : id + 2;
}

bool CardputerMesh::sendDirect(const uint8_t key[32], const char *msg) {
  if (!contactBy(key) || !_outbox.room()) return false;
  uint32_t t = getRTCClock()->getCurrentTimeUnique();
  chat::Message m;
  m.clear();
  text::copy(m.text, sizeof m.text, msg);
  m.id = newId();
  m.out = true;
  m.time = getRTCClock()->getCurrentTime();
  m.state = chat::State::Sent;
  saved(chats.add(false, key, m, true), true);
  if (!_outbox.send(key, m.id, t, msg, millis())) chats.failed(key, m.id);
  _ui.changed();
  return true;
}

bool CardputerMesh::transmit(const Outgoing &m, uint32_t &ack, uint32_t &wait) {
  ContactInfo *c = contactBy(m.key);
  if (!c) return false;
  _sendingId = m.id;
  _sendingKey = m.key;
  int rc = sendMessage(*c, m.timestamp, m.attempt, m.text, ack, wait);
  _sendingId = 0;
  return rc != MSG_SEND_FAILED;
}

void CardputerMesh::outboxChanged(const Outgoing &m, chat::State state, uint32_t rtt) {
  if (state == chat::State::Sending) chats.sending(m.key, m.id, m.attempt);
  else if (state == chat::State::Failed) chats.failed(m.key, m.id);
  else {
    _acked = contactBy(m.key);
    chats.delivered(m.key, m.id, rtt);
    _ui.delivered();
  }
  _ui.changed();
}

ContactInfo *CardputerMesh::processAck(const uint8_t *data) {
  uint32_t code;
  memcpy(&code, data, 4);
  ContactInfo *other = MyMesh::processAck(data);
  _acked = nullptr;
  return _outbox.ack(code, millis()) ? _acked : other;
}

bool CardputerMesh::sending(uint16_t id, uint8_t &attempt, uint8_t &total) const {
  const Outgoing *m = _outbox.find(id);
  if (!m) return false;
  attempt = m->attempt;
  total = m->total;
  return true;
}

bool CardputerMesh::sendChannel(int slot, const char *msg) {
  ChannelDetails d;
  if (!getChannel(slot, d)) return false;
  chat::Message m;
  m.clear();
  text::copy(m.text, sizeof m.text, msg);
  m.id = newId();
  m.out = true;
  m.time = getRTCClock()->getCurrentTime();
  m.state = chat::State::Sent;
  _sendingId = m.id;
  _sendingKey = d.channel.secret;
  bool ok = sendGroupMessage(getRTCClock()->getCurrentTimeUnique(), d.channel, getNodePrefs()->node_name, msg, strlen(msg));
  _sendingId = 0;
  if (!ok) return false;
  saved(chats.add(true, d.channel.secret, m, true), true);
  _ui.changed();
  return true;
}

void CardputerMesh::remember(const mesh::Packet *pkt, bool channel) {
  if (!_sendingId) return; // sent by the phone
  Sent &s = _sent[_nextSent++ % 6];
  pkt->calculatePacketHash(s.hash);
  memset(s.key, 0, sizeof s.key);
  memcpy(s.key, _sendingKey, channel ? 16 : 32);
  s.id = _sendingId;
  s.channel = channel;
  s.count = 0;
}
void CardputerMesh::sendFloodScoped(const ContactInfo &recipient, mesh::Packet *pkt, uint32_t delay_millis) {
  if (pkt->getPayloadType() == PAYLOAD_TYPE_TXT_MSG) remember(pkt, false);
  MyMesh::sendFloodScoped(recipient, pkt, delay_millis);
}
void CardputerMesh::sendFloodScoped(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint32_t delay_millis) {
  if (pkt->getPayloadType() == PAYLOAD_TYPE_GRP_TXT) remember(pkt, true);
  MyMesh::sendFloodScoped(channel, pkt, delay_millis);
}

bool CardputerMesh::sendAdvert(bool flood) {
  NodePrefs *p = getNodePrefs();
  mesh::Packet *pkt = p->advert_loc_policy == ADVERT_LOC_NONE ? createSelfAdvert(p->node_name) : createSelfAdvert(p->node_name, sensors.node_lat, sensors.node_lon);
  if (!pkt) return false;
  if (flood) {
    TransportKey scope;
    memcpy(&scope.key, p->default_scope_key, sizeof scope.key);
    MyMesh::sendFloodScoped(scope, pkt, 0);
  } else sendZeroHop(pkt);
  return true;
}

// ------------------------------------------------------------------ who is around
bool CardputerMesh::discover() {
  uint8_t d[10] = { CTL_TYPE_NODE_DISCOVER_REQ, 1 << ADV_TYPE_REPEATER }; // then: tag, since (0: any time)
  getRNG()->random((uint8_t *)&_discoverTag, 4);
  memcpy(d + 2, &_discoverTag, 4);
  mesh::Packet *pkt = createControlData(d, sizeof d);
  if (!pkt) return false;
  sendZeroHop(pkt);
  return true;
}

void CardputerMesh::onControlDataRecv(mesh::Packet *packet) {
  MyMesh::onControlDataRecv(packet);
  const uint8_t *p = packet->payload;
  // reply: type, SNR at which they heard us, our tag, their key
  if (packet->payload_len < 14 || (p[0] & 0xF0) != CTL_TYPE_NODE_DISCOVER_RESP || !_discoverTag || memcmp(p + 2, &_discoverTag, 4)) return;
  log.hearsUs(p + 6, (int8_t)p[1]);
  if (radio::Station *s = heard.find(p + 6, 6)) { s->answered = true; s->back4 = (int8_t)p[1]; }
  _ui.changed();
}

bool CardputerMesh::startTrace(const uint8_t key[32]) {
  ContactInfo *c = contactBy(key);
  if (!c) return false;
  uint8_t path[64], len = c->out_path_len;
  Advert a;
  bool back = false;
  if (len != OUT_PATH_UNKNOWN) memcpy(path, c->out_path, sizeof path);
  else if (advertOf(key, a) && (a.pathLen & 63) * ((a.pathLen >> 6) + 1) <= (int)sizeof a.path) { // the way its announcement came, backwards
    len = a.pathLen;
    memcpy(path, a.path, sizeof a.path);
    back = true;
  } else len = getNodePrefs()->path_hash_mode << 6; // try it directly

  int hops = len & 63, from = (len >> 6) + 1, size = from > 1 ? 2 : 1; // a trace knows 1 and 2 bytes, not 3
  if (2 * hops + 1 > 16) return false;
  uint8_t out[32];
  int n = 0;
  auto put = [&](const uint8_t *h) { memcpy(out + size * n++, h, size); };
  for (int i = 0; i < hops; i++) put(path + from * (back ? hops - 1 - i : i));
  put(c->id.pub_key);
  for (int i = hops - 1; i >= 0; i--) put(path + from * (back ? hops - 1 - i : i));

  getRNG()->random((uint8_t *)&_traceTag, 4);
  mesh::Packet *pkt = createTrace(_traceTag, 0, size - 1);
  if (!pkt) return false;
  mesh::Mesh::sendDirect(pkt, out, size * n);
  trace = Trace();
  trace.state = 1;
  memcpy(trace.key, key, 32);
  trace.hops = n;
  trace.hashSize = size;
  memcpy(trace.hash, out, size * n);
  _traceAt = millis();
  _ui.changed();
  return true;
}

void CardputerMesh::onTraceRecv(mesh::Packet *packet, uint32_t tag, uint32_t auth, uint8_t flags, const uint8_t *snrs, const uint8_t *hashes, uint8_t len) {
  MyMesh::onTraceRecv(packet, tag, auth, flags, snrs, hashes, len);
  if (trace.state != 1 || tag != _traceTag || len >> (flags & 3) != trace.hops) return;
  memcpy(trace.snr4, snrs, trace.hops);
  trace.snr4[trace.hops] = packet->_snr;
  trace.ms = millis() - _traceAt;
  trace.state = 2;
  _ui.changed();
}

// ------------------------------------------------------------------ rooms
bool CardputerMesh::login(const uint8_t key[32], const char *password) {
  ContactInfo *c = contactBy(key);
  uint32_t wait;
  if (!c || sendLogin(*c, password, wait) == MSG_SEND_FAILED) return false;
  memcpy(_loginKey, key, 32);
  _loginUntil = (millis() + wait + 5000) | 1;
  return true;
}

void CardputerMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {
  if (!_loginUntil || len < 6 || memcmp(_loginKey, contact.id.pub_key, 32)) { MyMesh::onContactResponse(contact, data, len); return; }
  _loginUntil = 0;
  bool old = !memcmp(data + 4, "OK", 2), ok = old || data[4] == RESP_SERVER_LOGIN_OK;
  if (ok && !old && data[5]) startConnection(contact, data[5] * 16);
  _ui.loginResult(ok, true);
}

// ------------------------------------------------------------------ contacts and channels
int CardputerMesh::matchContacts(const uint8_t *key, uint8_t len, bool relay, ContactInfo *&first) {
  int hits = 0, n = getNumContacts();
  ContactInfo *c = slots() + MAX_ANON_CONTACTS;
  for (int i = 0; i < n; i++, c++) {
    if (c->type == ADV_TYPE_NONE || memcmp(c->id.pub_key, key, len)) continue;
    if (relay && len <= 3 && c->type != ADV_TYPE_REPEATER && c->type != ADV_TYPE_ROOM) continue; // only those pass packets on
    if (!hits++) first = c;
  }
  return hits;
}

bool CardputerMesh::hasRoute(const uint8_t key[32]) {
  ContactInfo *c = contactBy(key);
  return c && c->out_path_len != OUT_PATH_UNKNOWN;
}
void CardputerMesh::forgetRoute(const uint8_t key[32]) {
  if (ContactInfo *c = contactBy(key)) { resetPathTo(*c); onContactPathUpdated(*c); } // saves it and tells the phone
}
void CardputerMesh::setFavourite(const uint8_t key[32], bool on) {
  if (ContactInfo *c = contactBy(key)) { c->flags = on ? c->flags | 1 : c->flags & ~1; onContactPathUpdated(*c); }
}
bool CardputerMesh::deleteContact(const uint8_t key[32]) {
  ContactInfo *c = contactBy(key);
  uint8_t k[32];
  memcpy(k, key, 32);
  if (!c || !removeContact(*c)) return false;
  onContactOverwrite(k); // deletes its advert and tells the phone
  _store.saveContacts(this, [](const ContactInfo &x) { return x.type != ADV_TYPE_NONE; });
  return true;
}
bool CardputerMesh::storeChannel(int slot, const ChannelDetails &c) {
  if (!setChannel(slot, c)) return false;
  _store.saveChannels(this);
  return true;
}
