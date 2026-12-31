/* flite_say.h with Flite: its English front end, then its diphone synthesis redone
 * to work a pitch period at a time, from the packed voice in kal_data.c. */
#include <math.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include "flite.h"
#include "cst_synth.h"
#include "cst_utt_utils.h"
#include "cst_phoneset.h"
#include "usenglish.h"
#include "cmu_lex.h"
#include "kal.h"
#include "flite_say.h"
#include "say_mem.h"

extern const cst_phoneset us_phoneset;

typedef struct { float end; unsigned char phone, cluster; } seg_t;
typedef struct { float pos, f0; } target_t;

static cst_voice *s_voice;
static jmp_buf s_oom;

/* ---- the plan: what is left of an utterance once it has been worked out. The
 * rest is given back before any of it is spoken. */

static struct { seg_t *seg; target_t *tgt; int nSeg, nTgt; } s_plan;

static cst_utterance *plan(cst_utterance *u) {
  int n = 0, m = 0;
  cst_item *i;
  for (i = relation_head(utt_relation(u, "Segment")); i; i = item_next(i)) n++;
  for (i = relation_head(utt_relation(u, "Target")); i; i = item_next(i)) m++;
  s_plan.seg = (seg_t *)calloc(n + 1, sizeof(seg_t));
  s_plan.tgt = s_plan.seg ? (target_t *)calloc(m + 1, sizeof(target_t)) : NULL;
  if (!s_plan.tgt) {
    free(s_plan.seg);
    return u;
  }
  for (i = relation_head(utt_relation(u, "Segment")); i; i = item_next(i)) {
    const char *name = item_feat_string(i, "name");
    int p;
    seg_t *s = &s_plan.seg[s_plan.nSeg++];
    p = phone_id(&us_phoneset, name);
    s->phone = p < 0 ? phone_id(&us_phoneset, "pau") : p;
    s->end = item_feat_float(i, "end");
    s->cluster = cst_streq("-", ffeature_string(i, "ph_vc")) && cst_streq("-", ffeature_string(i, "R:SylStructure.n.ph_vc"));
  }
  for (i = relation_head(utt_relation(u, "Target")); i; i = item_next(i)) {
    target_t *t = &s_plan.tgt[s_plan.nTgt++];
    t->pos = item_feat_float(i, "pos");
    t->f0 = item_feat_float(i, "f0");
  }
  return u;
}

/* The voice says "ah" with its "aa". */
static cst_utterance *postlex(cst_utterance *u) {
  cmu_postlex(u);
  for (cst_item *i = relation_head(utt_relation(u, "Segment")); i; i = item_next(i))
    if (cst_streq(item_feat_string(i, "name"), "ah")) item_set_string(i, "name", "aa");
  return u;
}

/* ---- the voice */

static int find(int a, int b) {
  for (int i = 0; i < KAL_DIPHONES; i++)
    if (kal_dip[i * 4] == a && kal_dip[i * 4 + 1] == b) return i;
  return -1;
}

static int frameSize(int f) { return 66 + (kal_kind[f] & 63); }

static int residualBytes(int f) {
  const int mode = kal_kind[f] >> 6;
  return mode ? 1 + (frameSize(f) * (mode + 2) + 7) / 8 : 2;
}

static unsigned s_noise = 1;

/* The residual of voice frame f, centred in n samples. */
static void residual(int f, float *out, int n) {
  static float level[2][8];   /* (q / steps) ^ (1 / 0.7) */
  const unsigned char *p = kal_res + kal_off[f / 16];
  const int mode = kal_kind[f] >> 6, size = frameSize(f);
  for (int i = f & ~15; i < f; i++) p += residualBytes(i);
  if (!mode) {
    /* Flat noise of the rms each quarter had; 0 is silence. */
    for (int q = 0; q < 4; q++) {
      const int g = p[q >> 1] >> (q & 1 ? 0 : 4) & 15;
      const float peak = g ? 3 * powf(1.4962f, (float)g) * 1.732f : 0;
      for (int i = n * q / 4; i < n * (q + 1) / 4; i++) {
        s_noise = s_noise * 1103515245u + 12345u;
        out[i] = peak * ((float)(int)(s_noise >> 16 & 0x7fff) / 16384.0f - 1);
      }
    }
    return;
  }
  const int steps = (1 << (mode + 1)) - 1, bits = mode + 2;
  float *lv = level[mode - 1];
  if (!lv[steps & 7])
    for (int i = 1; i <= steps; i++) lv[i] = powf((float)i / steps, 1 / 0.7f);
  const float top = powf(2, *p++ / 16.0f);
  const int shift = (n - size) / 2;   /* below 0: the ends are cut off */
  unsigned acc = 0;
  int have = 0;
  memset(out, 0, n * sizeof *out);
  for (int i = 0; i < size; i++) {
    if (have < bits) { acc |= (unsigned)*p++ << have; have += 8; }
    const int v = (int)(acc & ((1u << bits) - 1)) - steps;
    acc >>= bits;
    have -= bits;
    if (i + shift >= 0 && i + shift < n) out[i + shift] = v < 0 ? -top * lv[-v] : top * lv[v];
  }
}

static void coefficients(int f, float *a) {
  float t[KAL_ORDER];
  for (int m = 0; m < KAL_ORDER; m++) {
    const float k = sinf((kal_lpc[f * KAL_ORDER + m] - 128) * (float)(M_PI / 2 / 127));
    for (int i = 0; i < m; i++) t[i] = a[i] - k * a[m - 1 - i];
    memcpy(a, t, m * sizeof *a);
    a[m] = k;
  }
}

#define MAX_PERIOD 200   /* 40 Hz */

/* ---- loudness, for a speaker the size of a coin: no bass, which it can't play
 * and which would use up the range; more of what makes words clear; quiet parts
 * brought up. The gain knows the next period's peak, so nothing is ever cut. */

typedef struct { float x1, x2, y1, y2; } biquad_t;

typedef struct {
  biquad_t bass, clear;
  float level, gain, edge;   /* gain: of the period held back; edge: where the last one ended */
  float held[MAX_PERIOD];
  int n;
} loud_t;

static float biquad(biquad_t *b, const float *k, float x) {
  const float y = k[0] * x + k[1] * b->x1 + k[2] * b->x2 - k[3] * b->y1 - k[4] * b->y2;
  b->x2 = b->x1;
  b->x1 = x;
  b->y2 = b->y1;
  b->y1 = y;
  return y;
}

/* The period held back, on its way from one gain to the next. */
static bool letGo(loud_t *l, float next, say_pcm_fn out, void *ctx) {
  int16_t pcm[MAX_PERIOD];
  const float to = l->gain < next ? l->gain : next;
  if (!l->n) return true;
  for (int i = 0; i < l->n; i++) pcm[i] = (int16_t)(l->held[i] * (l->edge + (to - l->edge) * i / l->n));
  l->edge = to;
  return out(ctx, pcm, l->n);
}

static bool louder(loud_t *l, const float *x, int n, say_pcm_fn out, void *ctx) {
  static const float kBass[5] = {0.736120f, -1.472240f, 0.736120f, -1.401367f, 0.543112f};    /* high-pass, 550 Hz */
  static const float kClear[5] = {2.192305f, -1.437067f, 0.544963f, 0.125828f, 0.174373f};    /* +12 dB from 1.7 kHz up */
  float y[MAX_PERIOD], sum = 0, peak = 1, gain;
  for (int i = 0; i < n; i++) {
    y[i] = biquad(&l->clear, kClear, biquad(&l->bass, kBass, x[i]));
    sum += y[i] * y[i];
    if (fabsf(y[i]) > peak) peak = fabsf(y[i]);
  }
  l->level *= 1 - 0.0009f * n;   /* up at once, down in about a tenth of a second */
  sum = sqrtf(sum / n) + 1;
  if (sum > l->level) l->level = sum;
  gain = powf(13000 / l->level, 0.85f);
  if (gain > 3) gain = 3;
  if (gain > 31000 / peak) gain = 31000 / peak;
  if (!l->n) l->edge = gain;
  if (!letGo(l, gain, out, ctx)) return false;
  memcpy(l->held, y, n * sizeof *y);
  l->n = n;
  l->gain = gain;
  return true;
}

static bool speak(say_pcm_fn out, void *ctx) {
  float past[KAL_ORDER] = {0}, a[KAL_ORDER], res[MAX_PERIOD];
  loud_t loud = {0};
  int unit = -1, dip = 0, start = 0, end = 0, unitEnd = 0, unitSize = 0, unitStart = 0;   /* the half diphone being said */
  const int units = 2 * (s_plan.nSeg - 1);
  float index = 0, stretch = 0, lpos = 0, lf0 = 120;
  double time = 0;
  int last = 0;
  if (units < 2) return true;
  for (int t = 0; t < s_plan.nTgt; t++) {
    const float pos = s_plan.tgt[t].pos, f0 = s_plan.tgt[t].f0;
    const float slope = pos > lpos ? (f0 - lf0) / (pos - lpos) : 0;
    while (time < pos) {
      time += 1 / (lf0 + ((float)time - lpos) * slope);
      const int at = (int)(KAL_RATE * time);
      while (unit < 0 || at > unitEnd) {
        const seg_t *s;
        if (++unit >= units) return letGo(&loud, 0, out, ctx);
        s = &s_plan.seg[unit / 2];
        if (!(unit & 1)) {
          dip = s->cluster ? find(s[0].phone, s[1].phone | 128) : -1;
          if (dip < 0) dip = find(s[0].phone, s[1].phone);
          if (dip < 0) dip = 0;
          start = kal_start[dip];
          end = start + kal_dip[dip * 4 + 2];
        } else {
          start = end;
          end = start + kal_dip[dip * 4 + 3];
        }
        unitStart = unitEnd;
        unitEnd = (int)(KAL_RATE * (unit & 1 ? (s[0].end + s[1].end) / 2 : s[0].end));
        unitSize = 0;
        for (int f = start; f < end; f++) unitSize += frameSize(f);
        index = 0;
        stretch = unitEnd > unitStart ? (float)unitSize / (unitEnd - unitStart) : 1;
      }
      /* The frame nearest to where the target is in the unit. */
      int f = start;
      for (float d = 0; f < end - 1; f++) {
        const float next = d + frameSize(f);
        if (fabsf(index - d) < fabsf(index - next)) break;
        d = next;
      }
      int n = at - last;
      if (n > MAX_PERIOD) n = MAX_PERIOD;
      last = at;
      residual(f, res, n);
      coefficients(f, a);
      for (int i = 0; i < n; i++) {
        float x = res[i];
        for (int c = 0; c < KAL_ORDER; c++) x += a[c] * (i > c ? res[i - 1 - c] : past[c - i]);
        res[i] = x;
      }
      if (n >= KAL_ORDER)
        for (int c = 0; c < KAL_ORDER; c++) past[c] = res[n - 1 - c];
      index += n * stretch;
      if (n > 0 && !louder(&loud, res, n, out, ctx)) return false;
    }
    lf0 = f0;
    lpos = pos;
  }
  return letGo(&loud, 0, out, ctx);
}

/* ---- flite_say.h */

void say_no_memory(void) { longjmp(s_oom, 1); }

int say_begin(void) {
  cst_voice *v;
  if (s_voice) return KAL_RATE;
  if (setjmp(s_oom)) { say_end(); return 0; }
  v = new_voice();
  v->name = "kal";
  usenglish_init(v);
  feat_set(v->features, "lexicon", lexicon_val(cmu_lex_init()));
  feat_set_float(v->features, "int_f0_target_mean", 95.0f);
  feat_set_float(v->features, "int_f0_target_stddev", 11.0f);
  feat_set(v->features, "postlex_func", uttfunc_val(&postlex));
  feat_set(v->features, "wave_synth_func", uttfunc_val(&plan));
  s_voice = v;
  return KAL_RATE;
}

/* Letters with accents without them: the front end knows only ASCII. */
static void plain(char *out, int n, const char *in) {
  static const char kLatin[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"   /* U+00C0 */
                               "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLl"   /* U+0100 */
                               "NnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
  const unsigned char *p = (const unsigned char *)in;
  int k = 0;
  while (*p && k < n - 1) {
    if (*p < 0x80) { out[k++] = *p++; continue; }
    unsigned cp = 0;
    if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) cp = (*p & 31) << 6 | (p[1] & 63);
    else if (p[0] == 0xE2 && p[1] == 0x80 && (p[2] == 0x98 || p[2] == 0x99)) out[k++] = '\'';
    if (cp >= 0xC0 && cp < 0xC0 + sizeof kLatin - 1) out[k++] = kLatin[cp - 0xC0];
    else if (cp == 0xA0) out[k++] = ' ';
    for (p++; (*p & 0xC0) == 0x80; p++) {}
  }
  out[k] = 0;
}

/* 1: said, 0: stopped by `out`, -1: not enough memory for it in one go. */
static int sayPiece(const char *text, int wpm, say_pcm_fn out, void *ctx) {
  const int mark = say_mem_mark();
  bool ok;
  memset(&s_plan, 0, sizeof s_plan);
  if (!setjmp(s_oom)) {
    cst_utterance *u = new_utterance();
    utt_set_input_text(u, text);
    utt_init(u, s_voice);
    feat_set_float(u->features, "duration_stretch", 1.1f * 175 / (wpm < 80 ? 80 : wpm > 450 ? 450 : wpm));
    utt_synth(u);   /* up to plan() */
  }
  say_mem_release(mark);
  if (!s_plan.tgt) return -1;
  ok = speak(out, ctx);
  free(s_plan.seg);
  free(s_plan.tgt);
  return ok;
}

static bool sayPlain(char *text, int wpm, say_pcm_fn out, void *ctx) {
  const int how = sayPiece(text, wpm, out, ctx), n = strlen(text);
  if (how >= 0 || n < 8) return how == 1;
  /* In halves, between words if there are any. */
  int cut = n / 2;
  for (int d = 0; d < n / 2 - 1; d++) {
    if (text[n / 2 - d] == ' ') { cut = n / 2 - d; break; }
    if (text[n / 2 + d] == ' ') { cut = n / 2 + d; break; }
  }
  const char was = text[cut];
  text[cut] = 0;
  if (!sayPlain(text, wpm, out, ctx)) return false;
  text[cut] = was;
  return sayPlain(text + cut, wpm, out, ctx);
}

bool say_text(const char *text, int wpm, say_pcm_fn out, void *ctx) {
  char t[256];
  if (!s_voice) return false;
  plain(t, sizeof t, text);
  return sayPlain(t, wpm, out, ctx);
}

void say_end(void) {
  say_mem_release(0);
  s_voice = NULL;
}
