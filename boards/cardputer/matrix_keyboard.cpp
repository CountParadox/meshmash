#include "matrix_keyboard.h"
#include <Arduino.h>
#include <driver/gpio.h>

static constexpr int kAddr[3] = {8, 9, 11};
static constexpr int kIn[matrix::INPUTS] = {13, 15, 3, 4, 5, 6, 7};
static constexpr int PIN_G0 = 0;
static constexpr uint32_t kG0DebounceMs = 30, kG0HoldMs = 700;

bool MatrixKeyboard::begin() {
  for (int p : kAddr) {
    gpio_reset_pin((gpio_num_t)p);
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  for (int p : kIn) {
    gpio_reset_pin((gpio_num_t)p);
    pinMode(p, INPUT_PULLUP);
  }
  pinMode(PIN_G0, INPUT_PULLUP);
  cardputer_keymap_reset(&_st);
  return true;
}

void MatrixKeyboard::read(uint8_t raw[matrix::LINES]) {
  for (int l = 0; l < matrix::LINES; l++) {
    for (int b = 0; b < 3; b++) digitalWrite(kAddr[b], l >> b & 1);
    delayMicroseconds(4);   // the decoder switches in ns; the pull-ups need longer to raise a line
    uint8_t v = 0;
    for (int i = 0; i < matrix::INPUTS; i++)
      if (digitalRead(kIn[i]) == LOW) v |= (uint8_t)(1 << i);
    raw[l] = v;
  }
}

void MatrixKeyboard::inject(int row, int col, bool down) {
  kbd_report_t r;
  if (cardputer_keymap_event(&_st, row, col, down, &r)) _diff.update(r);
}

// As Tca8418Keyboard::g0(): pressed, G0 unlocks or wakes; held while unlocked it locks.
void MatrixKeyboard::g0() {
  bool down = digitalRead(PIN_G0) == LOW;
  uint32_t now = millis();
  if (!down) {
    _g0Down = _g0Spent = _g0Reported = false;
    return;
  }
  if (!_g0Down) {
    _g0Down = true;
    _g0From = now;
    return;
  }
  if (_g0Spent) return;
  if (!_locked && now - _g0From >= kG0HoldMs) {
    _g0Spent = true;
    _lock = true;
  } else if (!_g0Reported && now - _g0From >= kG0DebounceMs) {
    _g0Reported = true;
    _unlock = true;
    if (_locked) _g0Spent = true;
  }
}

void MatrixKeyboard::setLocked(bool locked) {
  _locked = locked;
  if (locked) {
    if (_g0Down) _g0Spent = true;
    _lock = false;
  }
  // Nothing typed in the pocket replays: a key held right now does nothing until it is let go.
  uint8_t raw[matrix::LINES];
  read(raw);
  _deb.adopt(raw);
  _diff.clear();
  cardputer_keymap_reset(&_st);
}

bool MatrixKeyboard::poll(hal::KeyEvent& ev) {
  if (_diff.next(ev)) return true;
  g0();
  if (_locked) return false;
  uint32_t now = millis();
  if (now - _lastScan < (_slow ? 30u : 5u)) return false;
  _lastScan = now;
  uint8_t raw[matrix::LINES];
  read(raw);
  _deb.scan(raw, [this](int row, int col, bool down) {
    _presses += down;
    inject(row, col, down);
  });
  return _diff.next(ev);
}
