#!/usr/bin/env python3
"""Talk to the Cardputer's serial diagnostics (needs pyserial).

  python cardputer_term.py COM5 stat link            # send commands, print the answers
  python cardputer_term.py COM5 listen=20            # just print what it says for 20 s
  python cardputer_term.py COM5 reboot listen=15 stat
  python cardputer_term.py COM5 shot=screen1.png     # save its screen as a PNG
  python cardputer_term.py COM5 saver listen=5 shot=saver.png "saver off"
  python cardputer_term.py COM5 "msg Sam|Hello there"          # a pretend message: chime, voice, light; nothing is stored
  python cardputer_term.py COM5 chans "chan 0|Sam|Hello all"   # one in a channel, if its Notify me lets it through
  python cardputer_term.py COM5 "vol 3" mute unmute "speak who"
  python cardputer_term.py COM5 enter esc up down tab opt type=hello   # press keys

Commands run left to right; put quotes round one with spaces. An unknown one, such as ?, lists them all. Everything received is also added to cardputer_log.txt."""
import struct, sys, time, zlib
import serial

ROWS = ["`1234567890-=\b", "\tqwertyuiop[]\\", "\0\0asdfghjkl;'\n", "\0\0\0zxcvbnm,./ "]
NAMED = {"enter": (2, 13), "esc": (0, 0), "up": (2, 11), "down": (3, 11), "left": (3, 10), "right": (3, 12),
         "tab": (1, 0), "opt": (3, 1), "bksp": (0, 13), "space": (3, 13)}

log = open("cardputer_log.txt", "a", encoding="utf-8")
def out(s):
    print(s, flush=True); log.write(s + "\n"); log.flush()

def png(path, pal, fb, w=240, h=135, z=3):
    rows = []
    for y in range(h):
        line = b"".join(pal[(fb[(y * w + x) // 2] >> (4 if x % 2 == 0 else 0)) & 15] * z for x in range(w))
        rows += [b"\0" + line] * z
    def ch(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w * z, h * z, 8, 2, 0, 0, 0))
                           + ch(b"IDAT", zlib.compress(b"".join(rows))) + ch(b"IEND", b""))

def lines(p, secs, want=None):
    end, buf = time.time() + secs, b""
    while time.time() < end:
        buf += p.read(4096)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            l = l.decode("utf-8", "replace").rstrip("\r")
            if l.startswith("SHOT "): return l
            out(time.strftime("%H:%M:%S  ") + l)
            if want and want(l): return l

# What each command answers. An answer that comes late is printed, but not
# taken for the next command's.
ANSWERS = {"stat": "stat:", "link": "link:", "voice": "voice:", "chans": "chans:", "saver": "ok: screensaver", "light": "ok: light", "update": "ok: ", "sd": "sd:", "vol": "ok: volume",
           "mute": "ok: sound", "unmute": "ok: sound", "speak": "ok", "msg": "ok", "chan": "ok", "beep": "ok", "say": "ok"}

def ask(p, c):
    want = ANSWERS.get(c.split(" ")[0])
    def right(l): return l.startswith("? ") or (l.startswith(want) if want else not l.startswith("["))
    send(p, c)
    if lines(p, 2.5, right): return
    send(p, "stat")   # firmware before test 6 can hold an answer back until it prints more
    if not lines(p, 1.5, right): out("no answer to: " + c)

def send(p, c): p.write((c + "\n").encode()); p.flush()

p = serial.Serial(); p.port = sys.argv[1]; p.baudrate = 115200; p.timeout = 0.1; p.dtr = False; p.rts = False
p.open()
for a in sys.argv[2:]:
    k, _, v = a.partition("=")
    if k == "listen": lines(p, float(v or 10))
    elif k == "shot":
        send(p, "shot"); l = lines(p, 8)
        if not l: send(p, "stat"); l = lines(p, 2)
        if not l or not l.startswith("SHOT "): out("no screenshot"); continue
        _, pal, fb = l.split(" ")
        cols = []
        for i in range(16):
            c = int(pal[i * 4:i * 4 + 4], 16); r, g, b = c >> 11, c >> 5 & 63, c & 31
            cols.append(bytes((r * 255 // 31, g * 255 // 63, b * 255 // 31)))
        png(v or "screen.png", cols, bytes.fromhex(fb)); out("saved " + (v or "screen.png"))
    elif k in NAMED: send(p, "key %d %d" % NAMED[k]); lines(p, 1, lambda l: l == "ok"); time.sleep(.25)
    elif k == "type":
        for ch in v:
            for r, row in enumerate(ROWS):
                if ch in row: send(p, "key %d %d" % (r, row.index(ch))); lines(p, 1, lambda l: l == "ok"); time.sleep(.12)
    elif k == "reboot":
        send(p, "reboot"); lines(p, 1); p.close(); end = time.time() + 10
        while time.time() < end:
            time.sleep(.4)
            try: p.open(); break
            except Exception: pass
    else:
        ask(p, a)
p.close()
