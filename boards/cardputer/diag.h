// Serial bring-up commands, one per line at 115200 baud:
//   stat                 status line (no keys, names or addresses)
//   link                 the Bluetooth link's state and last error (no address)
//   voice                what the speech engine last did
//   say <text>           speak it
//   mictest, micplay     record two seconds on the SD card, then play it
//   beep                 the message chime
//   shot                 dump the UI frame: "SHOT <palette hex> <framebuffer hex>"
//   key <row> <col>      tap a key on the 4x14 matrix (as printed)
//   bl <0-255>|gpio, fill <rrggbb>, init   display checks
//   reboot
#pragma once
namespace ui { class App; }
class St7789Display;
class MatrixKeyboard;
class Esp32Platform;

extern void (*g_diagBeep)();

void diagPoll(ui::App& app, St7789Display& d, MatrixKeyboard& k, Esp32Platform& p);
