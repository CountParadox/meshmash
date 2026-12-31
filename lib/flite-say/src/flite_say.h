/* Text to speech for MeshMash: Flite with its kal voice packed small, one blocking call at a time from
 * one task. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Samples (16-bit mono at say_begin()'s rate) as they are made; false stops. */
typedef bool (*say_pcm_fn)(void *ctx, const int16_t *pcm, int n);

/* Load the voice. The sample rate, or 0 (not enough memory). */
int say_begin(void);
/* Speak `text` (UTF-8, best kept to a sentence). `wpm`: 80-450, 175 is normal. */
bool say_text(const char *text, int wpm, say_pcm_fn out, void *ctx);
/* Give the memory back. */
void say_end(void);
/* Bytes the engine holds now, and the most it has held. */
#define KAL_RATE 8000
size_t say_heap(void);
size_t say_heap_peak(void);
#ifdef __cplusplus
}
#endif
