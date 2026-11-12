/* The YM2149 (Hatari's model): tone and buzzer rates from the 250 kHz counters, period 0 as 1, envelopes,
 * the measured mixing table, mutes and resampling. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/ym2149.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static Ym2149 y;

/* rising edges of channel A's square in ticks counter steps, as a frequency */
static double tone_hz(uint32_t ticks)
{
    int rises = 0, prev = ym_tone_out(&y, 0);
    for (uint32_t i = 0; i < ticks; i++) {
        ym_run(&y, 1);
        int now = ym_tone_out(&y, 0);
        if (now && !prev) rises++;
        prev = now;
        int16_t b[8]; ym_pull(&y, b, 8);
    }
    return rises * (double)YM_COUNTER / ticks;
}

static int16_t level_after(uint32_t ticks)
{
    int16_t b[16], last = 0;
    for (uint32_t i = 0; i < ticks; i++) { ym_run(&y, 1); int n = ym_pull(&y, b, 16); if (n) last = b[n - 1]; }
    return last;
}

int main(void)
{
    ym_init(&y, 48000);
    /* a square on channel A: period $1C0 -> 250331 / 2 / 448 = 279.4 Hz */
    ym_write(&y, 0, 0xC0); ym_write(&y, 1, 0x01);
    ym_write(&y, 7, 0x3E);
    ym_write(&y, 8, 15);
    double f = tone_hz(YM_COUNTER);
    CHECK(fabs(f - YM_COUNTER / 2.0 / 0x1C0) < 1.5, "square at %.1f Hz, want %.1f", f, YM_COUNTER / 2.0 / 0x1C0);
    /* period 0 sounds as period 1 */
    ym_write(&y, 0, 0); ym_write(&y, 1, 0);
    double f0 = tone_hz(10000);
    ym_write(&y, 0, 1);
    double f1 = tone_hz(10000);
    CHECK(fabs(f0 - f1) < 1, "period 0 as 1: %.0f vs %.0f Hz", f0, f1);
    /* the mixing table: full scale is 16383, volumes grow, and three channels don't add up */
    CHECK(ym_level(31, 31, 31) == 16383, "full scale %d", ym_level(31, 31, 31));
    CHECK(ym_level(0, 0, 0) == 0, "silence %d", ym_level(0, 0, 0));
    int mono = 1;
    for (int v = 1; v < 32; v++) mono &= ym_level(v, 0, 0) > ym_level(v - 1, 0, 0);
    CHECK(mono, "channel A's levels rise with the volume");
    CHECK(ym_level(31, 0, 0) * 3 > ym_level(31, 31, 31) * 1.2, "the channels compress: one %d, three %d",
          ym_level(31, 0, 0), ym_level(31, 31, 31));
    /* the buzzer: shape 8 (saw down, repeating), period 64 -> 250331 / 32 / 64 = 122 Hz */
    ym_write(&y, 7, 0x3F);
    ym_write(&y, 8, 0x10);
    ym_write(&y, 11, 64); ym_write(&y, 12, 0);
    ym_write(&y, 13, 0x08);
    int wraps = 0, prev = ym_env_level(&y);
    for (uint32_t i = 0; i < YM_COUNTER; i++) {
        ym_run(&y, 1);
        int l = ym_env_level(&y);
        if (l > prev) wraps++;
        prev = l;
        int16_t b[8]; ym_pull(&y, b, 8);
    }
    CHECK(fabs(wraps - YM_COUNTER / 32.0 / 64) < 1.5, "buzzer cycles %d a second, want %.1f", wraps, YM_COUNTER / 32.0 / 64);
    ym_write(&y, 13, 0x00);
    level_after(64 * 40);
    CHECK(ym_env_level(&y) == 0, "shape 0 ends silent (level %d)", ym_env_level(&y));
    ym_write(&y, 13, 0x0D);
    level_after(64 * 40);
    CHECK(ym_env_level(&y) == 31, "shape D holds at the top (level %d)", ym_env_level(&y));
    /* a muted channel is silent */
    CHECK(level_after(2000) > 8000, "the envelope at the top is loud (one channel: about half of full scale)");
    ym_set_mute(&y, 0, 1);
    CHECK(level_after(2000) < 100, "muted, channel A is silent");
    /* resampling: a second of steps is 48000 samples */
    Ym2149 z;
    ym_init(&z, 48000);
    static int16_t out[60000];
    int n = 0;
    for (int i = 0; i < 100; i++) { ym_run(&z, YM_COUNTER / 100); n += ym_pull(&z, out, 60000); }
    CHECK(abs(n - 48000) <= 8, "a second gives %d samples", n);
    printf(fails ? "%d failed\n" : "ym2149: all passed\n", fails);
    return fails != 0;
}
