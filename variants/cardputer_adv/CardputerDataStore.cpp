#include "CardputerDataStore.h"

#include "core/radiolog.h"

void CardputerDataStore::begin() {
  DataStore::begin();
  _fs->mkdir(CUSTOM_DATA_DIR);
  _fs->mkdir(HISTORY_DIR);
  _fs->mkdir(HISTORY_DIR_CHANNEL);
  _fs->mkdir(HISTORY_DIR_DIRECT);
  _fs->mkdir(RadioLog::FOLDER);
}

bool CardputerDataStore::identitySafe() {
  static const char NAME[] = "/identity/_main.id";
  if (!_fs->exists(NAME)) return true;
  uint8_t b[PRV_KEY_SIZE + PUB_KEY_SIZE];
  File f = _fs->open(NAME, FILE_READ);
  bool ok = f && f.read(b, sizeof b) == (int)sizeof b;
  if (f) f.close();
  memset(b, 0, sizeof b);
  return ok;
}

void CardputerDataStore::loadCustomPrefs(CustomNodePrefs &prefs) {
  if (!_fs->exists(CUSTOM_PREFS_FILE)) {
    return;
  }

  File file = _fs->open(CUSTOM_PREFS_FILE, FILE_READ);

  // Read file only if it exactly matches struct size, otherwise keep default values.
  if (file.size() == sizeof(prefs)) {
    CustomNodePrefs loaded = prefs;
    if (file.read((uint8_t *)&loaded, sizeof(loaded)) == sizeof(loaded)) {
      prefs = loaded;
    }
  }

  file.close();
}

void CardputerDataStore::saveCustomPrefs(const CustomNodePrefs &prefs) {
  File file = _fs->open(CUSTOM_PREFS_FILE, FILE_WRITE);

  if (!file) {
    return;
  }

  file.write((uint8_t *)&prefs, sizeof(prefs));
  file.close();
}

bool CardputerDataStore::loadUiPrefs(UiPrefs &u) {
  static const char NEW[] = UI_PREFS_FILE ".new"; // power went off while saving
  if (!_fs->exists(UI_PREFS_FILE) && !(_fs->exists(NEW) && _fs->rename(NEW, UI_PREFS_FILE))) return false;
  File f = _fs->open(UI_PREFS_FILE, FILE_READ);
  if (!f) return false;
  char line[64];
  size_t n = 0;
  bool more = true;
  while (more) {
    int c = f.read();
    more = c >= 0;
    if (more && c != '\n') { if (c != '\r' && n < sizeof line - 1) line[n++] = c; continue; }
    line[n] = 0;
    n = 0;
    char *v = strchr(line, '=');
    if (!v) continue;
    *v++ = 0;
    int i = atoi(v);
    if (!strcmp(line, "brightness")) u.brightness = constrain(i, 1, 10);
    else if (!strcmp(line, "volume")) u.volume = constrain(i, 0, 10);
    else if (!strcmp(line, "screen_off")) u.screenOff = constrain(i, 0, 3600);
    else if (!strcmp(line, "light")) u.light = i;
    else if (!strcmp(line, "wake")) u.wake = i;
    else if (!strcmp(line, "clicks")) u.clicks = i;
    else if (!strcmp(line, "hotspot")) u.hotspot = i;
    else if (!strcmp(line, "apps")) u.apps = i;
    else if (!strcmp(line, "log")) u.log = i;
    else if (!strcmp(line, "find_wifi")) u.findWifi = i;
    else if (!strcmp(line, "hotspot_key") && strlen(v) >= 8) text::copy(u.hotspotKey, sizeof u.hotspotKey, v);
    else if (!strcmp(line, "mute") && u.mutedCount < UiPrefs::MUTED && text::unhex(u.muted[u.mutedCount], 16, v) == 16) u.mutedCount++;
  }
  f.close();
  return true;
}

void CardputerDataStore::saveUiPrefs(const UiPrefs &u) {
  static const char NEW[] = UI_PREFS_FILE ".new"; // complete before it replaces the old one
  File f = _fs->open(NEW, FILE_WRITE);
  if (!f) return;
  f.printf("brightness=%u\nvolume=%u\nscreen_off=%u\nlight=%u\nwake=%u\nclicks=%u\nhotspot=%u\napps=%u\nlog=%u\nfind_wifi=%u\nhotspot_key=%s\n", u.brightness, u.volume, u.screenOff, u.light, u.wake, u.clicks, u.hotspot, u.apps, u.log, u.findWifi, u.hotspotKey);
  for (int i = 0; i < u.mutedCount; i++) {
    char h[33];
    text::hex(h, u.muted[i], 16);
    f.printf("mute=%s\n", h);
  }
  bool ok = !f.getWriteError();
  f.close();
  if (!ok) return;
  _fs->remove(UI_PREFS_FILE);
  _fs->rename(NEW, UI_PREFS_FILE);
}

void CardputerDataStore::closeRead() {
  if (_rdPath[0]) _rd.close();
  _rdPath[0] = 0;
}

int32_t CardputerDataStore::size(const char *path) {
  if (!strcmp(path, _rdPath)) return _rd.size();
  if (!_fs->exists(path)) return -1;
  File f = _fs->open(path, FILE_READ);
  if (!f) return -1;
  int32_t n = f.size();
  f.close();
  return n;
}

int CardputerDataStore::read(const char *path, uint32_t at, void *dst, size_t n) {
  if (strcmp(path, _rdPath)) {
    closeRead();
    _rd = _fs->open(path, FILE_READ);
    if (!_rd) return -1;
    text::copy(_rdPath, sizeof _rdPath, path);
  }
  if (_rd.position() != at && !_rd.seek(at)) return -1;
  return _rd.read((uint8_t *)dst, n);
}

bool CardputerDataStore::append(const char *path, const void *src, size_t n) {
  closeRead();
  bool there = _fs->exists(path);
  File f = _fs->open(path, FILE_APPEND, true);
  if (!f) return false;
  size_t before = there ? f.size() : 0;
  bool ok = f.write((const uint8_t *)src, n) == n;
  f.flush(); // until then a full card goes unnoticed
  ok = ok && f.size() == before + n;
  f.close();
  return ok;
}

bool CardputerDataStore::remove(const char *path) {
  closeRead();
  return _fs->remove(path);
}

void CardputerDataStore::list(const char *dir, void (*each)(void *, const char *name), void *arg) {
  File d = _fs->open(dir);
  if (!d) return;
  while (true) {
    File f = d.openNextFile();
    if (!f) break;
    char name[112];
    text::copy(name, sizeof name, f.name());
    bool folder = f.isDirectory();
    f.close();
    if (!folder) each(arg, name);
  }
  d.close();
  closeRead();
}
