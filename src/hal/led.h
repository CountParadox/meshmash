// A status light (an RGB LED). Boards without one simply don't provide one.
#pragma once
#include <stdint.h>

namespace hal {

class Led {
public:
  virtual ~Led() {}
  // Show a colour; 0, 0, 0 is off. Must not block.
  virtual void set(uint8_t r, uint8_t g, uint8_t b) = 0;
  // False for a single-colour light (the T-Deck's key backlight): it blinks
  // instead of stepping through colours, and only the brightness counts.
  virtual bool colour() const { return true; }
  // True for a light that may breathe slowly for as long as messages wait.
  virtual bool breathes() const { return false; }
  // The screen is on and the light is breathing: keep its power up through the
  // dark part too, where switching that would show on the screen.
  virtual void hold(bool on) { (void)on; }
};

}  // namespace hal
