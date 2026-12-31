// Key names shown to the user (footer hints, prompts). Screens name keys by
// what they are on the Cardputer ("opt", "fn+,/"); the board's own legends
// replace them here.
#pragma once

#include "ui/gfx/canvas.h"

namespace ui {

// The board's name for a hint key; anything without a replacement as is.
// With vim keys, the arrows are h/j/k/l.
const char* keyName(const char* key, bool vim);
// A key's name, or words with one in them, with arrows drawn as the solid
// triangles printed on the Cardputers' keys: the font's are 5 pixels small.
// Returns the x just past it; keyWidth is how wide that is.
int keyText(Canvas& c, int x, int y, const char* s, const mc_font_t* f, uint8_t col);
int keyWidth(const char* s, const mc_font_t* f);
// Prompt line telling how to move the cursor while typing.
extern const char* const kCursorHelp;
// Enter's name inside a sentence.
extern const char* const kEnter;

}  // namespace ui
