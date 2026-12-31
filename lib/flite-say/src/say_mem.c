/* Flite takes thousands of tiny blocks for a sentence. They are cut from
 * chunks here, with a word in front of each instead of what the heap adds. */
#include <stdlib.h>
#include <string.h>
#include "cst_alloc.h"
#include "flite_say.h"
#include "say_mem.h"

#define CHUNK 2048
#define LIMIT 48000   /* the rest of the device needs memory too */
#define KINDS 32   /* blocks of up to 128 bytes are used again, by size in words */

typedef struct chunk { struct chunk *next; int size; } chunk_t;

static chunk_t *s_chunks;                 /* newest first */
static char *s_at, *s_end;                /* what is left of the newest shared one */
static void *s_free[KINDS + 1];
static int s_count;
static size_t s_now, s_peak;

static char *chunk(int size) {
  chunk_t *c = s_now + size > LIMIT ? NULL : (chunk_t *)malloc(sizeof *c + size);
  if (!c) say_no_memory();
  c->next = s_chunks;
  c->size = size;
  s_chunks = c;
  s_count++;
  s_now += sizeof *c + size;
  if (s_now > s_peak) s_peak = s_now;
  return (char *)(c + 1);
}

void *cst_safe_alloc(int size) {
  const int words = size < 1 ? 1 : (size + 3) / 4, bytes = (words + 1) * 4;
  int *b;
  if (words <= KINDS && s_free[words]) {
    b = (int *)s_free[words];
    memcpy(&s_free[words], b + 1, sizeof(void *));
  } else if (bytes > CHUNK / 4) {
    b = (int *)chunk(bytes);
  } else {
    if (s_end - s_at < bytes) {
      s_at = chunk(CHUNK);
      s_end = s_at + CHUNK;
    }
    b = (int *)s_at;
    s_at += bytes;
  }
  *b = words;
  return memset(b + 1, 0, words * 4);
}

void *cst_safe_calloc(int size) { return cst_safe_alloc(size); }

void cst_free(void *p) {
  int *b = (int *)p - 1;
  if (!p || *b > KINDS || *b * 4 < (int)sizeof(void *)) return;   /* the big ones go with the rest */
  memcpy(p, &s_free[*b], sizeof(void *));
  s_free[*b] = b;
}

void *cst_safe_realloc(void *p, int size) {
  void *n = cst_safe_alloc(size);
  if (p) {
    const int old = ((int *)p)[-1] * 4;
    memcpy(n, p, old < size ? old : size);
    cst_free(p);
  }
  return n;
}

int say_mem_mark(void) {
  s_at = s_end = NULL;   /* what follows starts a chunk of its own */
  return s_count;
}

void say_mem_release(int mark) {
  while (s_count > mark) {
    chunk_t *c = s_chunks;
    s_chunks = c->next;
    s_now -= sizeof *c + c->size;
    free(c);
    s_count--;
  }
  memset(s_free, 0, sizeof s_free);
  s_at = s_end = NULL;
}

size_t say_heap(void) { return s_now; }
size_t say_heap_peak(void) { return s_peak; }
