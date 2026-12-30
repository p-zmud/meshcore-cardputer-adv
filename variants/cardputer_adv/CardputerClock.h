#pragma once

#include <helpers/ESP32Board.h>

/** The time over a restart, lost with the power. MeshCore's own copy is one per source file, so it is written in one and read in another. */
struct KeptClock {
  static constexpr uint32_t MAGIC = 0x5C10C4A1;
  uint32_t time, sure, check;
  void set(uint32_t t, bool s) { time = t; sure = s; check = MAGIC ^ time ^ (sure << 31); }
  bool valid() const { return sure <= 1 && check == (MAGIC ^ time ^ (sure << 31)); }
};
extern KeptClock kept_clock;

/** Knows whether the time came from somebody who has it (GPS, the phone, the web page or the owner) or is only a guess. */
class CardputerClock : public ESP32RTCClock {
public:
  bool known = false;
  bool sure = false; // known, or good enough to show: kept over a restart, or other stations agree
  void begin() {
    ESP32RTCClock::begin();
    if (esp_reset_reason() == ESP_RST_POWERON || !kept_clock.valid()) return;
    sure = kept_clock.sure;
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) ESP32RTCClock::setCurrentTime(kept_clock.time);
  }
  void tick() override {
    uint32_t t = getCurrentTime();
    if (!kept_clock.valid() || t != kept_clock.time || sure != (bool)kept_clock.sure) kept_clock.set(t, sure);
  }
  void setCurrentTime(uint32_t t) override {
    // MeshCore never lets the time it signs go back. After a wrong clock that would last for years, so start again.
    if (t + 3600 < getCurrentTime()) mesh::RTCClock::operator=(CardputerClock());
    ESP32RTCClock::setCurrentTime(t);
    known = true;
  }
  void guess(uint32_t t) { setCurrentTime(t); known = false; }
};
