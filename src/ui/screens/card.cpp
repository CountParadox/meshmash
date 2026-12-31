// Settings > SD card: how full it is and what this device keeps on it.
#include "ui/screens/screens.h"
#include "ui/widgets.h"
#include <stdio.h>

#ifdef MC_REMOTE_ONLY   // the other boards have the Storage page in Diagnostics

namespace ui { namespace screens {

namespace {

// "812 KB", "3.4 MB", "29.7 GB"
void sizeText(uint32_t kb, char* out, int n) {
  if (kb < 1000) snprintf(out, n, "%u KB", (unsigned)kb);
  else if (kb < 1000 * 1024) snprintf(out, n, "%.1f MB", kb / 1024.0f);
  else snprintf(out, n, "%.1f GB", kb / 1048576.0f);
}

enum CItem { C_HISTORY, C_BACKUPS, C_TEXTLOG, C_VOICES, C_OTHER, C_N };

class CardScreen : public MenuScreen {
public:
  const char* title(App&) override { return "SD card"; }
  void read() { _wait = 2; }   // after a frame that says so: a big card takes seconds
  bool tick(App& a, uint32_t) override {
    const bool in = a.m().backupStatus().cardPresent;
    if (in != _in) { _in = in; read(); }   // put in or taken out
    if (!_wait) return false;
    if (!--_wait) _c = in ? a.m().cardInfo() : model::CardInfo();
    return true;
  }
  const Hint* hints(App&) override {
    static const Hint h[] = {{"^v", "move"}, {"ent", "read again"}, {"esc", "back"}, {nullptr, nullptr}};
    return h;
  }
  void onEnter(App& a) override {
    _in = a.m().backupStatus().cardPresent;
    MenuScreen::onEnter(a);
  }

protected:
  bool ready() const { return !_wait && _c.present; }
  int drawHead(App& a, Canvas& c, const Rect& r) override {
    const mc_font_t *f = a.fMed(), *s = a.fSmall();
    if (!ready()) {
      const char* l = _wait && _in ? "Reading the card..." : _in ? "The card can't be read" : "No SD card";
      c.text(r.x + 4, r.y + 3, l, f, _wait && _in ? C_TEXT : C_WARN, -1, r.w - 8);
      if (_wait && _in) return r.h;
      static const char* const kHelp[] = {"Put one in, formatted as FAT32, to", "keep your history, backups and a text",
                                          "log on it. Without one, the device", "keeps recent messages itself."};
      for (int i = 0; i < 4; i++)
        c.text(r.x + 4, r.y + f->height + 8 + i * (s->height + 2), kHelp[i], s, C_DIM, -1, r.w - 8);
      return r.h;
    }
    char used[16], total[16], left[16], l[48];
    sizeText(_c.totalKb - _c.usedKb, left, sizeof left);
    sizeText(_c.usedKb, used, sizeof used);
    sizeText(_c.totalKb, total, sizeof total);
    c.fillRect(r.x, r.y, r.w, f->height + 13, C_ZEBRA);
    snprintf(l, sizeof l, "%s of %s", used, total);
    int lw = Canvas::textWidth(l, s);
    c.text(r.x + r.w - 5 - lw, r.y + 2 + f->height - s->height, l, s, C_DIM);
    snprintf(l, sizeof l, "%s free", left);
    const bool full = _c.usedKb / 10 >= _c.totalKb / 11;   // over nine tenths
    c.text(r.x + 4, r.y + 2, l, f, full ? C_WARN : C_TEXT, -1, r.w - 14 - lw);
    int y = r.y + f->height + 4, w = r.w - 8;
    c.fillRect(r.x + 4, y, w, 5, C_SEL);
    int x = (int)((uint64_t)w * _c.usedKb / _c.totalKb);
    c.fillRect(r.x + 4, y, x < 1 ? 1 : x, 5, full ? C_WARN : C_ACCENT);
    return f->height + 14;
  }
  int count(App&) override { return ready() ? C_N : 0; }
  void item(App& a, int i, MenuItem& it) override {
    it.valueCol = C_TEXT;
    uint32_t kb = 0;
    int files = 0;
    const char* none = "none";
    switch (i) {
      case C_HISTORY: it.label = "Message history"; kb = _c.historyKb; files = _c.historyHere || kb; none = "after a restart"; break;
      case C_BACKUPS: it.label = "Backups"; kb = _c.backupKb; files = _c.backups; break;
      case C_TEXTLOG:
        it.label = "Text log"; kb = _c.textKb; files = _c.textFiles;
        if (!a.m().prefs().textLog) none = "off";
        break;
      case C_VOICES: it.label = "Recorded names"; kb = _c.voiceKb; files = _c.voices; break;
      case C_OTHER: it.label = "Everything else"; files = 1; kb = _c.usedKb > _c.appKb() ? _c.usedKb - _c.appKb() : 0; break;
    }
    if (!files) { snprintf(it.value, sizeof it.value, "%s", none); it.valueCol = C_DIM; return; }
    char t[16];
    sizeText(kb, t, sizeof t);
    if (i == C_HISTORY || i == C_OTHER) snprintf(it.value, sizeof it.value, "%s", t);
    else snprintf(it.value, sizeof it.value, "%d file%s, %s", files, files == 1 ? "" : "s", t);
  }
  void activate(App& a, int) override { read(); a.invalidate(); }

private:
  model::CardInfo _c;
  uint8_t _wait = 0;
  bool _in = false;
};

CardScreen s_card;

}  // namespace

void openCard(App& a) { s_card.resetNav(); s_card.read(); a.push(&s_card); }

}}  // namespace ui::screens

#endif
