// Settings > Update: firmware over Wi-Fi, where the board can (hal::Updater).
// UpdateScreen starts it; LookScreen is all there is of the UI in the run that
// fetches it.
#include "ui/screens/screens.h"
#include "ui/widgets.h"
#include <stdio.h>
#include <string.h>

namespace ui { namespace screens {

namespace {

using State = hal::Updater::State;

const char* voiceName(uint8_t v) { return v == 0 ? "no voice" : v == 1 ? "eSpeak voice" : "Flite voice"; }

void buildName(const hal::Updater::Build& b, char* out, int n) {
  if (!b.number) snprintf(out, n, "an older build");
  else snprintf(out, n, "build %u, %s", b.number, voiceName(b.voice));
}

enum UItem { U_GITHUB, U_LAN, U_NET, U_BACK, U_N };

class UpdateScreen : public MenuScreen {
public:
  const char* title(App&) override { return "Update"; }

protected:
  int drawHead(App& a, Canvas& c, const Rect& r) override {
    const mc_font_t* s = a.fSmall();
    const int lh = s->height + 1;
    c.fillRect(r.x, r.y, r.w, 2 * lh + 4, C_ZEBRA);
    char b[32], t[56];
    buildName(a.updater()->running(), b, sizeof b);
    snprintf(t, sizeof t, "This is %s", b);
    c.text(r.x + 4, r.y + 2, t, s, C_TEXT, -1, r.w - 8);
    c.text(r.x + 4, r.y + 2 + lh, "It restarts to look. Settings stay.", s, C_DIM, -1, r.w - 8);
    return 2 * lh + 6;
  }
  int count(App&) override { return U_N; }
  void item(App& a, int i, MenuItem& it) override {
    hal::Updater& u = *a.updater();
    model::Wifi w = a.m().wifi();
    hal::Updater::Build b;
    switch (i) {
      case U_GITHUB:
        it.label = "Look on GitHub";
        it.enabled = w.ssid[0];
        break;
      case U_LAN: it.label = "Look on my network"; it.enabled = w.ssid[0]; break;
      case U_NET:
        it.label = "Wi-Fi network";
        snprintf(it.value, sizeof it.value, "%s", w.ssid[0] ? w.ssid : "choose");
        it.valueCol = w.ssid[0] ? C_TEXT : C_WARN;
        break;
      case U_BACK:
        it.label = "Go back";
        it.enabled = u.previous(b);
        if (!it.enabled) snprintf(it.value, sizeof it.value, "nothing to go to");
        else if (b.number) snprintf(it.value, sizeof it.value, "to build %u%s", b.number, b.voice ? "" : ", no voice");
        else snprintf(it.value, sizeof it.value, "to an older build");
        break;
    }
  }
  void activate(App& a, int i) override {
    switch (i) {
      case U_GITHUB:
        a.toast("Restarting to look...", C_ACCENT);
        a.updater()->look(true);
        break;
      case U_LAN: {
        // The last place, or the start of an address on this network.
        char def[96];
        model::Wifi w = a.m().wifi();
        snprintf(def, sizeof def, "%s", a.updater()->place());
        if (!strncmp(def, "http://", 7)) memmove(def, def + 7, strlen(def + 7) + 1);
        if (!def[0] && w.address[0]) {
          snprintf(def, sizeof def, "%s", w.address);
          char* dot = strrchr(def, '.');
          if (dot) dot[1] = 0;
        }
        a.prompt("Where is it?", def, 63, [](App& app, int) {
          if (!app.updater()->setPlace(app.promptText())) { app.toast("Not an address, like 192.168.1.5:8000", C_ERR); return; }
          app.toast("Restarting to look...", C_ACCENT);
          app.updater()->look(false);
        });
        break;
      }
      case U_NET: openWifiNetworks(a); break;
      case U_BACK: {
        hal::Updater::Build b;
        if (!a.updater()->previous(b)) break;
        static char q[72];
        char name[32];
        buildName(b, name, sizeof name);
        snprintf(q, sizeof q, "Restart into %s? You can come back the same way.", name);
        a.confirm(b.number ? q : "Restart into an older build? It has no updates over Wi-Fi.", [](App& app, int) {
          if (app.updater()->goBack()) app.toast("Restarting...", C_ACCENT);
          else app.toast("That build can't start", C_ERR);
        });
        break;
      }
    }
  }
};

UpdateScreen s_update;

class LookScreen : public Screen {
public:
  const char* title(App&) override { return "Update"; }
  bool fullscreen() override { return true; }
  bool tick(App& a, uint32_t now) override {
    hal::Updater& u = *a.updater();
    // Awake while it works, and for as long as it asks something the usual time.
    if (u.state() != _was || busy(u.state())) a.keepAwake();
    if (u.state() == _was && u.percent() == _pct && (!busy(u.state()) || now - _drawn < 250)) return false;
    _was = u.state();
    _pct = u.percent();
    _drawn = now;
    return true;
  }
  void draw(App& a, Canvas& c, const Rect& r) override {
    hal::Updater& u = *a.updater();
    const mc_font_t *med = &font_large, *sm = &font_medium;
    c.fillRect(r.x, r.y, r.w, r.h, C_BG);
    c.fillRect(0, 0, r.w, med->height + 8, C_HEAD);
    c.hline(0, med->height + 8, r.w, C_ACCENT);
    c.text(6, 4, u.fromGithub() ? "Update from GitHub" : "Update from my network", med, C_HTXT);
    const int y = med->height + 18, lh = sm->height + 4;
    const char* big = "";
    uint8_t col = C_TEXT;
    char head[40], l1[48] = "", l2[48] = "";
    const hal::Updater::Build now = u.running(), next = u.offered();
    switch (u.state()) {
      case State::Off:
      case State::Joining: big = "Joining the Wi-Fi..."; break;
      case State::Checking: big = "Looking..."; break;
      case State::Newest:
        big = "Nothing newer there";
        snprintf(l1, sizeof l1, "You have build %u. There it's build %u.", now.number, next.number);
        break;
      case State::Found:
        snprintf(head, sizeof head, "Build %u, %u.%u MB", next.number, (unsigned)(u.size() / 1000000), (unsigned)(u.size() / 100000 % 10));
        big = head;
        col = C_ACCENT;
        snprintf(l1, sizeof l1, "You have build %u, %s.", now.number, voiceName(now.voice));
        if (now.voice && !next.voice) snprintf(l2, sizeof l2, "It has NO VOICE: only the beep.");
        else if (now.voice != next.voice && now.voice) snprintf(l2, sizeof l2, "It sounds different: %s.", voiceName(next.voice));
        else snprintf(l2, sizeof l2, "It has %s%s.", next.voice ? "the " : "", voiceName(next.voice));
        break;
      case State::Loading:
        snprintf(head, sizeof head, "Loading build %u: %d%%", next.number, u.percent());
        big = head;
        snprintf(l1, sizeof l1, "If it stops, this build stays.");
        break;
      case State::Done:
        big = "Restarting into it...";
        col = C_OK;
        snprintf(l1, sizeof l1, "If it fails, build %u comes back.", now.number);
        break;
      case State::Failed:
        big = "That didn't work";
        col = C_ERR;
        snprintf(l1, sizeof l1, "%s", u.error());
        snprintf(l2, sizeof l2, "Nothing has changed.");
        break;
    }
    c.text(6, y, big, med, col, -1, r.w - 12);
    if (u.state() == State::Loading) {
      const int by = y + med->height + 6;
      c.rect(6, by, r.w - 12, 10, C_DIM);
      c.fillRect(8, by + 2, (r.w - 16) * u.percent() / 100, 6, C_ACCENT);
      c.text(6, by + 16, l1, sm, C_DIM, -1, r.w - 12);
    } else {
      c.text(6, y + med->height + 6, l1, sm, C_TEXT, -1, r.w - 12);
      c.text(6, y + med->height + 6 + lh, l2, sm, u.state() == State::Found && now.voice && now.voice != next.voice ? C_WARN : C_DIM, -1, r.w - 12);
    }
    // What the keys do now.
    int x = 6;
    const int ky = r.h - sm->height - 8;
    auto key = [&](const char* k, const char* what) {
      const int w = Canvas::textWidth(k, sm) + 6;
      c.pill(x, ky, w, sm->height + 2, C_DIM);
      c.text(x + 3, ky + 1, k, sm, C_BG);
      x = c.text(x + w + 4, ky + 1, what, sm, C_TEXT) + 12;
    };
    if (u.state() == State::Found) key("ok", "install");
    if (u.state() == State::Failed) key("ok", "try again");
    if (u.state() != State::Done) key("`", u.state() == State::Found ? "leave it" : u.state() == State::Newest ? "back" : "stop");
  }
  void onKey(App& a, const Key& k) override {
    hal::Updater& u = *a.updater();
    if (k.repeat) return;
    if (k.code == K_ENTER) {
      if (u.state() == State::Found) u.install();
      else if (u.state() == State::Failed) u.again();
      else if (u.state() == State::Newest) u.leave();
    } else if (k.code == K_ESC && u.state() != State::Done) {
      u.leave();
    }
  }

private:
  static bool busy(State s) { return s == State::Joining || s == State::Checking || s == State::Loading || s == State::Done; }
  State _was = State::Off;
  int _pct = -1;
  uint32_t _drawn = 0;
};

LookScreen s_look;

}  // namespace

void openUpdate(App& a) { s_update.resetNav(); a.push(&s_update); }
Screen* updateLook() { return &s_look; }

}}  // namespace ui::screens
