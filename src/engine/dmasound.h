/* The STe's DMA sound ($FF8900-$FF8921) and the microwire/LMC1992 ($FF8922-5), ported from Hatari 2.4.1's
 * dmaSnd.c (GPL-2.0-or-later; third_party/hatari): 8-bit signed frames read through an 8-byte FIFO at 6258,
 * 12517, 25033 or 50066 Hz, mono or stereo, once or looping; the microwire shifting its 16 bits out in 16 us
 * before the LMC1992 takes the command; and the output stage: the DMA mixed with the YM2149 (mixing setting),
 * a DC filter, then the LMC1992's master/left/right volume and bass/treble shelf filter. */
#ifndef MYM_DMASOUND_H
#define MYM_DMASOUND_H

#include <stdint.h>

#define LMC_TONE_STEPS 13

typedef struct { float a1, b0, b1; } DmaShelf;

typedef struct {
    uint8_t io[0x40];               /* the register bytes as written */
    uint8_t ctrl;                   /* bit 0 play, bit 1 loop */
    uint8_t mode;                   /* bits 0-1 rate, bit 7 mono */
    uint32_t fstart, fend, fcount;  /* the frame playing and the address counter */
    int8_t fifo[8];
    int fifo_pos, fifo_n;
    int16_t frame_l, frame_r;       /* the sample playing (after the low-pass, gain 4) */
    int init_sample, lowpass;
    uint64_t frac;                  /* DMA samples per output sample, 32.32 */
    int16_t lp_l[2], lp_r[2];
    /* microwire */
    uint16_t mw_data, mw_mask;
    int mw_busy, mw_done;           /* a command is shifting out / has been sent */
    uint64_t mw_start;
    int mixing, bass, treble;
    uint16_t master, left, right;
    float gain_l, gain_r, coef[5], iir_l[2], iir_r[2];
    DmaShelf bass_t[LMC_TONE_STEPS], treb_t[LMC_TONE_STEPS];
    int32_t hpf_l[3], hpf_r[3];     /* x1, y1, y0 */
    int mute;
    uint32_t rate;
} DmaSound;

void dma_init(DmaSound *d, uint32_t output_rate);
void dma_write(DmaSound *d, uint32_t addr, uint8_t v, uint64_t cycle);
uint8_t dma_read(DmaSound *d, uint32_t addr, uint64_t cycle);
void dma_advance(DmaSound *d, uint64_t cycle);     /* the microwire up to this CPU cycle */
/* n output samples: ym (the YM2149's, 0..16383) mixed with the DMA (frames read from ram), through the
 * LMC1992, into out (stereo pairs, -1..1) */
void dma_mix(DmaSound *d, const uint8_t *ram, uint32_t ram_size, const int16_t *ym, float *out, int n);

#endif
