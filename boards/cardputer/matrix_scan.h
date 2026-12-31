// The original Cardputer's key matrix, without I/O so the host tests run it:
// a 74HC138 selects one of 8 lines (address on GPIO 8, 9, 11) and 7 inputs
// (GPIO 13, 15, 3, 4, 5, 6, 7) read low where a key is down. Which crossing
// is which printed key follows M5Stack's M5Cardputer library (MIT, (c) 2025
// M5Stack), utility/Keyboard/KeyboardReader/IOMatrix.
#pragma once
#include <stdint.h>

namespace matrix {

static constexpr int LINES = 8, INPUTS = 7;

// The printed key (4 rows of 14) at a crossing: lines 0-3 are rows 3-0 of the
// odd columns, lines 4-7 rows 3-0 of the even ones.
inline void keyAt(int line, int input, int& row, int& col) {
  row = 3 - (line & 3);
  col = input * 2 + (line < 4 ? 1 : 0);
}

// Debounces whole scans: a crossing changes once it has read the same for two
// scans in a row. `raw[line]` has bit n set where input n reads down.
class Debounce {
public:
  // Calls onKey(row, col, down) for each change.
  template <typename F>
  void scan(const uint8_t raw[LINES], F onKey) {
    for (int l = 0; l < LINES; l++) {
      uint8_t settled = (uint8_t)~(raw[l] ^ _last[l]);        // the same as the scan before
      uint8_t change = (uint8_t)((raw[l] ^ _down[l]) & settled & 0x7F);
      _last[l] = raw[l];
      if (!change) continue;
      _down[l] ^= change;
      for (int i = 0; i < INPUTS; i++) {
        if (!(change >> i & 1)) continue;
        int row, col;
        keyAt(l, i, row, col);
        onKey(row, col, (_down[l] >> i & 1) != 0);
      }
    }
  }
  bool any() const {
    for (int l = 0; l < LINES; l++)
      if (_down[l] || _last[l]) return true;
    return false;
  }
  // Take what is held now as already seen: no events for it until it is let go.
  void adopt(const uint8_t raw[LINES]) {
    for (int l = 0; l < LINES; l++) _down[l] = _last[l] = raw[l];
  }

private:
  uint8_t _last[LINES] = {}, _down[LINES] = {};
};

}  // namespace matrix
