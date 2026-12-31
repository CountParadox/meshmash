// Menu > Shortcuts (Ctrl+H anywhere): the keys, and marking everything read.
#include "ui/screens/screens.h"
#include "ui/widgets.h"
#include <stdio.h>

namespace ui { namespace screens {

namespace {

struct Row { const char* key; const char* what; };   // no key: a heading
// As printed on the keys. The Cardputers have arrows on ; . , / and Esc on `.
const Row kRows[] = {
    {nullptr, "ANYWHERE"},
    {"opt", "menu"},
    {"; .", "up, down"},
    {", /", "tabs, change a value"},
    {"ok", "open, choose"},
    {"`", "back; hold for Chats"},
    {"ctrl r", "mark all as read"},
    {"ctrl m", "mute, unmute"},
    {"ctrl ; .", "volume up, down"},
    {"ctrl h", "this page"},
#ifdef MC_REMOTE_ONLY
    {"G0", "lock, unlock"},
#endif
    {nullptr, "CHATS, PEOPLE, CHANS"},
    {"a-z", "find by name"},
    {"tab", "settings and alerts"},
    {nullptr, "IN A CHAT"},
    {"a-z", "start writing"},
    {"ok", "send"},
    {"fn ; .", "move while writing"},
    {"/", "pick a message"},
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
    if (scroll > maxScroll()) scroll = maxScroll();
    for (int i = 0; i < _rows && scroll + i < N; i++) {
      const Row& k = kRows[scroll + i];
      const int y = r.y + 1 + i * lh;
      if (!k.key) {
        int x = c.text(r.x + 4, y + (f->height - s->height) / 2, k.what, s, C_ACCENT);
        c.hline(x + 4, y + f->height / 2, r.x + r.w - 8 - x, C_DIM);
        continue;
      }
      int w = Canvas::textWidth(k.key, s) + 6;
      c.pill(r.x + 4, y, w, s->height + 2, C_DIM);
      c.text(r.x + 7, y + 1, k.key, s, C_BG);
      c.text(r.x + 66, y, k.what, f, C_TEXT, -1, r.w - 72);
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
  unsigned n = 0;   // muted and hidden ones too
  model::Channel ch;
  for (int i = 0, c = a.m().channelCount(); i < c; i++)
    if (a.m().channel(i, ch)) n += a.m().unreadIn({model::ThreadKind::Channel, ch.idx});
  for (int i = 0, c = a.m().contactCount(); i < c; i++) n += a.m().unreadIn({model::ThreadKind::Direct, (uint16_t)i});
  if (!n) { a.toast("Nothing unread", C_DIM); return; }
  // The count at the top leaves out chats set not to alert: say where the rest is.
  const unsigned top = a.m().unreadTotal();
  static char q[64];
  if (top >= n) snprintf(q, sizeof q, n == 1 ? "Mark 1 message as read?" : "Mark all %u messages as read?", n);
  else if (!top) snprintf(q, sizeof q, "Mark %u in quiet channels as read?", n);
  else snprintf(q, sizeof q, "Mark %u as read, and %u more in quiet channels?", top, n - top);
  a.confirm(q, [](App& app, int) {
    app.m().markAllRead();
    app.unreadSettled();
    app.toast("All read", C_OK);
  });
}

}}  // namespace ui::screens
