/* Runs espeak-ng from data compiled into the program: no file system. Files it
 * asks for by path are looked up in espk_files[]; the big ones are used where
 * they lie, the voice's text file is read line by line from memory. */
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { const char *name; const void *data; int len; } espk_file_t;
extern const espk_file_t espk_files[];
void *espeak_mem_map(const char *path, int *len);
int espk_file_length(const char *path);        /* as GetFileLength: -errno, -EISDIR */
typedef struct { const char *p, *end; } espk_text_t;
espk_text_t *espk_open(const char *path);      /* one at a time */
char *espk_gets(char *buf, int size, espk_text_t *t);
int espk_close(espk_text_t *t);
/* Bytes the engine holds now, and the most it has held. */
size_t espk_heap(void);
size_t espk_heap_peak(void);
int close(int fd);
#ifdef __cplusplus
}
#endif
