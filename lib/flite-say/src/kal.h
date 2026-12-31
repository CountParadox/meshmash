/* Flite's cmu_us_kal diphones as tools/flite-voice packs them. A frame is one
 * pitch period (66 to 120 samples at 8 kHz). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#ifndef KAL_RATE
#define KAL_RATE 8000
#endif
#define KAL_ORDER 10
#define KAL_DIPHONES 1623
extern const unsigned char kal_kind[];   /* size - 66, | 64 or 128: a residual of 3 or 4 bits a sample, or none: noise */
extern const unsigned char kal_lpc[];    /* KAL_ORDER reflection coefficients: asin, 1 to 255 */
extern const unsigned int kal_off[];     /* where every 16th frame's residual starts in kal_res */
extern const unsigned char kal_res[];
extern const unsigned char kal_dip[];    /* 4 each, sorted by name: phones (| 128: in a cluster), frames before and after the middle */
extern const unsigned short kal_start[]; /* a diphone's first frame */
#ifdef __cplusplus
}
#endif
