#include "ui/keynames.h"
#include <string.h>

namespace ui {

#ifdef MC_BOARD_TDECK
// T-Deck: Alt is Esc, Sym+Space is Tab, Sym+Enter is Menu, Sym+Shift h/j/k/l
// are the arrows.
static const char* const kNames[][2] = {
  {"opt", "sym+ent"},
  {"esc", "alt"},
  {"tab", "sym+spc"},
  {"fn", "sym+sh"},
  {"fn+,/", "sym+sh h/l"},
  {nullptr, nullptr},
};
const char* const kCursorHelp = "Sym+Shift h/l move cursor";
const char* const kEnter = "Enter";
#elif defined(MC_REMOTE_ONLY)
// The original Cardputer: as printed. ok is Enter, del is Backspace, and the
// arrows are red triangles on ; . , / (with fn while writing).
static const char* const kNames[][2] = {
  {"^v", "\u2191\u2193"},
  {"<>", "\u2190\u2192"},
  {"ent", "ok"},
  {"bksp", "del"},
  {"fn+,/", "fn \u2190\u2192"},
  {nullptr, nullptr},
};
const char* const kCursorHelp = "fn \u2190\u2192 moves the cursor";
const char* const kEnter = "ok";
#else
static const char* const kNames[][2] = {{nullptr, nullptr}};
const char* const kCursorHelp = "Fn + , / move cursor";
const char* const kEnter = "Enter";
#endif

const char* keyName(const char* key, bool vim) {
  if (vim && !strcmp(key, "^v")) return "j/k";
  if (vim && !strcmp(key, "<>")) return "h/l";
  for (const auto* n = kNames; (*n)[0]; n++)
    if (!strcmp((*n)[0], key)) return (*n)[1];
  return key;
}

// 0-3 for the arrows left, up, right, down (U+2190 to U+2193), or -1.
static int arrowAt(const char* s) {
  const uint8_t* u = (const uint8_t*)s;
  return u[0] == 0xE2 && u[1] == 0x86 && u[2] >= 0x90 && u[2] <= 0x93 ? u[2] - 0x90 : -1;
}

static int keyRun(Canvas* c, int x, int y, const char* s, const mc_font_t* f, uint8_t col) {
  const int mid = y + f->height / 2;
  char t[48];
  while (*s) {
    const int a = arrowAt(s);
    if (a >= 0) {
      const bool upDown = a & 1;
      for (int i = 0; c && i < 4; i++) {   // from the point to the base
        if (upDown) c->fillRect(x + 3 - i, a == 1 ? mid - 2 + i : mid + 1 - i, 2 * i + 1, 1, col);
        else c->fillRect(a == 0 ? x + i : x + 4 - i, mid - i, 1, 2 * i + 1, col);
      }
      x += upDown ? 7 : 6;
      s += 3;
      continue;
    }
    int n = 0;
    while (s[n] && arrowAt(s + n) < 0 && n < (int)sizeof t - 1) n++;
    memcpy(t, s, n);
    t[n] = 0;
    if (c) c->text(x, y, t, f, col);
    x += Canvas::textWidth(t, f);
    s += n;
  }
  return x;
}

int keyText(Canvas& c, int x, int y, const char* s, const mc_font_t* f, uint8_t col) { return keyRun(&c, x, y, s, f, col); }
int keyWidth(const char* s, const mc_font_t* f) { return keyRun(nullptr, 0, 0, s, f, 0); }

}  // namespace ui
