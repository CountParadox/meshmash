#include "ws2812_led.h"
#include <Arduino.h>

static constexpr uint8_t PIN_RGB_LED = 21;

void Ws2812Led::begin() { set(0, 0, 0); }

void Ws2812Led::set(uint8_t r, uint8_t g, uint8_t b) {
  _lit = r || g || b;
  if (_lit) _power.ledPower(true);
  neopixelWrite(PIN_RGB_LED, r, g, b);
  if (!_lit && !_held) _power.ledPower(false);
}

void Ws2812Led::hold(bool on) {
  if (on == _held) return;
  _held = on;
  if (on || !_lit) _power.ledPower(on);
}
