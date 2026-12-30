#include "CardputerUITask.h"

#include "WebTask.h"
#include "target.h"

#include <algorithm>

// ------------------------------------------------------------------ start
bool CardputerUITask::beginScreen() {
  if (!display.begin()) return false;
  return app.begin();
}

void CardputerUITask::splash(const char *line, bool problem) {
  app.splash(line, problem);
  display.push(app.canvas);
}

void CardputerUITask::begin(Link running, const uint8_t entropy[32]) {
  link = running;
  memcpy(pool, entropy, sizeof pool);
  UiPrefs &u = the_mesh_cp.ui;
  if (!u.hotspotKey[0]) { // a password for the web page, without letters that look alike
    static const char ABC[] = "abcdefghjkmnpqrstuvwxyz23456789";
    uint8_t r[11];
    random(r, sizeof r);
    for (int i = 0; i < 11; i++) u.hotspotKey[i] = i == 5 ? '-' : ABC[r[i] % (sizeof ABC - 1)];
    u.hotspotKey[11] = 0;
    the_mesh_cp.savePrefs();
  }
  display.brightness(u.brightness);
  readBattery();
  app.settingsChanged();
  lastTouch = millis();
}

void CardputerUITask::random(uint8_t *dst, size_t n) {
  while (n) {
    uint32_t mix[3] = { esp_random(), micros(), ESP.getCycleCount() };
    uint8_t out[32];
    mesh::Utils::sha256(out, sizeof out, pool, sizeof pool, (uint8_t *)mix, sizeof mix);
    pool[31]++;
    mesh::Utils::sha256(pool, sizeof pool, pool, sizeof pool, out, sizeof out); // the old state cannot be worked out from the new one
    size_t k = std::min<size_t>(n, 16);
    mesh::Utils::sha256(dst, k, out, sizeof out, (uint8_t *)"out", 3);
    dst += k;
    n -= k;
  }
}

// ------------------------------------------------------------------ every round of the main loop
void CardputerUITask::loop() {
  uint32_t t = millis();
  board.getSpeaker()->processQueue();
  keys();
  console();
  if (t - batteryAt > 5000) readBattery();
  if (the_mesh_cp.log.on && t - logAt >= 60000) {
    logAt = t;
    Status s;
    status(s);
    char info[48];
    int n = snprintf(info, sizeof info, "ram %u min %u KB", (unsigned)(s.freeRam / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024));
    if (web && s.link == Link::WiFi) snprintf(info + n, sizeof info - n, " wifi %d dBm", web->signal());
    the_mesh_cp.log.status(s.noise, s.battery, s.gpsFix, s.lat, s.lon, s.received, s.sent, s.errors, info);
  }
  if (web && link == Link::WiFi && wifiOn != (address[0] != 0)) {
    wifiOn = !wifiOn;
    char info[32];
    snprintf(info, sizeof info, wifiOn ? "on %d dBm" : "lost reason %d", wifiOn ? web->signal() : web->lostBy());
    the_mesh_cp.log.note("wifi", info);
  }
  if (t - refreshAt > 3000) { refreshAt = t; app.settingsChanged(); } // a phone may have changed something

  const UiPrefs &u = the_mesh_cp.ui;
  if (display_on && u.screenOff) {
    uint32_t idle = millis() - lastTouch, off = u.screenOff * 1000u; // not t: a key may have come after it
    if (idle >= off) {
      display.turnOff();
      display_on = false;
    } else if (!dimmed && idle + 5000 >= off) { display.brightness(0); dimmed = true; }
  }
  if (speakerOn && !display_on && !playing()) { board.getSpeaker()->sleep(); speakerOn = false; } // also after a sound in the dark
  if (display_on && t - drawn >= 30 && app.tick()) { display.push(app.canvas); drawn = millis(); }

  if (restartAt && (int32_t)(t - restartAt) >= 0) {
    the_mesh_cp.flush();
    board.reboot();
  }
}

void CardputerUITask::wake() {
  lastTouch = millis();
  if (!display_on) { display.turnOn(); display_on = true; app.changed(); }
  if (dimmed) { display.brightness(the_mesh_cp.ui.brightness); dimmed = false; }
}

void CardputerUITask::keys() {
  auto *kb = board.getKeyboard();
  uint32_t t = millis();
  for (int i = 0; i < 10; i++) {
    Keyboard::Event e = kb->poll();
    if (!e.changed) break;
    if (!e.down) { if (e.key == held.key) held.key = Keyboard::KEY_NONE; continue; }
    bool slept = !display_on;
    wake();
    if (slept) continue; // the first key only turns the screen on
    held.key = Keyboard::KEY_NONE;
    repeats = 0;
    int k = e.key;
    if (k == Keyboard::ARROW_UP || k == Keyboard::ARROW_DOWN || k == Keyboard::ARROW_LEFT || k == Keyboard::ARROW_RIGHT || k == Keyboard::KEY_BACKSPACE) {
      held = e;
      repeatAt = t + 400;
    }
    press(e);
  }
  if (held.key != Keyboard::KEY_NONE && (int32_t)(t - repeatAt) >= 0) {
    repeatAt = t + 60;
    if (++repeats > 400) held.key = Keyboard::KEY_NONE; // a lost release must not type for ever
    else { lastTouch = t; press(held); }
  }
}

void CardputerUITask::press(Keyboard::Event &e) {
  auto *layout = board.getLayout();
  if (e.key == Keyboard::KEY_NONE && !e.modifiers.opt) return; // Shift, Fn and the others wait for a second key
  if (e.key == Keyboard::KEY_SPACE && e.modifiers.ctrl) {
    if (!layout->hasAlternateLayout()) { app.toast("There is no second keyboard layout on the card"); return; }
    layout->switchLayout();
    char t[32];
    snprintf(t, sizeof t, "Keyboard: %s", layout->getCurrentCode());
    app.toast(t);
    return;
  }
  if (the_mesh_cp.ui.clicks && !repeats) sound(Sound::Key);
  KeyInput k;
  k.key = e.key;
  k.mod = e.modifiers;
  k.text = layout->lookup(e);
  k.plain = layout->lookupDefault(e);
  app.key(k);
}

/** Over USB, for tests and screenshots: "s" sends the picture, "k" types the rest of the line, "i" tells how it is doing. */
void CardputerUITask::console() {
  static char line[80];
  static uint8_t n = 0;
  while (Serial.available()) {
    int c = Serial.read();
    if (c != '\n' && c != '\r') { if (n < sizeof line - 1) line[n++] = c; continue; }
    line[n] = 0;
    n = 0;
    if (line[0] == 'i') {
      Serial.printf("[INFO] %s up=%lu heap=%u min=%u block=%u stack=%u web=%u rx=%lu err=%lu link=%d reset=%d screen=%d push=%lu mv=%d usb=%d clock=%lu sure=%d\n", FIRMWARE_VERSION, millis() / 1000, ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(),
                    (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned)webStack, (unsigned long)radio_driver.getPacketsRecv(), (unsigned long)radio_driver.getPacketsRecvErrors(), (int)link, (int)esp_reset_reason(), display_on, (unsigned long)display.pushTime, (int)batteryMv, HWCDC::isPlugged(), (unsigned long)now(), the_mesh_cp.clockSure());
    } else if (line[0] == 's') {
      wake();
      app.changed();
      if (app.tick()) display.push(app.canvas);
      Serial.printf("[SCREEN] %d %d\n", gfx::W, gfx::H);
      uint32_t rgb[gfx::W];
      char row[gfx::W * 3 + 2]; // three digits per pixel: red, green, blue
      strcpy(row + gfx::W * 3, "\n");
      for (int y = 0; y < gfx::H; y++) {
        gfx::row(app.canvas, y, rgb);
        for (int x = 0; x < gfx::W * 3; x++) row[x] = "0123456789abcdef"[rgb[x / 3] >> (20 - x % 3 * 8) & 15];
        Serial.print(row);
      }
    } else if (line[0] == 'k') {
      wake();
      for (const char *p = line + 1; *p; p++) { // capitals are special keys
        KeyInput k;
        char one[2] = { *p, 0 };
        switch (*p) {
          case 'E': k.key = Keyboard::KEY_RETURN; break;
          case 'X': k.key = Keyboard::KEY_ESC; break;
          case 'T': k.key = Keyboard::KEY_TAB; break;
          case 'B': k.key = Keyboard::KEY_BACKSPACE; break;
          case 'O': k.mod.opt = true; break;
          case 'U': k.key = (Keyboard::Key)Keyboard::ARROW_UP; break;
          case 'D': k.key = (Keyboard::Key)Keyboard::ARROW_DOWN; break;
          case 'L': k.key = (Keyboard::Key)Keyboard::ARROW_LEFT; break;
          case 'R': k.key = (Keyboard::Key)Keyboard::ARROW_RIGHT; break;
          case 'H': k.key = Keyboard::KEY_H; k.mod.ctrl = true; break;
          case 'h': k.key = Keyboard::KEY_H; k.text = k.plain = one; break;
          default: k.key = Keyboard::KEY_Q; k.text = k.plain = one;
        }
        app.key(k);
      }
      Serial.println("[KEYS] ok");
    }
  }
}

void CardputerUITask::readBattery() {
  float mv = board.getBattMilliVolts() * the_mesh_cp.custom.battery_correction;
  batteryMv = batteryAt ? batteryMv * 0.8f + mv * 0.2f : mv;
  batteryAt = millis() | 1;
}

// ------------------------------------------------------------------ news from the mesh
void CardputerUITask::arrived(bool channel, const uint8_t *key, const char *title, const char *msg, bool mention) {
  app.changed();
  if (channel && muted(key)) return;
  app.messageArrived(channel, key, title, msg, mention);
  if (the_mesh_cp.phoneConnected()) return; // the phone tells it
  sound(mention || !channel ? Sound::Mention : Sound::Message);
  if (the_mesh_cp.ui.wake) wake();
}

void CardputerUITask::loginResult(bool ok, bool answered) {
  app.toast(ok ? "You are in. New posts arrive by themselves" : answered ? "The room refused, check the password" : "The room does not answer", ok ? gfx::GOOD : gfx::BAD, 5000);
}

void CardputerUITask::sound(Sound s) {
  int v = the_mesh_cp.ui.volume;
  if (!v || the_mesh_cp.getNodePrefs()->buzzer_quiet) return; // a phone can silence it too
  float loud = v * v / 100.0f; // even steps for the ear
  auto *sp = board.getSpeaker();
  auto tone = [&](int hz, int length, float part) { sp->queueTone(hz, length, loud * part); soundAt = millis(); soundFor = length + 300; speakerOn = true; };
  switch (s) {
    case Sound::Key: tone(3200, 12, 0.25f); break;
    case Sound::Message: tone(1760, 70, 0.8f); tone(2349, 90, 0.8f); break;
    case Sound::Mention: tone(1760, 70, 1); tone(2349, 70, 1); tone(2960, 140, 1); break;
    case Sound::Good: tone(1319, 50, 0.5f); tone(1976, 70, 0.5f); break;
  }
}

// ------------------------------------------------------------------ data for the screens
uint32_t CardputerUITask::now() { return rtc_clock.getCurrentTime(); }
void CardputerUITask::setClock(uint32_t t) { rtc_clock.setCurrentTime(t); app.changed(); }

bool CardputerUITask::contact(int i, Contact &c) {
  const ContactInfo *x = the_mesh_cp.contactAt(i);
  if (!x || x->type == ADV_TYPE_NONE) return false;
  memcpy(c.key, x->id.pub_key, 32);
  text::copy(c.name, sizeof c.name, x->name);
  c.type = x->type;
  c.fav = x->isFav();
  c.pathLen = x->out_path_len;
  memcpy(c.path, x->out_path, sizeof c.path);
  c.heard = x->lastmod;
  Advert a;
  if (the_mesh_cp.advertOf(c.key, a)) c.heard = now() - (millis() - a.ms) / 1000; // right even while the clock is not
  c.lat6 = x->gps_lat;
  c.lon6 = x->gps_lon;
  return true;
}

int CardputerUITask::match(const uint8_t *key, uint8_t len, bool relay, char *name, size_t size, uint8_t *full) {
  ContactInfo *first = nullptr;
  int hits = the_mesh_cp.matchContacts(key, len, relay, first);
  if (first) { text::copy(name, size, first->name); if (full) memcpy(full, first->id.pub_key, 32); }
  return hits;
}

bool CardputerUITask::channel(int slot, Channel &c) {
  static ChannelDetails d;
  if (!the_mesh_cp.getChannel(slot, d) || !d.name[0]) return false;
  memcpy(c.secret, d.channel.secret, 32);
  text::copy(c.name, sizeof c.name, d.name);
  return true;
}

void CardputerUITask::status(Status &s) {
  memset(&s, 0, sizeof s);
  memcpy(s.key, the_mesh_cp.self_id.pub_key, 32);
  s.millivolts = batteryMv;
  // rest voltage of a lithium cell, a straight line would show 50% for most of the day
  static const uint16_t V[][2] = { { 3350, 0 }, { 3600, 8 }, { 3680, 20 }, { 3750, 40 }, { 3820, 55 }, { 3920, 72 }, { 4040, 88 }, { 4150, 100 } };
  s.battery = s.millivolts >= 4150 ? 100 : 0;
  for (int i = 1; i < 8; i++) {
    if (s.millivolts >= V[i - 1][0] && s.millivolts < V[i][0]) s.battery = V[i - 1][1] + (s.millivolts - V[i - 1][0]) * (V[i][1] - V[i - 1][1]) / (V[i][0] - V[i - 1][0]);
  }
  s.usb = HWCDC::isPlugged();
  LocationProvider *gps = sensors.getLocationProvider();
  s.gpsOn = !strcmp(sensors.getSettingValue(0), "1");
  s.gpsFix = s.gpsOn && gps->isValid();
  s.satellites = s.gpsOn ? gps->satellitesCount() : 0;
  s.clockSure = the_mesh_cp.clockSure();
  s.lat = sensors.node_lat;
  s.lon = sensors.node_lon;
  s.phone = the_mesh_cp.phoneConnected();
  s.link = link;
  text::copy(s.address, sizeof s.address, address);
  text::copy(s.hotspot, sizeof s.hotspot, hotspot);
  text::copy(s.webKey, sizeof s.webKey, webKey);
  s.pin = pin;
  s.received = radio_driver.getPacketsRecv();
  s.sent = radio_driver.getPacketsSent();
  s.errors = radio_driver.getPacketsRecvErrors();
  s.airtimeTx = the_mesh_cp.getTotalAirTime() / 1000;
  s.uptime = millis() / 1000;
  s.freeRam = ESP.getFreeHeap();
  if (int n = radio_driver.getNoiseFloor()) noise = n; // 0 while it is measured again
  s.noise = noise;
  text::copy(s.version, sizeof s.version, PLUS_VERSION " (" FIRMWARE_VERSION ")");
}

void CardputerUITask::settings(Settings &s) {
  const NodePrefs &p = *the_mesh_cp.getNodePrefs();
  const UiPrefs &u = the_mesh_cp.ui;
  memset((void *)&s, 0, sizeof s);
  text::copy(s.name, sizeof s.name, p.node_name);
  s.sharePosition = p.advert_loc_policy != ADVERT_LOC_NONE;
  s.tz = p.tz_offset;
  s.freq = p.freq;
  s.bw = p.bw;
  s.sf = p.sf;
  s.cr = p.cr;
  s.power = p.tx_power_dbm;
  s.hashSize = p.path_hash_mode + 1;
  text::copy(s.scope, sizeof s.scope, p.default_scope_name);
  s.brightness = u.brightness;
  s.screenOff = u.screenOff;
  s.light = u.light;
  s.wake = u.wake;
  s.volume = p.buzzer_quiet ? 0 : u.volume;
  s.clicks = u.clicks;
  s.link = u.hotspot ? Link::Hotspot : p.wifi_enabled && p.wifi_ssid[0] ? Link::WiFi : Link::Bluetooth;
  text::copy(s.ssid, sizeof s.ssid, p.wifi_ssid);
  text::copy(s.password, sizeof s.password, p.wifi_pwd);
  text::copy(s.webKey, sizeof s.webKey, u.hotspotKey);
  s.apps = u.apps;
  s.pin = p.ble_pin;
  s.gps = p.gps_enabled;
  s.sleep = the_mesh_cp.custom.power_save;
  s.autoAdd = !(p.manual_add_contacts & 1);
  s.refresh = p.agc_reset_interval;
  s.log = u.log;
}

void CardputerUITask::apply(const Settings &s, bool save) {
  NodePrefs &p = *the_mesh_cp.getNodePrefs();
  UiPrefs &u = the_mesh_cp.ui;
  text::copy(p.node_name, sizeof p.node_name, s.name);
  p.advert_loc_policy = s.sharePosition ? ADVERT_LOC_SHARE : ADVERT_LOC_NONE;
  p.tz_offset = s.tz;
  const bool radio = p.freq != s.freq || p.bw != s.bw || p.sf != s.sf || p.cr != s.cr || p.tx_power_dbm != s.power || (p.agc_reset_interval != 0) != s.refresh;
  if (p.freq != s.freq || p.bw != s.bw || p.sf != s.sf || p.cr != s.cr) {
    p.freq = s.freq;
    p.bw = s.bw;
    p.sf = s.sf;
    p.cr = s.cr;
    radio_driver.setParams(p.freq, p.bw, p.sf, p.cr);
  }
  if ((p.agc_reset_interval != 0) != s.refresh) p.agc_reset_interval = s.refresh; // in units of 4 s, what MeshCore advises
  if (p.tx_power_dbm != s.power) radio_driver.setTxPower(p.tx_power_dbm = s.power);
  p.path_hash_mode = s.hashSize - 1;
  if (strcmp(p.default_scope_name, s.scope)) {
    text::copy(p.default_scope_name, sizeof p.default_scope_name, s.scope);
    memset(p.default_scope_key, 0, sizeof p.default_scope_key);
    if (s.scope[0]) { // the key everybody makes from the public name of a region
      char tag[34];
      snprintf(tag, sizeof tag, "#%s", s.scope);
      mesh::Utils::sha256(p.default_scope_key, sizeof p.default_scope_key, (const uint8_t *)tag, strlen(tag));
    }
  }
  if (u.brightness != s.brightness) display.brightness(u.brightness = s.brightness);
  u.screenOff = s.screenOff;
  u.light = s.light;
  u.wake = s.wake;
  if (s.volume || !p.buzzer_quiet) u.volume = s.volume; // silenced by a phone: remember how loud it was
  p.buzzer_quiet = !s.volume;
  u.clicks = s.clicks;
  u.hotspot = s.link == Link::Hotspot;
  p.wifi_enabled = s.link == Link::WiFi;
  text::copy(p.wifi_ssid, sizeof p.wifi_ssid, s.ssid);
  text::copy(p.wifi_pwd, sizeof p.wifi_pwd, s.password);
  if (strcmp(u.hotspotKey, s.webKey)) {
    text::copy(u.hotspotKey, sizeof u.hotspotKey, s.webKey);
    uint8_t cookie[16];
    random(cookie, sizeof cookie);
    if (web) web->changeKey(u.hotspotKey, cookie);
  }
  u.apps = s.apps;
  p.ble_pin = s.pin;
  if (p.gps_enabled != s.gps) {
    p.gps_enabled = s.gps;
    sensors.setSettingValue("gps", s.gps ? "1" : "0");
  }
  the_mesh_cp.custom.power_save = s.sleep;
  p.manual_add_contacts = s.autoAdd ? p.manual_add_contacts & ~1 : p.manual_add_contacts | 1;
  if (radio) the_mesh_cp.logRadio();
  the_mesh_cp.setLog(u.log = s.log);
  if (save) the_mesh_cp.savePrefs();
  app.changed();
}

chat::Files &CardputerUITask::logs() {
  the_mesh_cp.log.flush();
  return the_mesh_cp.files();
}

void CardputerUITask::restartForWifi() {
  the_mesh_cp.ui.findWifi = true;
  the_mesh_cp.savePrefs();
  restart();
}
void CardputerUITask::findNetworks() { if (web) web->find(); }
int CardputerUITask::networks() { return web ? web->networks() : 0; }
bool CardputerUITask::network(int i, Network &n) { return web && web->network(i, n); }
void CardputerUITask::joinNetwork(const char *name, const char *password) { if (web) web->join(name, password); }
Wifi CardputerUITask::wifi() { return web ? web->wifi() : Wifi::Idle; }

bool CardputerUITask::calibrateBattery(uint16_t mv) {
  float raw = board.getBattMilliVolts(), k = raw > 0 ? mv / raw : 0;
  if (k < 0.7f || k > 1.4f) return false;
  the_mesh_cp.custom.battery_correction = k;
  batteryAt = 0;
  readBattery();
  return true;
}

// ------------------------------------------------------------------ channels
bool CardputerUITask::addChannel(const char *name, const uint8_t secret[16]) {
  ChannelDetails d;
  int free = -1;
  for (int i = 0; i < MAX_GROUP_CHANNELS && the_mesh_cp.getChannel(i, d); i++) {
    if (!d.name[0]) { if (free < 0) free = i; }
    else if (!memcmp(d.channel.secret, secret, 16)) return true; // already there
  }
  if (free < 0) return false;
  memset(&d, 0, sizeof d);
  text::copy(d.name, sizeof d.name, name);
  memcpy(d.channel.secret, secret, 16);
  return the_mesh_cp.storeChannel(free, d);
}

bool CardputerUITask::removeChannel(int slot) {
  ChannelDetails d;
  memset(&d, 0, sizeof d);
  return the_mesh_cp.storeChannel(slot, d);
}

int CardputerUITask::muteIndex(const uint8_t *secret) const {
  const UiPrefs &u = the_mesh_cp.ui;
  for (int i = 0; i < u.mutedCount; i++) if (!memcmp(u.muted[i], secret, 16)) return i;
  return -1;
}

void CardputerUITask::setMuted(const uint8_t *secret, bool on) {
  UiPrefs &u = the_mesh_cp.ui;
  int i = muteIndex(secret);
  if (on == (i >= 0)) return;
  if (!on) memcpy(u.muted[i], u.muted[--u.mutedCount], 16);
  else {
    if (u.mutedCount == UiPrefs::MUTED) { memmove(u.muted, u.muted + 1, 16 * (UiPrefs::MUTED - 1)); u.mutedCount--; } // the oldest makes room
    memcpy(u.muted[u.mutedCount++], secret, 16);
  }
  the_mesh_cp.savePrefs();
}

void CardputerUITask::hashtagSecret(const char *name, uint8_t secret[16]) {
  if (*name) mesh::Utils::sha256(secret, 16, (const uint8_t *)name, strlen(name));
  else random(secret, 16);
}

void CardputerUITask::powerOff() {
  the_mesh_cp.flush();
  display.turnOff();
  board.getSpeaker()->sleep();
  sensors.setSettingValue("gps", "0");
  delay(50);
  radio_driver.powerOff();
  board.powerOff();
}
