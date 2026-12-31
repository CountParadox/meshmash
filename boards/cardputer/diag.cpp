#include "diag.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include "ui/app.h"
#include "st7789_display.h"
#include "matrix_keyboard.h"
#include "esp32_platform.h"
#include "target.h"
#include "speaker.h"
#include "usb_out.h"
#include "app/mention.h"

void (*g_diagBeep)() = nullptr;
static char s_line[220];
static int s_len = 0;

// msg <name>|<text>: a pretend direct message. chan <slot>|<name>|<text>: one in
// a channel, which alerts only if that channel's Notify me says so. The screen,
// light, chime and voice do what they would; nothing is stored or sent.
static void pretend(char* c, ui::App& app) {
  model::Thread t{};
  char* p = strchr(c, ' ') + 1;
  char* bar = strchr(p, '|');
  if (!bar) { usb.println("? msg <name>|<text> | chan <slot>|<name>|<text>"); return; }
  *bar = 0;
  if (c[0] == 'm') {
    t.id = {model::ThreadKind::Direct, 0};
    t.type = model::NodeType::Chat;
    snprintf(t.title, sizeof t.title, "%s", p);
    app.testMessage(t, bar + 1);
    usb.println("ok: alerted");
    return;
  }
  model::Channel ch;
  bool found = false;
  for (int i = 0, n = app.m().channelCount(); i < n && !found; i++) found = app.m().channel(i, ch) && ch.idx == atoi(p);
  char* bar2 = strchr(bar + 1, '|');
  if (!found || !bar2) { usb.println(found ? "? chan <slot>|<name>|<text>" : "? no such channel: see chans"); return; }
  *bar2 = 0;
  char text[260];
  const char *said = bar2 + 1, *me = strstr(said, "@me");   // "@me": the node's own name, whatever it is
  int n = snprintf(text, sizeof text, "%s: ", bar + 1);
  const char* what = text + n;
  if (me) snprintf(text + n, sizeof text - n, "%.*s@[%s]%s", (int)(me - said), said, app.m().prefs().nodeName, me + 3);
  else snprintf(text + n, sizeof text - n, "%s", said);
  bool named = app::mentions(what, app.m().prefs().nodeName);
  bool alerts = ch.notify == model::Notify::All || (ch.notify == model::Notify::Mentions && named);
  t.id = {model::ThreadKind::Channel, ch.idx};
  snprintf(t.title, sizeof t.title, "%s", ch.name);
  if (alerts) app.testMessage(t, text);
  usb.printf("ok: %s, names you: %s\n", alerts ? "alerted" : "quiet", named ? "yes" : "no");
}

static void run(char* c, ui::App& app, St7789Display& d, MatrixKeyboard& k, Esp32Platform& p) {
  if (!strcmp(c, "stat")) {
    static const char* const kNew[] = {"led", "screen", "dark", "screen+led"};
    usb.printf("stat: up %lu s, sd %s, heap %u (min %u, block %u), asleep %d locked %d, batt %u mV, keys %lu, contacts %d channels %d unread %u, light %s, new message %s, led %u%%, build %u%s\n",
                  (unsigned long)(millis() / 1000), p.sd() ? "yes" : "no", (unsigned)p.heapFree(), (unsigned)p.heapMin(),
                  (unsigned)p.heapMaxBlock(), app.asleep(), app.locked(), board.getBattMilliVolts(), (unsigned long)k.presses(),
                  app.m().contactCount(), app.m().channelCount(), app.m().unreadTotal(),
                  app.breathing() ? "breathing" : "off", kNew[(int)app.m().prefs().notify & 3], app.m().prefs().ledBrightness * 100 / 255,
                  app.updater()->running().number, app.updater()->running().voice ? "" : " no voice");
  } else if (!strcmp(c, "link")) {
    static const char* const kS[] = {"idle", "scanning", "connecting", "pairing", "ready", "lost"};
    model::Link l = app.m().link();
    model::Wifi w = app.m().wifi();
    usb.printf("link: %s over %s, saved %d, synced %d, rssi %d, node battery %u mV, found %d, error \"%s\", wifi network %s %s, clock %lu\n", kS[(int)l.state % 6], l.lan ? "wi-fi" : "bluetooth",
                  l.saved, l.synced, l.rssi, l.nodeBattMv, app.m().foundCount(), l.error,
                  w.ssid[0] ? "chosen" : "none", w.up ? "up" : "down", (unsigned long)app.m().now());
  } else if (!strcmp(c, "voice")) {
    Speaker& s = *(Speaker*)app.sound();
    usb.printf("voice: rate %d, first sound after %lu ms, %lu ms of speech in %lu ms, stack free %lu, engine heap %lu, no room %lu, recording %d\n", s.voiceRate(),
                  (unsigned long)s.firstSoundMs(), (unsigned long)s.speechAudioMs(), (unsigned long)s.speechMs(),
                  (unsigned long)s.stackFree(), (unsigned long)s.voiceHeap(), (unsigned long)s.noRoom(), (int)s.recState());
  } else if (!strncmp(c, "say ", 4)) {
    app.sound()->say("", "", c + 4, "");
    usb.println("ok");
  } else if (!strcmp(c, "mictest")) {
    usb.println(app.sound()->canRecord() && app.sound()->record("test") ? "ok" : "no card, or busy");
  } else if (!strcmp(c, "micplay")) {
    app.sound()->say("You said", "test", "nothing", "");
    usb.println("ok");
  } else if (!strcmp(c, "beep")) {
    if (g_diagBeep) g_diagBeep();
    usb.println(g_diagBeep ? "ok" : "no speaker");
  } else if (!strcmp(c, "saver") || !strcmp(c, "saver on") || !strcmp(c, "saver off")) {
    app.testSaver(strcmp(c, "saver off") != 0);
    usb.printf("ok: screensaver %s, %u unread\n", app.saverOn() ? "on" : "off", app.m().unreadTotal());
  } else if (!strncmp(c, "update", 6)) {   // update | update github | update lan [address] | update ok | update stop | update back
    hal::Updater& u = *app.updater();
    const char* a = c[6] ? c + 7 : "";
    hal::Updater::Build b{0, 0};
    if (!strcmp(a, "github")) u.look(true);
    else if (!strcmp(a, "lan") || (!strncmp(a, "lan ", 4) && u.setPlace(a + 4))) u.look(false);
    else if (!strcmp(a, "ok")) { u.install(); u.again(); }
    else if (!strcmp(a, "stop")) u.leave();
    else if (!strcmp(a, "back")) { usb.println(u.goBack() ? "ok: restarting" : "? nothing to go back to"); return; }
    else if (*a) { usb.println("? update | update github | update lan [address] | update ok | update stop | update back"); return; }
    static const char* const kU[] = {"off", "joining", "checking", "found", "newest", "loading", "done", "failed"};
    const bool prev = u.previous(b);
    usb.printf("ok: update %s, build %u voice %d, offered %u voice %d size %lu, %d%%, error \"%s\", before %s %u, place %s, running from %s\n", kU[(int)u.state()], u.running().number,
               u.running().voice, u.offered().number, u.offered().voice, (unsigned long)u.size(), u.percent(), u.error(), prev ? "build" : "none", b.number, u.place(), esp_ota_get_running_partition()->label);
  } else if (!strcmp(c, "light on") || !strcmp(c, "light off")) {
    app.testLight(!strcmp(c, "light on"));
    usb.printf("ok: light %s\n", !strcmp(c, "light on") ? "on for 30 s" : "off, unless messages wait");
  } else if (!strncmp(c, "vol ", 4)) {
    app.testVolume((uint8_t)atoi(c + 4));
    if (g_diagBeep) g_diagBeep();
    usb.printf("ok: volume %u of 5\n", app.m().prefs().volume);
  } else if (!strcmp(c, "mute") || !strcmp(c, "unmute")) {
    model::Prefs pr = app.m().prefs();
    pr.sound = c[0] == 'u';
    app.m().setPrefs(pr);
    if (!pr.sound) app.sound()->hush();
    app.invalidate();
    usb.printf("ok: sound %s\n", pr.sound ? "on" : "muted");
  } else if (!strcmp(c, "speak off") || !strcmp(c, "speak who") || !strcmp(c, "speak all")) {
    model::Prefs pr = app.m().prefs();
    pr.speak = c[6] == 'o' ? model::SpeakMode::Off : c[6] == 'w' ? model::SpeakMode::Who : model::SpeakMode::All;
    app.m().setPrefs(pr);
    usb.println("ok");
  } else if (!strncmp(c, "msg ", 4) || !strncmp(c, "chan ", 5)) {
    pretend(c, app);
  } else if (!strcmp(c, "chans")) {
    // Slots and their alerts, without the names.
    static const char* const kN[] = {"all", "mentions", "none"};
    model::Channel ch;
    usb.print("chans:");
    for (int i = 0, n = app.m().channelCount(); i < n; i++)
      if (app.m().channel(i, ch)) usb.printf(" %u=%s", ch.idx, kN[(int)ch.notify % 3]);
    usb.println();
  } else if (!strncmp(c, "bl ", 3)) {
    d.backlightRaw(!strcmp(c + 3, "gpio") ? -1 : atoi(c + 3));
    usb.println("ok");
  } else if (!strncmp(c, "fill ", 5)) {
    uint32_t rgb = strtoul(c + 5, nullptr, 16);
    uint16_t v = (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
    uint16_t row[240];
    for (auto& px : row) px = (uint16_t)((v >> 8) | (v << 8));
    for (int y = 0; y < 135; y++) d.pushRows(y, 1, row);
    usb.println("ok");
  } else if (!strcmp(c, "init")) {
    d.reinit();
    app.wake();
    app.invalidate();
    usb.println("ok");
  } else if (!strcmp(c, "shot")) {
    usb.print("SHOT ");
    for (int i = 0; i < 16; i++) usb.printf("%04x", app.theme().pal[i]);
    usb.print(' ');
    const uint8_t* fb = app.canvas().raw();
    for (int i = 0; i < 240 / 2 * 135; i++) usb.printf("%02x", fb[i]);
    usb.println();
  } else if (!strncmp(c, "key ", 4)) {
    char* q = nullptr;
    int r = (int)strtol(c + 4, &q, 10);
    int col = (int)strtol(q, nullptr, 10);
    k.inject(r, col, true);
    k.inject(r, col, false);
    usb.println("ok");
  } else if (!strcmp(c, "sd")) {
    const uint32_t t = millis();
    model::CardInfo i = app.m().cardInfo();
    if (!i.present) { usb.println(p.sd() ? "sd: the card can't be read" : "sd: no card"); return; }
    usb.printf("sd: %u MB, %u MB used; history %s %u KB, backups %u (%u KB), text log %u (%u KB), names %u (%u KB); read in %u ms\n",
               (unsigned)(i.totalKb / 1024), (unsigned)(i.usedKb / 1024), i.historyHere ? "here" : "in the device",
               (unsigned)i.historyKb, i.backups, (unsigned)i.backupKb, i.textFiles, (unsigned)i.textKb, i.voices,
               (unsigned)i.voiceKb, (unsigned)(millis() - t));
  } else if (!strcmp(c, "reboot")) {
    usb.println("ok");
    delay(50);
    ESP.restart();
  } else if (c[0]) {
    usb.println("? stat | link | voice | say <text> | beep | saver on|off | light on|off | update [...] | msg <name>|<text> | chan <slot>|<name>|<text> | chans | vol <1-5> | mute | unmute | speak off|who|all | mictest | micplay | sd | shot | key <row> <col> | bl <n>|gpio | fill <rrggbb> | init | reboot");
  }
}

void diagPoll(ui::App& app, St7789Display& d, MatrixKeyboard& k, Esp32Platform& p) {
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      s_line[s_len] = 0;
      run(s_line, app, d, k, p);
      s_len = 0;
    } else if (s_len < (int)sizeof s_line - 1) {
      s_line[s_len++] = ch;
    }
  }
}
