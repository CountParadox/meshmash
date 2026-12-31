/* What Flite's front end links against but never uses here: files, other kinds
 * of voices, waves of its own. */
#include <stdarg.h>
#include <stdio.h>
#include "cst_file.h"
#include "cst_val.h"

int cst_sprintf(char *s, const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  int n = vsprintf(s, fmt, a);
  va_end(a);
  return n;
}
int cst_fprintf(cst_file f, const char *fmt, ...) { (void)f; (void)fmt; return 0; }
cst_file cst_fopen(const char *path, int mode) { (void)path; (void)mode; return NULL; }
int cst_fclose(cst_file f) { (void)f; return 0; }
long cst_fseek(cst_file f, long pos, int whence) { (void)f; (void)pos; (void)whence; return -1; }
int cst_fgetc(cst_file f) { (void)f; return EOF; }
const int cst_endian_loc = 1;

void val_delete_wave(void *v) { (void)v; }
void val_delete_track(void *v) { (void)v; }
void val_delete_lpcres(void *v) { (void)v; }
void val_delete_cg_db(void *v) { (void)v; }
void val_delete_audio_streaming_info(void *v) { (void)v; }
void *val_audio_streaming_info(const cst_val *v) { (void)v; return NULL; }
void *val_wave(const cst_val *v) { (void)v; return NULL; }
cst_val *wave_val(const void *v) { (void)v; return NULL; }
int flite_munmap_clunit_voxdata(void *v) { (void)v; return 0; }
