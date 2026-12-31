#include "espk_port.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "libespeak-ng/mem_alloc.h"

static const espk_file_t *find(const char *path) {
  for (const espk_file_t *f = espk_files; f->name; f++)
    if (!strcmp(f->name, path)) return f;
  return NULL;
}

void *espeak_mem_map(const char *path, int *len) {
  const espk_file_t *f = find(path);
  if (!f) return NULL;
  *len = f->len;
  return (void *)f->data;
}

int espk_file_length(const char *path) {
  if (!strcmp(path, "/espk")) return -EISDIR;
  const espk_file_t *f = find(path);
  return f ? f->len : -ENOENT;
}

static espk_text_t s_text;
espk_text_t *espk_open(const char *path) {
  const espk_file_t *f = find(path);
  if (!f) return NULL;
  s_text.p = (const char *)f->data;
  s_text.end = s_text.p + f->len;
  return &s_text;
}

char *espk_gets(char *buf, int size, espk_text_t *t) {
  int n = 0;
  while (n < size - 1 && t->p < t->end) {
    char c = *t->p++;
    buf[n++] = c;
    if (c == '\n') break;
  }
  buf[n] = 0;
  return n ? buf : NULL;
}

int espk_close(espk_text_t *t) { t->p = t->end = NULL; return 0; }

/* Allocations carry their size in front, for the figures; blocks that are the
 * compiled-in data (the engine frees what it mapped) are left alone. */
#define HEAD 8
static size_t s_now, s_peak;
size_t espk_heap(void) { return s_now; }
size_t espk_heap_peak(void) { return s_peak; }

static int isData(const void *p) {
  for (const espk_file_t *f = espk_files; f->name; f++)
    if (p == f->data) return 1;
  return 0;
}

void *espeak_malloc(size_t n) {
  char *p = malloc(n + HEAD);
  if (!p) return NULL;
  *(size_t *)p = n;
  s_now += n;
  if (s_now > s_peak) s_peak = s_now;
  return p + HEAD;
}

void *espeak_calloc(size_t a, size_t b) {
  void *p = espeak_malloc(a * b);
  if (p) memset(p, 0, a * b);
  return p;
}

void espeak_free(void *p) {
  if (!p || isData(p)) return;
  s_now -= *(size_t *)((char *)p - HEAD);
  free((char *)p - HEAD);
}

void *espeak_realloc(void *q, size_t n) {
  void *p = espeak_malloc(n);
  if (!p || !q) return p;
  size_t o = *(size_t *)((char *)q - HEAD);
  memcpy(p, q, o < n ? o : n);
  espeak_free(q);
  return p;
}

static void **s_kept[12];
void espk_keep(void **slot) {
  for (int i = 0; i < 12; i++) {
    if (s_kept[i] == slot) return;
    if (!s_kept[i]) { s_kept[i] = slot; return; }
  }
}
void espk_release(void) {
  for (int i = 0; i < 12 && s_kept[i]; i++) {
    espeak_free(*s_kept[i]);
    *s_kept[i] = NULL;
  }
}

void espeak_SetUsePsram(int e) { (void)e; }
int espeak_GetUsePsram(void) { return 0; }
int espeak_PsramAvailable(void) { return 0; }
