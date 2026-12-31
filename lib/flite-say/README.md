# flite-say

English speech in about 1.1 MB of flash, for a device with no PSRAM.

From [Flite](https://github.com/festvox/flite) at commit
`6c9f20dc915b17f5619340069889db0aa007fcdc`, Carnegie Mellon University. Its
licence is in `COPYING`: free for any use, with the notice kept.

Modified December 2026 for MeshMash:

- `src/say.c`, `src/say_mem.*`, `src/say_port.c`, `src/flite_say.h` and
  `src/kal.h` are new. They redo the diphone synthesis (`src/wavesynth` in
  Flite) one pitch period at a time, so that a sentence's sound is never held
  in memory, and give back all of an utterance's memory before it is spoken.
- `src/kal_data.c` is Flite's `cmu_us_kal` voice, packed from 1.4 MB
  to 0.7 MB by `tools/flite-voice/mkvoice.c`: 3 bits a sample
  instead of 4, and noise for unvoiced sounds and quiet frames.
- `src/cmu_lex_data_raw.inc` is Flite's dictionary cut to its commonest 15,000
  words by `tools/flite-voice/mklex.py`. The spelling rules are whole.
- Four files included by others are named `.inc` instead of `.c`.
- The other files are as in Flite. What isn't needed is left out.

An utterance takes up to 48 KB while it is worked out; one that needs more is
said in two halves. `say_text()` hands over 8 kHz, 16-bit samples.
