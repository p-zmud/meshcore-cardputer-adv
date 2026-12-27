#pragma once
#include "ui/Gfx.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel_instance_;
  lgfx::Bus_SPI bus_instance_;
  lgfx::Light_PWM light_instance_;

public:
  LGFX();
};

/** The panel. Pictures are drawn on a canvas and pushed here whole. */
class CardputerDisplay {
  LGFX LCD;
  bool _on = false;
  uint8_t _level = 7;

public:
  bool begin();
  bool isOn() const { return _on; }
  void turnOn();
  void turnOff();
  void brightness(uint8_t level); // 1 to 10, 0: dimmed before going off
  void push(gfx::Canvas &c);
  uint32_t pushTime = 0; // of the last picture, in microseconds
};
