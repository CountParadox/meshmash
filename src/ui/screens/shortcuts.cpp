// Menu > Shortcuts (Ctrl+H anywhere): the keys, and marking everything read.
#include "ui/screens/screens.h"
#include "ui/widgets.h"
#include "ui/keynames.h"
#include <stdio.h>
#include <string.h>

namespace ui { namespace screens {

namespace {

struct Row { const char* key; const char* what; };   // no key: a heading
// As printed on the keys: the Cardputers have arrows on ; . , / and esc on `.
const Row kRows[] = {
    {nullptr, "ANYWHERE"},
    {"opt", "menu"},
    {"\u2191 \u2193", "move"},
    {"\u2190 \u2192", "tabs, change a value"},
    {"ok", "open, choose"},
    {"esc", "back; hold for Chats"},
    {"ctrl r", "mark all as read"},
    {"ctrl m", "mute, unmute"},
    {"ctrl \u2191 \u2193", "volume up, down"},
    {"ctrl h", "this page"},
#ifdef MC_REMOTE_ONLY
    {"hold G0", "lock the keys"},
    {"G0", "unlock"},
#endif
    {nullptr, "CHATS, PEOPLE, CHANS"},
    {"a-z", "find by name"},
    {"tab", "settings and alerts"},
    {nullptr, "IN A CHAT"},
    {"a-z", "start writing"},
    {"ok", "send"},
    {"fn \u2190 \u2192", "move while writing"},
    {"\u2192", "pick a message"},
    {nullptr, "WITH A MESSAGE PICKED"},
    {"ok", "details and route"},
    {"r", "reply to its sender"},
    {"t", "its thread"},
    {"s", "read it out loud"},
};
constexpr int N = sizeof kRows / sizeof kRows[0];

class ShortcutsScreen : public Screen {
public:
  int scroll = 0;
  const char* title(App&) override { return "Shortcuts"; }
  void draw(App& a, Canvas& c, const Rect& r) override {
    const mc_font_t *f = a.fMed(), *s = a.fSmall();
    const int lh = f->height + 2;
    _rows = r.h / lh;
    int col = 0;   // the widest key, whatever the text size
    for (const Row& k : kRows)
      if (k.key && keyWidth(k.key, s) > col) col = keyWidth(k.key, s);
    col += 15;
    if (scroll > maxScroll()) scroll = maxScroll();
    for (int i = 0; i < _rows && scroll + i < N; i++) {
      Row k = kRows[scroll + i];
      if (k.key && !strcmp(k.key, "hold G0") && a.m().prefs().lockPress) k.key = "G0";
      const int y = r.y + 1 + i * lh;
      if (!k.key) {
        int x = c.text(r.x + 4, y + (f->height - s->height) / 2, k.what, s, C_ACCENT);
        c.hline(x + 4, y + f->height / 2, r.x + r.w - 8 - x, C_DIM);
        continue;
      }
      int w = keyWidth(k.key, s) + 6;
      c.pill(r.x + 4, y, w, s->height + 2, C_DIM);
      keyText(c, r.x + 7, y + 1, k.key, s, C_BG);
      c.text(r.x + col, y, k.what, f, C_TEXT, -1, r.w - col - 6);
    }
    drawScrollbar(c, r, N, scroll, _rows);
  }
  void onKey(App& a, const Key& k) override {
    switch (k.code) {
      case K_ESC: case K_ENTER: a.pop(); return;
      case K_UP: scroll--; break;
      case K_DOWN: scroll++; break;
      case K_PGUP: case K_LEFT: scroll -= _rows; break;
      case K_PGDN: case K_RIGHT: scroll += _rows; break;
      default: return;
    }
    if (scroll > maxScroll()) scroll = maxScroll();
    if (scroll < 0) scroll = 0;
  }
  const Hint* hints(App&) override {
    static const Hint h[] = {{"^v", "scroll"}, {"esc", "back"}, {nullptr, nullptr}};
    return h;
  }

private:
  int maxScroll() const { return N > _rows ? N - _rows : 0; }
  int _rows = 1;
};

ShortcutsScreen s_keys;

}  // namespace

void openShortcuts(App& a) {
  if (a.top() == &s_keys) return;
  s_keys.scroll = 0;
  a.push(&s_keys);
}

void askMarkAllRead(App& a) {
  const unsigned n = a.m().unreadTotal();   // as in the header
  if (!n) { a.toast("Nothing unread", C_DIM); return; }
  static char q[48];
  snprintf(q, sizeof q, n == 1 ? "Mark 1 message as read?" : "Mark all %u messages as read?", n);
  a.confirm(q, [](App& app, int) {
    app.m().markAllRead();
    app.unreadSettled();
    app.toast("All read", C_OK);
  });
}

}}  // namespace ui::screens
