// The original Cardputer's keyboard: a GPIO matrix behind a 74HC138, scanned
// every 5 ms (every 30 ms with the screen off). Layout, layers and G0 as on
// the ADV: same printed keys, same cardputer_keymap.c.
#pragma once
#include "hal/keyboard.h"
extern "C" {
#include "cardputer_keymap.h"
}
#include "report_diff.h"
#include "matrix_scan.h"
#include "g0_button.h"

class MatrixKeyboard : public hal::Keyboard {
public:
  bool begin() override;
  bool poll(hal::KeyEvent& ev) override;
  void setTextMode(bool on) override { cardputer_keymap_text_mode(&_st, on); }
  bool hasUnlockButton() const override { return true; }
  const char* unlockHow() const override { return "press G0"; }
  bool unlockPressed() override { return _g0.pressed(); }
  bool lockPressed() override { return _g0.held(); }
  void setLocked(bool locked) override;
  void setSlow(bool slow) { _slow = slow; }
  // Feed a matrix event as if the key were pressed (serial diagnostics).
  void inject(int row, int col, bool down);
  // Keys seen since boot, by the matrix itself (diagnostics).
  uint32_t presses() const { return _presses; }

private:
  void read(uint8_t raw[matrix::LINES]);
  G0Button _g0;
  cardputer_keymap_t _st{};
  ReportDiff _diff;
  matrix::Debounce _deb;
  bool _locked = false, _slow = false;
  uint32_t _lastScan = 0, _presses = 0;
};
