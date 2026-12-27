#pragma once
#include "KeyCodes.h"

#include <Adafruit_TCA8418.h>

namespace Keyboard {

class CardputerKeyboard {
private:
  Adafruit_TCA8418 tio;
  uint32_t last_poll = 0;
  Keyboard::Modifiers modifiers;
  bool isModifier(Keyboard::Key key);
  void updateModifier(Keyboard::Key key, bool down);

public:
  CardputerKeyboard() {}
  void begin();
  Keyboard::Event poll();
};

}; // namespace Keyboard

using Keyboard::CardputerKeyboard;
