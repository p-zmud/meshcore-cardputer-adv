#pragma once

#include <helpers/ESP32Board.h>

/** Knows whether the time came from somebody who has it (GPS, the phone, the web page or the owner) or is only a guess. */
class CardputerClock : public ESP32RTCClock {
public:
  bool known = false;
  void setCurrentTime(uint32_t t) override {
    // MeshCore never lets the time it signs go back. After a wrong clock that would last for years, so start again.
    if (t + 3600 < getCurrentTime()) mesh::RTCClock::operator=(CardputerClock());
    ESP32RTCClock::setCurrentTime(t);
    known = true;
  }
  void guess(uint32_t t) { setCurrentTime(t); known = false; }
};
