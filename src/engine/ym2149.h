/* The YM2149 as the STe has it, ported from Hatari 2.4.1's sound.c (GPL-2.0-or-later; third_party/hatari):
 * its counters step at 250 kHz (counting up to the period; a period of 0 acts as 1; the noise steps at half
 * rate), envelopes are 3 blocks of 32 levels, and the three channels' levels make one output level through
 * Paulo Simoes' table measured on a real ST. The 250 kHz signal goes through Hatari's PWM alias filter and is
 * resampled to the output rate by weighted average. Levels are 0..16383 (the STe's half range, uncentred). */
#ifndef MYM_YM2149_H
#define MYM_YM2149_H

#include <stdint.h>

#include "clocks.h"

#define YM_RING 32768

typedef struct {
    uint8_t reg[16];
    uint16_t tone_per[3], tone_count[3], tone_val[3];
    uint16_t noise_per, noise_count, noise_val;
    uint16_t env_per, env_count;
    uint32_t env_pos;
    int env_shape;
    uint32_t mixer_t[3], mixer_n[3];
    uint32_t rnd;
    uint16_t env_mask, vol3;        /* (5 bits a voice: C B A) */
    uint16_t freq_div2;
    int32_t lpf_y0, lpf_x1;         /* PWM alias filter */
    int16_t ring[YM_RING];          /* the 250 kHz signal */
    int wpos, rpos;
    uint32_t pos_fract;             /* resampler */
    uint32_t rate;
    uint16_t mute;                  /* 5-bit voice fields cleared: those channels silent */
} Ym2149;

void ym_init(Ym2149 *y, uint32_t output_rate);
void ym_write(Ym2149 *y, int reg, uint8_t value);
void ym_run(Ym2149 *y, uint32_t ticks);             /* ticks of the 250 kHz clock */
int ym_pull(Ym2149 *y, int16_t *out, int max);      /* output-rate samples ready (0..16383) */
void ym_set_mute(Ym2149 *y, int channel, int muted);
int ym_env_level(const Ym2149 *y);                  /* the envelope's level now, 0..31 */
int ym_tone_out(const Ym2149 *y, int channel);      /* the square's state, 0 or 1 */
int ym_level(int a5, int b5, int c5);               /* the table: three 5-bit levels -> 0..16383 */

#endif
