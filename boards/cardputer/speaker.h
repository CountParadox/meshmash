// The original Cardputer's speaker and microphone: an NS4168 I2S amplifier on
// BCK 41, WS 43, DOUT 42, and an SPM1423 PDM microphone on CLK 43, DATA 46
// (as M5Unified drives them). They share GPIO 43, so it is one or the other.
//
// Tones, speech (lib/espeak-ng) and name recordings all go through one task,
// so nothing here ever holds up the screen or the Bluetooth link.
#pragma once
#include <Arduino.h>
#include <FS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "hal/sound.h"

class Speaker : public hal::Sound {
public:
  // `card` gives the SD card, or null; called from the main loop only.
  bool begin(fs::FS* (*card)());
  void play(const hal::Tone* tones, int n) override;
  void setVolume(uint8_t v) override { _vol = v; }

#ifdef MC_NO_VOICE
  bool canSpeak() const override { return false; }
#else
  bool canSpeak() const override { return _ok; }
#endif
  void say(const char* before, const char* clip, const char* name, const char* after) override;
  bool speaking() const override { return _speaking; }
  void hush() override;

  bool canRecord() override { return _ok && _card(); }
  bool record(const char* clip) override;
  Rec recState() const override { return _rec; }
  bool hasClip(const char* clip) override;
  void dropClip(const char* clip) override;

  bool present() const { return _ok; }
  bool busy() const { return _busy || (_q && uxQueueMessagesWaiting(_q)); }

  // Diagnostics: stack never used, the voice's sample rate (0: not loaded or
  // failed), and how long the last utterance took to start and to make.
  uint32_t stackFree() const { return _task ? uxTaskGetStackHighWaterMark(_task) : 0; }
  int voiceRate() const { return _voiceRate; }
  uint32_t voiceHeap() const { return _heapPeak; }   // the most it has held
  uint32_t noRoom() const { return _noRoom; }        // times there was no memory for it
  uint32_t firstSoundMs() const { return _firstMs; }
  uint32_t speechMs() const { return _madeMs; }
  uint32_t speechAudioMs() const { return _audioMs; }

private:
  static constexpr int MAX_TONES = 6;
  enum class Kind : uint8_t { Tones, Speech, Record };
  struct Speech {              // on the heap, the task frees it
    char before[40], clip[48], name[48];
    char after[1];             // to its end
  };
  struct Job {
    Kind kind;
    uint8_t n;
    hal::Tone t[MAX_TONES];
    Speech* s;
  };
  static void taskMain(void* self);
  void run();
  bool speakerOn();
  void tones(const hal::Tone* t, int n);
  void pause(int ms);
  void speech(const Speech& s);
  void sayText(const char* text);
  bool playClip(const char* path);
  void recordClip(const char* path);
  void rate(int hz);
  bool write(const int16_t* mono, int n);
  static bool onPcm(void* self, const int16_t* pcm, int n);

  fs::FS* (*_card)() = nullptr;
  bool _ok = false;
  volatile bool _busy = false, _speaking = false, _hush = false;
  volatile Rec _rec = Rec::Idle;
  volatile uint8_t _vol = 100;
  int _rate = 0;
  volatile int _voiceRate = 0;
  bool _voiceTried = false;
  volatile uint32_t _heapPeak = 0, _noRoom = 0;
  volatile uint32_t _startedAt = 0, _firstMs = 0, _madeMs = 0, _audioMs = 0;
  fs::FS* _fs = nullptr;       // the card, as the main loop last saw it
  QueueHandle_t _q = nullptr;
  TaskHandle_t _task = nullptr;
};
