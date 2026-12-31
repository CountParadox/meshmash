#include "speaker.h"
#include "ui/speech.h"
#include <driver/i2s.h>
#include <math.h>
#include <esp_heap_caps.h>
#if defined(MC_FLITE)   // lib/flite-say
#include "flite_say.h"
static constexpr int VOICE_RATE = KAL_RATE;
static constexpr int VOICE_HEAP = 60000, VOICE_BLOCK = 8000;   // up to 48 KB, in pieces of 2
static constexpr int VOICE_PIECE = 95;                         // characters at a time: what sets that
static constexpr int TASK_STACK = 11264;
#elif !defined(MC_NO_VOICE)   // lib/espeak-ng
#include "say.h"
#include "espk_port.h"
static constexpr int VOICE_RATE = 22050;
static constexpr int VOICE_HEAP = 60000, VOICE_BLOCK = 20000;   // about 45 KB, in pieces of up to 12
static constexpr int VOICE_PIECE = 131;
static constexpr int TASK_STACK = 9216;
static size_t say_heap_peak() { return espk_heap_peak(); }
#else   // built without the speech engine: canSpeak() says so, and nothing gets here
static int say_begin() { return 0; }
static bool say_text(const char*, int, bool (*)(void*, const int16_t*, int), void*) { return false; }
static void say_end() {}
static size_t say_heap_peak() { return 0; }
static constexpr int VOICE_RATE = 22050, VOICE_HEAP = 0, VOICE_BLOCK = 0, VOICE_PIECE = 131, TASK_STACK = 9216;
#endif

static constexpr i2s_port_t PORT = I2S_NUM_1;
static constexpr i2s_port_t MIC_PORT = I2S_NUM_0;   // the only one that can read a PDM microphone
static constexpr int PAUSE_MS = 450;
static constexpr int TONE_LEVEL = 4000;   // of 32767: about 3 dB under the voice's loud syllables, A-weighted
static constexpr int DMA_FRAMES = 256, DMA_BUFS = 6;
static constexpr int CLIP_RATE = 8000, CLIP_MAX_MS = 2200;
static const char* const kClipDir = "/meshmash/voice";

static void clipPath(char* out, size_t n, const char* id) { snprintf(out, n, "%s/%s.wav", kClipDir, id); }

static bool setSpeakerPins() {
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = PIN_I2S_BCK;
  pins.ws_io_num = PIN_I2S_WS;
  pins.data_out_num = PIN_I2S_DOUT;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  return i2s_set_pin(PORT, &pins) == ESP_OK;
}

bool Speaker::begin(fs::FS* (*card)()) {
  _card = card;
  _fs = card();
  if (!speakerOn()) return false;
  i2s_stop(PORT);
  _q = xQueueCreate(6, sizeof(Job));
  // Behind Bluetooth and the screen: speech is made faster than it plays.
  _ok = _q && xTaskCreatePinnedToCore(taskMain, "speaker", TASK_STACK, this, 1, &_task, 0) == pdPASS;
  return _ok;
}

bool Speaker::speakerOn() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = VOICE_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = DMA_BUFS;
  cfg.dma_buf_len = DMA_FRAMES;
  cfg.tx_desc_auto_clear = true;   // silence when nothing is queued
  if (i2s_driver_install(PORT, &cfg, 0, nullptr) != ESP_OK) return false;
  _rate = VOICE_RATE;
  return setSpeakerPins();
}

// ---- main loop side

void Speaker::play(const hal::Tone* tones, int n) {
  if (!_ok) return;
  Job j{};
  j.kind = Kind::Tones;
  j.n = (uint8_t)(n < MAX_TONES ? n : MAX_TONES);
  memcpy(j.t, tones, j.n * sizeof(hal::Tone));
  xQueueSend(_q, &j, 0);
}

void Speaker::say(const char* before, const char* clip, const char* name, const char* after) {
  if (!_ok) return;
  Speech* s = (Speech*)malloc(sizeof(Speech) + strlen(after));
  if (!s) return;
  snprintf(s->before, sizeof s->before, "%s", before);
  snprintf(s->name, sizeof s->name, "%s", name);
  strcpy(s->after, after);
  s->clip[0] = 0;
  if (clip[0] && hasClip(clip)) clipPath(s->clip, sizeof s->clip, clip);
  Job j{};
  j.kind = Kind::Speech;
  j.s = s;
  if (xQueueSend(_q, &j, 0) != pdTRUE) free(s);
  else _speaking = true;
}

void Speaker::hush() {
  if (!_ok || !_speaking) return;
  _hush = true;
  Job j;
  while (xQueueReceive(_q, &j, 0) == pdTRUE)
    if (j.kind == Kind::Speech) free(j.s);
    else if (j.kind == Kind::Record) _rec = Rec::Failed;
}

bool Speaker::record(const char* clip) {
  _fs = _ok ? _card() : nullptr;
  if (!_fs || _rec == Rec::Recording) return false;
  Speech* s = (Speech*)malloc(sizeof(Speech));
  if (!s) return false;
  clipPath(s->clip, sizeof s->clip, clip);
  Job j{};
  j.kind = Kind::Record;
  j.s = s;
  if (xQueueSend(_q, &j, 0) != pdTRUE) { free(s); return false; }
  _rec = Rec::Recording;
  return true;
}

bool Speaker::hasClip(const char* clip) {
  _fs = _card();
  char p[48];
  clipPath(p, sizeof p, clip);
  return _fs && _fs->exists(p);
}

void Speaker::dropClip(const char* clip) {
  if (!hasClip(clip)) return;
  char p[48];
  clipPath(p, sizeof p, clip);
  _fs->remove(p);
}

// ---- the task

void Speaker::taskMain(void* self) { ((Speaker*)self)->run(); }

void Speaker::run() {
  Job j;
  bool afterTones = false;   // tones just played, with nothing between
  for (;;) {
    if (xQueueReceive(_q, &j, portMAX_DELAY) != pdTRUE) continue;
    _busy = true;
    _hush = false;
    i2s_start(PORT);
    switch (j.kind) {
      case Kind::Tones: tones(j.t, j.n); break;
      case Kind::Speech:
        if (afterTones) pause(PAUSE_MS);   // the chime rings out before the voice
        speech(*j.s);
        free(j.s);
        break;
      case Kind::Record: {
        static const hal::Tone kBeep[] = {{1200, 90}};
        tones(kBeep, 1);
        vTaskDelay(pdMS_TO_TICKS(120));   // the beep plays out before the microphone opens
        recordClip(j.s->clip);
        free(j.s);
        break;
      }
    }
    afterTones = j.kind == Kind::Tones && uxQueueMessagesWaiting(_q);
    if (_voiceTried && !uxQueueMessagesWaiting(_q)) {   // its memory back, until the next message
      _heapPeak = say_heap_peak();
      if (_voiceRate) say_end();
      _voiceTried = false;
    }
    if (!uxQueueMessagesWaiting(_q)) {
      // Let what is queued play out, then stop the clocks: the amplifier idles without them.
      if (!_hush) vTaskDelay(pdMS_TO_TICKS(DMA_FRAMES * DMA_BUFS * 1000 / _rate + 10));
      i2s_zero_dma_buffer(PORT);
      i2s_stop(PORT);
      _speaking = false;
      _busy = false;
    }
  }
}

void Speaker::rate(int hz) {
  if (hz == _rate) return;
  // What is queued was meant for the old rate: let it out first.
  vTaskDelay(pdMS_TO_TICKS(DMA_FRAMES * DMA_BUFS * 1000 / _rate));
  i2s_set_sample_rates(PORT, hz);
  _rate = hz;
}

bool Speaker::write(const int16_t* mono, int n) {
  int16_t st[64 * 2];
  while (n > 0) {
    if (_hush) return false;
    int k = n < 64 ? n : 64;
    for (int i = 0; i < k; i++) st[2 * i] = st[2 * i + 1] = (int16_t)((int32_t)mono[i] * _vol / 255);
    size_t w;
    i2s_write(PORT, st, (size_t)k * 4, &w, portMAX_DELAY);
    mono += k;
    n -= k;
  }
  return true;
}

void Speaker::pause(int ms) {
  int16_t quiet[64] = {};
  for (int n = _rate * ms / 1000; n > 0; n -= 64)
    if (!write(quiet, n < 64 ? n : 64)) return;
}

void Speaker::tones(const hal::Tone* t, int n) {
  rate(VOICE_RATE);
  int16_t buf[64];
  for (int m = 0; m < n; m++) {
    // Sines, with 5 ms ramps so notes don't click.
    const int total = VOICE_RATE * t[m].ms / 1000, ramp = VOICE_RATE / 200;
    float ph = 0, step = 2 * (float)M_PI * t[m].hz / VOICE_RATE;
    for (int i = 0; i < total;) {
      int k = 0;
      for (; k < 64 && i < total; k++, i++) {
        float g = i < ramp ? (float)i / ramp : total - i < ramp ? (float)(total - i) / ramp : 1.f;
        buf[k] = t[m].hz ? (int16_t)(sinf(ph) * g * TONE_LEVEL) : 0;
        ph += step;
        if (ph > 2 * (float)M_PI) ph -= 2 * (float)M_PI;
      }
      if (!write(buf, k)) return;
    }
  }
}

// ---- speech

bool Speaker::onPcm(void* self, const int16_t* pcm, int n) {
  Speaker& s = *(Speaker*)self;
  if (!s._firstMs) s._firstMs = millis() - s._startedAt;
  s._audioMs += (uint32_t)n * 1000 / VOICE_RATE;
  return s.write(pcm, n);
}

// The engine holds a clause at a time: hand it short pieces, cut after
// punctuation or, failing that, between words.
void Speaker::sayText(const char* text) {
  if (!text[0]) return;
  if (!_voiceTried) {   // once per job: run() ends it
    _voiceTried = true;
    // The engine's memory, and some to spare for everyone else: espeak-ng does not take no for an answer.
    bool room = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >= VOICE_HEAP &&
                heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >= VOICE_BLOCK;
    if (!room) _noRoom++;
    _voiceRate = room ? say_begin() : 0;
  }
  if (_voiceRate != VOICE_RATE) return;   // the chime has already sounded
  rate(VOICE_RATE);
  char part[VOICE_PIECE + 1];
  while (*text && !_hush) {
    while (*text == ' ') text++;
    const int cut = ui::speechCut(text, sizeof part - 1);
    memcpy(part, text, cut);
    part[cut] = 0;
    text += cut;
    if (part[0]) say_text(part, 165, onPcm, this);
  }
}

void Speaker::speech(const Speech& s) {
  _startedAt = millis();
  _firstMs = _audioMs = 0;
  bool clip = false;
  if (s.clip[0]) {
    sayText(s.before);
    clip = _hush || playClip(s.clip);
    if (!clip) sayText(s.name);
    sayText(s.after[0] == '.' ? s.after + 1 : s.after);
  } else {
    // In one go, so it is said as a sentence.
    char head[sizeof s.before + sizeof s.name + 4];
    snprintf(head, sizeof head, "%s%s%s", s.before, s.before[0] && s.name[0] ? " " : "", s.name);
    size_t n = strlen(head) + strlen(s.after) + 1;
    char* all = (char*)malloc(n);
    if (all) {
      snprintf(all, n, "%s%s", head, s.after);
      sayText(all);
      free(all);
    }
  }
  _madeMs = millis() - _startedAt;
}

// ---- recorded names: 8 kHz 16-bit mono WAV files on the card

struct __attribute__((packed)) WavHead {
  char riff[4]; uint32_t size; char wave[4]; char fmt[4]; uint32_t fmtLen;
  uint16_t pcm, ch; uint32_t rate, bytesPerS; uint16_t align, bits; char data[4]; uint32_t dataLen;
};

bool Speaker::playClip(const char* path) {
  if (!_fs) return false;
  File f = _fs->open(path, "r");
  WavHead h;
  if (!f || f.read((uint8_t*)&h, sizeof h) != sizeof h || memcmp(h.riff, "RIFF", 4) || h.rate != CLIP_RATE || h.bits != 16 || h.ch != 1) {
    if (f) f.close();
    return false;
  }
  rate(CLIP_RATE);
  int16_t buf[256];
  int n;
  while ((n = f.read((uint8_t*)buf, sizeof buf)) > 0)
    if (!write(buf, n / 2)) break;
  f.close();
  return true;
}

void Speaker::recordClip(const char* path) {
  const int maxN = CLIP_RATE * CLIP_MAX_MS / 1000;
  int16_t* pcm = (int16_t*)malloc(maxN * sizeof(int16_t));
  i2s_driver_uninstall(PORT);   // frees GPIO 43 for the microphone's clock
  Rec result = Rec::Failed;
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX | I2S_MODE_PDM);
  cfg.sample_rate = 2 * CLIP_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;   // both: which one the microphone answers on is found out below
  cfg.communication_format = I2S_COMM_FORMAT_STAND_PCM_SHORT;
  cfg.dma_buf_count = 6;
  cfg.dma_buf_len = 256;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = I2S_PIN_NO_CHANGE;
  pins.ws_io_num = PIN_MIC_CLK;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = PIN_MIC_DATA;
  if (pcm && i2s_driver_install(MIC_PORT, &cfg, 0, nullptr) == ESP_OK) {
    if (i2s_set_pin(MIC_PORT, &pins) == ESP_OK) {
      static int16_t in[256 * 2];
      size_t got = 0;
      // A quarter of a second to settle; the livelier channel is the microphone.
      int64_t sum[2] = {}, sq[2] = {};
      int m = 0;
      for (int i = 0; i < 16; i++) {
        i2s_read(MIC_PORT, in, sizeof in, &got, pdMS_TO_TICKS(200));
        if (i < 8) continue;
        for (int k = 0; k < (int)got / 4; k++, m++)
          for (int c = 0; c < 2; c++) { sum[c] += in[2 * k + c]; sq[c] += (int32_t)in[2 * k + c] * in[2 * k + c]; }
      }
      int ch = 0;
      float dc = 0;
      if (m) {
        int64_t var[2];
        for (int c = 0; c < 2; c++) var[c] = sq[c] / m - (sum[c] / m) * (sum[c] / m);
        ch = var[1] > var[0];
        dc = (float)sum[ch] / m;
      }
      int n = 0;
      while (n < maxN) {
        if (i2s_read(MIC_PORT, in, sizeof in, &got, pdMS_TO_TICKS(200)) != ESP_OK || !got) break;
        for (int k = 0; k + 1 < (int)got / 4 && n < maxN; k += 2) {   // 16 to 8 kHz
          float v = (in[2 * k + ch] + in[2 * k + 2 + ch]) * .5f;
          dc += (v - dc) * .002f;
          float o = v - dc;
          pcm[n++] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
        }
      }
      // Trim to the speech, bring it up to the voice's level.
      const int W = CLIP_RATE / 50;
      int peak = 1, first = -1, last = 0;
      for (int i = 0; i < n; i++) if (abs(pcm[i]) > peak) peak = abs(pcm[i]);
      float loud = 0, w[CLIP_MAX_MS / 20 + 1];
      int nw = n / W;
      for (int i = 0; i < nw; i++) {
        float e = 0;
        for (int k = 0; k < W; k++) e += (float)pcm[i * W + k] * pcm[i * W + k];
        w[i] = sqrtf(e / W);
        if (w[i] > loud) loud = w[i];
      }
      for (int i = 0; i < nw; i++)
        if (w[i] > loud * .08f) { if (first < 0) first = i; last = i; }
      if (loud < 60 || first < 0) {
        result = Rec::Quiet;
      } else {
        int a = first > 2 ? (first - 2) * W : 0, b = (last + 4) * W < n ? (last + 4) * W : n;
        float g = 26000.f / peak;
        if (g > 40) g = 40;
        for (int i = a; i < b; i++) pcm[i] = (int16_t)(pcm[i] * g);
        uint32_t bytes = (uint32_t)(b - a) * 2;
        WavHead h = {{'R', 'I', 'F', 'F'}, 36 + bytes, {'W', 'A', 'V', 'E'}, {'f', 'm', 't', ' '}, 16, 1, 1, CLIP_RATE, CLIP_RATE * 2, 2, 16, {'d', 'a', 't', 'a'}, bytes};
        _fs->mkdir("/meshmash");
        _fs->mkdir(kClipDir);
        File f = _fs->open(path, "w");
        if (f) {
          bool ok = f.write((const uint8_t*)&h, sizeof h) == sizeof h && f.write((const uint8_t*)(pcm + a), bytes) == bytes;
          f.close();
          if (ok) result = Rec::Saved;
          else _fs->remove(path);
        }
      }
    }
    i2s_driver_uninstall(MIC_PORT);
  }
  free(pcm);
  if (!speakerOn()) _ok = false;
  _rec = result;
}
