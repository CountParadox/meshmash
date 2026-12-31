/* Packs Flite's cmu_us_kal voice for a small flash: reflection coefficients
 * in 8 bits, residuals in 3 or 4 bits a sample, noise (a gain per quarter
 * frame) for unvoiced phones and quiet frames. Build Flite (see
 * lib/flite-say/README.md), then:
 *
 *   gcc -O2 -I FLITE/include mkvoice.c -L FLITE/build/.../lib -lflite_cmu_us_kal \
 *       -lflite_usenglish -lflite_cmulex -lflite -lm -o mkvoice
 *   ./mkvoice 3 30 lib/flite-say/src/kal_data.c
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cst_diphone.h"
#include "cst_phoneset.h"
extern const cst_diphone_db cmu_us_kal_db;
extern const cst_phoneset us_phoneset;
#define NC 10
#define GAMMA 0.7
static int ulaw(unsigned char u) {
  u = ~u;
  int v = ((((u & 15) << 3) + 0x84) << ((u >> 4) & 7)) - 0x84;
  return u & 0x80 ? -v : v;
}
static void reflect(const double *a, double *k) {
  double c[NC + 1], t[NC + 1];
  for (int i = 1; i <= NC; i++) c[i] = a[i - 1];
  for (int m = NC; m >= 1; m--) {
    double r = c[m];
    k[m - 1] = r;
    for (int i = 1; i < m; i++) t[i] = (c[i] + r * c[m - i]) / (1 - r * r);
    for (int i = 1; i < m; i++) c[i] = t[i];
  }
}
static FILE *f;
static long total;
static void put(const char *type, const char *name, const void *p, int n, int size) {
  fprintf(f, "const %s %s[%d] = {", type, name, n);
  for (int i = 0; i < n; i++) {
    unsigned v = size == 1 ? ((unsigned char *)p)[i] : size == 2 ? ((unsigned short *)p)[i] : ((unsigned *)p)[i];
    fprintf(f, "%s%u,", i % 24 ? "" : "\n", v);
  }
  fprintf(f, "\n};\n");
  total += (long)n * size;
  printf("%-10s %ld\n", name, (long)n * size);
}
static int gain(double rms) {   /* 16 steps of 3.5 dB from 3 */
  int g = (int)floor(20 * log10(rms / 3 + 1e-9) / 3.5 + 1.5);
  return g < 0 ? 0 : g > 15 ? 15 : g;
}
int main(int ac, char **av) {
  const int bits = atoi(av[1]);
  const double quiet = atof(av[2]);
  const cst_sts_list *s = cmu_us_kal_db.sts;
  static unsigned char noisy[20000], kind[20000], lpc[20000 * NC], res[2000000];
  static unsigned off[2000];
  static unsigned char dip[1623][4];
  static unsigned short start[1624];
  int nf = 0, n = 0;
  for (int i = 0; i < cmu_us_kal_db.num_entries; i++) {
    const cst_diphone_entry *e = &cmu_us_kal_db.diphones[i];
    char a[24], *b;
    strcpy(a, e->name);
    int cluster = 0;
    if ((b = strstr(a, "_-_"))) { *b = 0; b += 3; cluster = 1; }
    else { b = strchr(a, '-'); *b++ = 0; }
    int pa = phone_id(&us_phoneset, a), pb = phone_id(&us_phoneset, b);
    if (pa < 0 || pb < 0) { printf("? %s\n", e->name); return 1; }
    dip[i][0] = pa; dip[i][1] = pb | (cluster ? 128 : 0); dip[i][2] = e->pb_pm; dip[i][3] = e->end_pm;
    start[i] = e->start_pm;
    for (int h = 0, fr = e->start_pm; h < 2; h++)
      for (int j = 0; j < (h ? e->end_pm : e->pb_pm); j++, fr++) {
        const char *p = h ? b : a;
        noisy[fr] = !strcmp(p, "pau") || !strcmp(p, "s") || !strcmp(p, "sh") || !strcmp(p, "f") || !strcmp(p, "th") || !strcmp(p, "hh");
        if (fr >= nf) nf = fr + 1;
      }
  }
  int nNoise = 0;
  for (int i = 0; i < nf; i++) {
    double a[NC], k[NC];
    for (int j = 0; j < NC; j++) a[j] = s->frames[i * NC + j] / 65535.0 * s->coeff_range + s->coeff_min;
    reflect(a, k);
    for (int j = 0; j < NC; j++) lpc[i * NC + j] = (unsigned char)floor(asin(k[j]) / (M_PI / 2) * 127 + 128.5);
    int size = s->ressizes[i], lead = 0, x[256], mx = 1;
    extern unsigned char *cst_g721_decode(int *, int, const unsigned char *);
    int un;
    unsigned char *d = cst_g721_decode(&un, (size + 8 + 1) / 2, s->residuals + s->resoffs[i]);
    lead = 8;
    double e = 0;
    for (int j = 0; j < size; j++) { x[j] = ulaw(d[lead + j]); if (abs(x[j]) > mx) mx = abs(x[j]); e += (double)x[j] * x[j]; }
    free(d);
    if (i % 16 == 0) off[i / 16] = n;
    int mode = noisy[i] || sqrt(e / size) < quiet ? 0 : bits == 4 ? 2 : 1;
    kind[i] = (size - 66) | mode << 6;
    if (!mode) {
      nNoise++;
      int g[4];
      for (int q = 0; q < 4; q++) {
        double z = 0;
        int j0 = size * q / 4, j1 = size * (q + 1) / 4;
        for (int j = j0; j < j1; j++) z += (double)x[j] * x[j];
        g[q] = gain(sqrt(z / (j1 - j0)));
      }
      res[n++] = g[0] << 4 | g[1];
      res[n++] = g[2] << 4 | g[3];
      continue;
    }
    const int lv = (1 << (mode + 1)) - 1;   /* 3 or 7 steps each way */
    int m = (int)ceil(log2(mx) * 16);       /* peak: 2^(m/16) */
    if (m > 255) m = 255;
    double top = pow(2, m / 16.0);
    res[n++] = m;
    unsigned acc = 0;
    int have = 0;
    for (int j = 0; j < size; j++) {
      int q = (int)floor(lv * pow(abs(x[j]) / top, GAMMA) + .5);
      unsigned v = (x[j] < 0 ? lv - q : lv + q);
      acc |= v << have;
      have += mode + 2;
      while (have >= 8) { res[n++] = acc; acc >>= 8; have -= 8; }
    }
    if (have) res[n++] = acc;
  }
  f = fopen(av[3], "w");
  fprintf(f, "/* Made by tools/flite-voice from Flite's cmu_us_kal. */\n#include \"kal.h\"\n");
  put("unsigned char", "kal_kind", kind, nf, 1);
  put("unsigned char", "kal_lpc", lpc, nf * NC, 1);
  put("unsigned int", "kal_off", off, (nf + 15) / 16, 4);
  put("unsigned char", "kal_res", res, n, 1);
  put("unsigned char", "kal_dip", dip, 1623 * 4, 1);
  put("unsigned short", "kal_start", start, 1623, 2);
  fclose(f);
  printf("frames %d, noise %d, total %ld\n", nf, nNoise, total);
  return 0;
}
