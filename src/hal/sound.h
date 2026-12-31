// Simple notification sounds: a few tones in sequence. Boards without a
// speaker simply don't provide one.
#pragma once
#include <stdint.h>

namespace hal {

struct Tone {
  uint16_t hz;     // 0 = silence
  uint16_t ms;
};

class Sound {
public:
  virtual ~Sound() {}
  // Start playing; must not block for the length of the sound.
  virtual void play(const Tone* tones, int n) = 0;
  // 1 (quietest) .. 255. Boards with a fixed level ignore it.
  virtual void setVolume(uint8_t v) { (void)v; }

  // Speech, on boards that can. Says `before`, then a name (the recording kept
  // for `clip`, a contact's id, if there is one, else `name`), then `after`;
  // any may be empty. Queued behind what is playing; must not block.
  virtual bool canSpeak() const { return false; }
  virtual void say(const char* before, const char* clip, const char* name, const char* after) {
    (void)before; (void)clip; (void)name; (void)after;
  }
  virtual bool speaking() const { return false; }
  virtual void hush() {}

  // Name recordings, on boards with a microphone and somewhere to keep them.
  enum class Rec : uint8_t { Idle, Recording, Saved, Quiet, Failed };
  virtual bool canRecord() { return false; }
  virtual bool record(const char* clip) { (void)clip; return false; }   // a name, about two seconds
  virtual Rec recState() const { return Rec::Idle; }                    // stays as it ended until the next one
  virtual bool hasClip(const char* clip) { (void)clip; return false; }
  virtual void dropClip(const char* clip) { (void)clip; }
};

}  // namespace hal
