// The original M5Stack Cardputer (StampS3): battery and SD bus. Pin facts are
// in the board's platformio section.
#pragma once
#include <Arduino.h>

class CardputerBoard {
public:
  void begin();
  uint16_t getBattMilliVolts();
};
