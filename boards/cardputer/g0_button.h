// G0, the button beside the original Cardputer's keys, without I/O so the host
// tests run it. A press and a hold are told apart, and one push does one thing:
// what unlocked doesn't lock again when it is held, and what locked doesn't
// unlock again, held or let go.
#pragma once
#include <stdint.h>

class G0Button {
public:
  static constexpr uint32_t DEBOUNCE_MS = 30, HOLD_MS = 700;

  void update(bool down, uint32_t now) {
    if (!down) {
      if (_down && !_up) { _up = true; _upFrom = now; }
      if (_up && now - _upFrom >= DEBOUNCE_MS) let();
      return;
    }
    if (_up && now - _upFrom >= DEBOUNCE_MS) let();
    _up = false;   // a bounce, or a new push
    if (!_down) {
      _down = true;
      _from = now;
      return;
    }
    if (_spent) return;
    if (!_locked && now - _from >= HOLD_MS) {
      _spent = true;
      _held = true;
    } else if (!_reported && now - _from >= DEBOUNCE_MS) {
      _reported = true;
      _pressed = true;
      if (_locked) _spent = true;
    }
  }
  void setLocked(bool locked) {
    _locked = locked;
    if (_down) _spent = true;   // this push has done its work
    if (locked) _held = false;
  }
  // Each true once: a press (as it goes down), and a hold.
  bool pressed() { bool p = _pressed; _pressed = false; return p; }
  bool held() { bool h = _held; _held = false; return h; }

private:
  void let() { _down = _spent = _reported = _up = false; }
  bool _up = false;
  bool _down = false, _spent = false, _reported = false, _locked = false, _pressed = false, _held = false;
  uint32_t _from = 0, _upFrom = 0;
};
