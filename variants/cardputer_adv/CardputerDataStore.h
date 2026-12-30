#pragma once

#include "core/chatstore.h"
#include "globals.h"

#include <DataStore.h>

/** Custom node preferences, persisted to file. The layout is the one of the original firmware. */
struct __attribute__((packed)) CustomNodePrefs {
  uint8_t power_save;
  float battery_correction;
};

/** What only this user interface needs. Kept as text, one "key=value" per line. */
struct UiPrefs {
  static constexpr int MUTED = 16;
  uint8_t brightness = 7, volume = 5;
  uint16_t screenOff = 30;
  bool light = false, wake = true, clicks = true, hotspot = false, apps = false, log = false;
  bool findWifi = false; // show the Wi-Fi networks after the next start, once
  char hotspotKey[17] = { 0 };
  uint8_t muted[MUTED][16];
  uint8_t mutedCount = 0;
};

class CardputerDataStore : public DataStore, public chat::Files {
  FILESYSTEM *_fs;
  File _rd; // the file read last, reading goes in small pieces
  char _rdPath[112] = { 0 };
  void closeRead();

public:
  CardputerDataStore(FILESYSTEM &fs, mesh::RTCClock &clock) : DataStore(fs, clock), _fs(&fs) {}

  void begin();
  /** False if there is an identity on the card that cannot be read. MeshCore would replace it with a new one. */
  bool identitySafe();
  void loadCustomPrefs(CustomNodePrefs &prefs);
  void saveCustomPrefs(const CustomNodePrefs &prefs);
  bool loadUiPrefs(UiPrefs &u);
  void saveUiPrefs(const UiPrefs &u);

  // chat::Files
  int32_t size(const char *path) override;
  int read(const char *path, uint32_t at, void *dst, size_t n) override;
  bool append(const char *path, const void *src, size_t n) override;
  bool remove(const char *path) override;
  void list(const char *dir, void (*each)(void *, const char *name), void *arg) override;
};
