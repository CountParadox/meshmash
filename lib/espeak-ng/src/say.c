#include "config-espk.h"
#include "say.h"
#include "libespeak-ng/mem_alloc.h"
#include <string.h>
#include "speak_lib.h"
#include "espeak-ng/espeak_ng.h"

static say_pcm_fn s_out;
static void *s_ctx;

static int onPcm(short *pcm, int n, espeak_EVENT *ev) {
  (void)ev;
  return pcm && n > 0 && s_out && !s_out(s_ctx, pcm, n);   /* 1 aborts */
}

int say_begin(void) {
  int rate = espeak_Initialize(AUDIO_OUTPUT_RETRIEVAL, 40, "/espk", espeakINITIALIZE_DONT_EXIT);
  if (rate <= 0) return 0;
  espeak_SetSynthCallback(onPcm);
  if (espeak_SetVoiceByName("en") != EE_OK) {
    say_end();
    return 0;
  }
  return rate;
}

bool say_text(const char *text, int wpm, say_pcm_fn out, void *ctx) {
  s_out = out;
  s_ctx = ctx;
  espeak_SetParameter(espeakRATE, wpm, 0);
  espeak_ERROR e = espeak_Synth(text, strlen(text) + 1, 0, POS_CHARACTER, 0, espeakCHARS_UTF8, NULL, NULL);
  s_out = NULL;
  return e == EE_OK;
}

void say_end(void) {
  espeak_Terminate();
  espk_release();
}
