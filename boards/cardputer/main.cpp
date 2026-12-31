// Firmware entry point for the original M5Stack Cardputer: the keyboard,
// screen and voice of a MeshCore companion node elsewhere, over Bluetooth or Wi-Fi
// (MeshMash's remote node mode, which is all this board can be: it has no
// LoRa radio).
#include <Arduino.h>
#include "gen/mc_version.h"
#include <SPIFFS.h>
#include <esp_task_wdt.h>
#include <new>
#include "app/remote/remote_adapter.h"
#include "ui/app.h"
#include "ui/screens/screens.h"
#include "st7789_display.h"
#include "matrix_keyboard.h"
#include "esp32_platform.h"
#include "cardputer_idle.h"
#include "speaker.h"
#include "usb_out.h"
#include "ws2812_led.h"
#include "lan_link.h"
#include "ota.h"
#include "target.h"
#include "diag.h"

static Esp32Platform platform;
static St7789Display display;
static MatrixKeyboard keyboard;
static Speaker speaker;
static Ws2812Led led(display);
static NodeLink nodeLink("Cardputer");   // Bluetooth or Wi-Fi
static Ota ota(nodeLink);

// The slower idle clock and key scan while the screen is off.
class Idle : public CardputerIdle {
public:
  void setIdle(bool on) override {
    CardputerIdle::setIdle(on);
    keyboard.setSlow(on);
  }
};
static Idle idle;

static app::RemoteAdapter* remote = nullptr;
alignas(ui::App) static uint8_t ui_storage[sizeof(ui::App)];
static ui::App* ui_app = nullptr;

void setup() {
#ifdef MC_TEST_CRASH   // to try what a broken update does: the build before it comes back
  abort();
#endif
  Serial.begin(115200);
  ota.begin();
  board.begin();
  display.begin();
  bool fs_ok = SPIFFS.begin(true);
  nodeLink.begin();
  remote = new app::RemoteAdapter(nodeLink, platform);
  remote->begin(SPIFFS, ota.looking());
  bool speakerOk = speaker.begin([] { return platform.sd(); });
  ui_app = new (ui_storage) ui::App(*remote, display, keyboard, &speaker);
  led.begin();
  ui_app->setLed(&led);
  idle.begin();
  ui_app->setIdleHook(&idle);
  platform.lowClockSecondsFn = [] { return idle.lowSeconds(); };
  ui_app->setUpdater(&ota);
  ui_app->begin(ota.looking() ? ui::screens::updateLook() : ui::screens::boot());   // also starts the keyboard
  if (!fs_ok) ui_app->toast("No storage partition: nothing is saved", ui::C_ERR);
  g_diagBeep = [] {
    static const hal::Tone t[] = {{1760, 70}, {0, 40}, {2349, 110}};
    speaker.play(t, 3);
  };
  // One status line for bring-up (no keys, names or addresses).
  usb.printf("meshmash %s (original Cardputer): flash fs %s, speaker %s, sd %s, heap %u (min %u)\n", MC_UI_VERSION,
                fs_ok ? "ok" : "MISSING", speakerOk ? "ok" : "MISSING", platform.sd() ? "yes" : "no",
                (unsigned)platform.heapFree(), (unsigned)platform.heapMin());
  // 1 power on, 3 restart, 4 crash, 5-7 a watchdog: loop() stood still.
  usb.printf("reset reason %d\n", (int)esp_reset_reason());
  esp_task_wdt_init(30, true);   // long, for a card or flash that takes its time
  enableLoopWDT();
  ota.started();
}

void loop() {
  remote->loop();
  uint32_t uiWait = ui_app->loop(millis());
  ota.loop();
  platform.powerTick(ui_app->asleep(), 0, speaker.busy());
  static uint32_t restartAt = 0;
  if (nodeLink.restartWanted() && !restartAt) {
    restartAt = millis() + 2500;
    ui_app->toast("Restarting to switch to Wi-Fi", ui::C_ACCENT);
  }
  if (restartAt && millis() > restartAt) remote->reboot();
  diagPoll(*ui_app, display, keyboard, platform);
  delay(uiWait < 5 ? uiWait : 5);   // keys are scanned from here
}
