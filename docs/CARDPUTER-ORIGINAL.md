# The original Cardputer port

MeshMash runs on the Cardputer ADV and the T-Deck Plus, which have a LoRa
radio. The original M5Stack Cardputer (StampS3: ESP32-S3FN8, 8 MB flash, no
PSRAM) has none, so this port uses only MeshMash's remote node mode: the
Cardputer talks to a MeshCore companion node over Bluetooth or Wi-Fi, as the
phone app does, and the node does the radio work.

It started from upstream commit `0bf44c9` (1.3.0). MeshCore is the same pinned
submodule with the same patches.

Captured from the simulator; names and networks are example data.

| Screensaver | Alerts per channel |
|---|---|
| ![A drifting clock with the date and the chats with unread messages](screenshots/original-screensaver.png) | ![A channel's settings with Notify me set to mentions](screenshots/original-notify.png) |
| **Wi-Fi** | **Shortcuts** |
| ![Choosing a Wi-Fi network](screenshots/original-wifi.png) | ![The list of keys](screenshots/original-shortcuts.png) |

## What was added

**The board** (`boards/cardputer/`, `env:cardputer`)

- Keyboard: the 74HC138 matrix, scanned and debounced directly. G0 locks and
  unlocks.
- Display, status LED, battery reading, SD card, I2S speaker, PDM microphone.
- Remote node mode is forced on. Menu rows for hardware it lacks (GPS, a phone
  link of its own) are hidden.
- History lives on the SD card when there is one, plus a plain text log,
  `/meshmash/messages-YYYY-MM.txt`.

**Features in the shared UI**

- Spoken alerts: who a message is from, or the whole message, with callsigns
  spelled out and links and emoji left out. `s` on a picked message reads it
  out. A contact can have a name you record yourself.
- The voice is shaped for the Cardputer's small speaker: little bass,
  more of what makes words clear, quiet parts brought up, and never cut off.
- Volume in five steps, mute from any screen, and one quiet beep after a sync
  instead of one for every message.
- Screensaver: a clock that drifts around with the date, in place of a dark
  screen, and up to three chats with unread messages and how many each has, the
  newest first. How soon it starts, and whether the screen then goes off, are
  settings. G0 locks the keys and starts it at once.
- Notify me, per channel: all, mentions or none. Only messages it lets through
  count as unread, on every badge and in mark all as read.
- Mark all as read, and a Shortcuts page. Keys are named as printed on them.
- A shorter main menu. What is about the node is in Menu > Node Settings: its
  name, the link to it, radio, auto-add, telemetry, diagnostics and the packet
  log. Settings holds what is about the Cardputer.
- Settings > SD card: free space, size, and what the history, backups, text log
  and recorded names take. It is read when you open it, or with ok.
- After the burst for a new message, the status LED keeps breathing slowly until
  nothing is unread, with the screen on, on the screensaver or off. It follows
  New message and LED brightness in Settings.
- The clock is set as soon as the node connects, not after a long contact list.
- An answer of the node's that goes missing while the two get in step is asked
  for again. Before, the device stayed connected but empty until the next start.

**Wi-Fi** (`src/app/remote/stream_framer.h`, `boards/common/esp32/lan_link.*`)

- Companion protocol over TCP port 5000, for nodes with MeshCore's
  `companion_radio_wifi` firmware.
- The same node reached both ways keeps one history.

**Tweaks for a board without PSRAM**

- The voice is Flite's, over 8 kHz, like a person on a telephone. Its voice and
  dictionary are packed to 0.9 MB (`tools/flite-voice`), and its synthesis works
  a pitch period at a time (`lib/flite-say/README.md`). It needs up to 48 KB
  while it works out a sentence and gives it back before speaking. Without 60 KB
  free, you hear only the chime.
- The node's contacts take 96 bytes each instead of 148
  (`src/app/remote/contact_table.h`): few routes need the 64 bytes a contact
  has for one.
- Bluetooth and Wi-Fi aren't both started unless you're choosing a node.
  Switching from Bluetooth to Wi-Fi restarts the Cardputer once.
- The display lets go of its SPI bus after every write. Arduino's change of CPU
  speed waits for each SPI bus to be free, so holding the bus froze the device
  as soon as the screensaver started or the screen went off.
- A watchdog restarts the device if its main loop stands still for 30 seconds.
- What it prints over USB is written straight to the port
  (`boards/cardputer/usb_out.*`). The Arduino core's Serial sometimes held an
  answer back or lost part of it.

## Keys

Menu > Shortcuts, or ctrl + H, lists them on the device.

| Key | Does |
|---|---|
| opt | menu |
| the red arrows | up, down, left, right; with fn while writing |
| esc | back; hold for Chats |
| tab | settings of the selected chat or channel |
| ctrl + R | mark all as read |
| ctrl + M | mute, unmute |
| ctrl + up or down | volume up, down |
| ctrl + H | the list of keys |
| G0, held | lock the keys and show the screensaver. Settings > Lock with G0 makes it a press; Locked with G0 makes it a dark screen |
| G0 | unlock |
| right, in a chat | pick a message, then `r` reply, `t` thread, `s` read it out, ok details |

A mention is `@[Node name]`, as the MeshCore apps write it, or a typed `@name`.

## Build

Upstream's setup applies (`pixi`, or PlatformIO with the submodule checked out:
`git clone --recurse-submodules`).

```
pio run -e cardputer
pio run -e simnet_cardputer     # the simulator, built as this board
python scripts/simnet_tests.py --cardputer
pio test -e test
```

## Flash

`pio run -e cardputer -t upload`, or with esptool from
`.pio/build/cardputer/`:

```
esptool --chip esp32s3 --port COM5 write_flash 0x10000 firmware.bin
```

That updates an existing install and keeps its settings and pairings. The first
time, use `-t upload`, or a release's `-full.bin` at `0x0`. If the port doesn't
appear, hold G0 while you plug the cable in.

**After an update over Wi-Fi**, the device may be running from the other half of
its flash, and a plain write to `0x10000` would go unseen. Write `boot_app0.bin`
too, which points it back to the first half (`-t upload` does):

```
esptool --chip esp32s3 --port COM5 write_flash 0xe000 boot_app0.bin 0x10000 firmware.bin
```

It comes with the Arduino core
(`framework-arduinoespressif32/tools/partitions/boot_app0.bin`).

## Connect it

- **Bluetooth:** Menu > Node Settings > Remote node > Find nodes nearby, then the PIN on the
  node's screen (or 123456 if it has none). A node takes one Bluetooth
  connection at a time, so disconnect your phone first.
- **Wi-Fi:** Menu > Node Settings > Remote node > Connect over Wi-Fi: your network, its
  password, the node's address. 2.4 GHz only. The password is stored
  unencrypted in the Cardputer's flash, never on the SD card.

Set your time zone in Settings.

## Update over Wi-Fi

From test build 9, Settings > Update looks for a newer build. It needs a Wi-Fi
network, which can be chosen there, also when the node is on Bluetooth.

- **Look on GitHub:** this repository's newest release, described by
  `update/cardputer.txt`. Always over TLS.
- **Look on my network:** a computer of your own that offers an image:

  ```
  python scripts/make_update.py .pio/build/cardputer/firmware.bin
  ```

  It prints the address to type on the Cardputer. `--write FOLDER` makes the two
  files for a web server instead. This is plain HTTP, and nothing proves who
  offers the image, so use it only on a network you trust.
- **Go back:** the build before this one, which stays in the other half of the
  flash until the next update.

The Cardputer restarts to look, because a secure connection needs memory that is
taken in normal running. It then says what it found, and installs it only when
you press ok. Settings, pairings and history stay.

An image is refused if it is for another board, isn't the size or SHA-256 the
offer says, or is damaged. A new build has to run for 15 seconds before it
counts as good. If it crashes, hangs or is restarted before that, the bootloader
goes back to the build before it, and the device says so. To try that, build
with `-D MC_TEST_CRASH=1 -D CARDPUTER_BUILD=11` and offer it.

## Test commands

The firmware answers commands on its USB port, for trying things without
waiting for a message. Pretend messages are never stored or sent.

- `tools/cardputer-test.html`: buttons, a checklist and a report. Open it in
  Chrome or Edge on a computer.
- `tools/cardputer_term.py`: the same from a terminal (needs `pyserial`). Send
  `?` for the list.

## Tested

On an original Cardputer, with a node holding 350 contacts: starting up,
keyboard, display, SD card, Bluetooth pairing and reconnecting, connecting over
Wi-Fi, sync, the clock, battery reading, beep and speech, volume steps, mute,
per channel alerts, mark all as read, the Shortcuts page and the screensaver.
The first test builds froze when the screensaver started; since test build 5 it
has gone on and off dozens of times without that.

Test build 7, over Wi-Fi: 43 times screensaver on and off without a freeze or a
restart, and all of 451 commands over USB answered. With nothing unread, the
Channels tab showed no counts.

Test build 8: the status LED breathes while messages are unread, and new messages
count as unread by their channel's Notify me, also after a restart. 63 times
screensaver on and off, and all of 533 commands answered.

Test build 9: an update from a computer on the network, going back, a build that
crashes in its first line (the one before it was back in 2 seconds) and a
download cut off part way (nothing changed). With Flite's voice: the first
sound after 25 to 47 ms, at least 64 KB of memory free, 63 times screensaver on
and off, all of 533 commands answered.

Test build 10: the update from test build 9, fetched from GitHub on the device,
and its louder voice.

Only in the simulator and unit tests so far: recorded names, the text log and
mentions still counted after a restart; of test build 10 asking again for an
answer that got lost; test build 11's brighter voice; test build 12's unread
chats on the screensaver; and test build 13's G0.

## Limits

- The first 16 channels of the node are shown.
- With 350 contacts, over Wi-Fi, about 95 KB of memory is free, and 64 KB
  at its lowest (test build 9). Speech is skipped below 60 KB free.
- The status LED gets its power through the backlight's switch, so the backlight
  is at full while the LED breathes, and the colours are drawn darker to make up
  for it. That uses more battery for as long as messages wait. With the screen
  off, the backlight is on only for the length of each breath.
- The infrared LED and the Grove port aren't used.
- The phone app and the Cardputer can't use one node over Wi-Fi together:
  the node serves whichever connected last.

## Licence

The added code is MIT, like MeshMash, except the speech engine: `lib/flite-say`
is Flite, by Carnegie Mellon University, under its own permissive licence
(`lib/flite-say/COPYING`). It is free to use and pass on, with its notice kept.

Test builds up to 9 had espeak-ng (GPL-3.0-or-later) in the version with a
voice, which is why the images published before then had none.
