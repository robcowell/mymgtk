/* Ported from Hatari 2.4.1 src/sound.c (GPL-2.0-or-later), see ym2149.h and third_party/hatari/README.md. */
#include "ym2149.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

enum { ENV_GODOWN, ENV_GOUP, ENV_DOWN, ENV_UP };
static const int ENV_DEF[16][3] = {
    {ENV_GODOWN, ENV_DOWN, ENV_DOWN}, {ENV_GODOWN, ENV_DOWN, ENV_DOWN}, {ENV_GODOWN, ENV_DOWN, ENV_DOWN},
    {ENV_GODOWN, ENV_DOWN, ENV_DOWN}, {ENV_GOUP, ENV_DOWN, ENV_DOWN}, {ENV_GOUP, ENV_DOWN, ENV_DOWN},
    {ENV_GOUP, ENV_DOWN, ENV_DOWN}, {ENV_GOUP, ENV_DOWN, ENV_DOWN}, {ENV_GODOWN, ENV_GODOWN, ENV_GODOWN},
    {ENV_GODOWN, ENV_DOWN, ENV_DOWN}, {ENV_GODOWN, ENV_GOUP, ENV_GODOWN}, {ENV_GODOWN, ENV_UP, ENV_UP},
    {ENV_GOUP, ENV_GOUP, ENV_GOUP}, {ENV_GOUP, ENV_UP, ENV_UP}, {ENV_GOUP, ENV_GODOWN, ENV_GOUP},
    {ENV_GOUP, ENV_DOWN, ENV_DOWN},
};
static const uint16_t VOL4TO5[16] = {0, 1, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31};

/* Paulo Simoes' table, [C][B][A] */
static const uint16_t volumetable_original[16][16][16] =
#include "../../third_party/hatari/ym2149_fixed_vol.h"
;

static uint16_t env_waves[16][96];
static uint16_t vol5_u16[32][32][32];
static int16_t vol5[32 * 32 * 32];      /* indexed C<<10 | B<<5 | A */
static bool tables_built;

#define MERGE(c, b, a) ((uint16_t)((c) << 10 | (b) << 5 | (a)))
#define SQUARE_UP 0x1F

static void interpolate(uint16_t t[32][32][32])
{
    int i, j, k;
    for (i = 1; i < 32; i += 2) {
        for (j = 1; j < 32; j += 2) {
            for (k = 1; k < 32; k += 2)
                t[i][j][k] = volumetable_original[(i - 1) / 2][(j - 1) / 2][(k - 1) / 2];
            t[i][j][0] = t[i][j][1];
            t[i][j][1] = t[i][j][3];
            t[i][j][3] = (uint16_t)(0.5 + sqrt((double)t[i][j][1] * t[i][j][5]));
            for (k = 2; k < 32; k += 2)
                t[i][j][k] = (uint16_t)(0.5 + sqrt((double)t[i][j][k - 1] * t[i][j][k + 1]));
        }
        for (k = 0; k < 32; k++) {
            t[i][0][k] = t[i][1][k];
            t[i][1][k] = t[i][3][k];
            t[i][3][k] = (uint16_t)(0.5 + sqrt((double)t[i][1][k] * t[i][5][k]));
        }
        for (j = 2; j < 32; j += 2)
            for (k = 0; k < 32; k++)
                t[i][j][k] = (uint16_t)(0.5 + sqrt((double)t[i][j - 1][k] * t[i][j + 1][k]));
    }
    for (j = 0; j < 32; j++)
        for (k = 0; k < 32; k++) {
            t[0][j][k] = t[1][j][k];
            t[1][j][k] = t[3][j][k];
            t[3][j][k] = (uint16_t)(0.5 + sqrt((double)t[1][j][k] * t[5][j][k]));
        }
    for (i = 2; i < 32; i += 2)
        for (j = 0; j < 32; j++)
            for (k = 0; k < 32; k++)
                t[i][j][k] = (uint16_t)(0.5 + sqrt((double)t[i - 1][j][k] * t[i + 1][j][k]));
}

static void build_tables(void)
{
    for (int env = 0; env < 16; env++)
        for (int block = 0; block < 3; block++) {
            int vol = 0, inc = 0;
            switch (ENV_DEF[env][block]) {
            case ENV_GODOWN: vol = 31; inc = -1; break;
            case ENV_GOUP: vol = 0; inc = 1; break;
            case ENV_DOWN: vol = 0; inc = 0; break;
            case ENV_UP: vol = 31; inc = 0; break;
            }
            for (int i = 0; i < 32; i++) {
                env_waves[env][block * 32 + i] = MERGE(vol, vol, vol);
                vol += inc;
            }
        }
    interpolate(vol5_u16);
    /* the STe's level (YM_OUTPUT_LEVEL >> 1, uncentred: room for the DMA sound) */
    const uint16_t *in = &vol5_u16[0][0][0];
    int level = 0x7FFF >> 1, max = in[0x7FFF];
    for (int h = 0; h < 32 * 32 * 32; h++)
        vol5[h] = (int16_t)(in[h] * level / max);
    tables_built = true;
}

int ym_level(int a, int b, int c)
{
    if (!tables_built) build_tables();
    return vol5[MERGE(c & 31, b & 31, a & 31)];
}

void ym_init(Ym2149 *y, uint32_t rate)
{
    if (!tables_built)
        build_tables();
    memset(y, 0, sizeof *y);
    y->rate = rate;
    for (int i = 0; i < 14; i++)
        ym_write(y, i, 0);
    ym_write(y, 7, 0xFF);
    y->rnd = 1;
}

void ym_write(Ym2149 *y, int reg, uint8_t data)
{
    if (reg < 0 || reg > 15)
        return;
    y->reg[reg] = data;
    switch (reg) {
    case 0: case 1: case 2: case 3: case 4: case 5: {
        int c = reg / 2;
        y->reg[c * 2 + 1] &= 0x0F;
        y->tone_per[c] = (uint16_t)((y->reg[c * 2 + 1] & 0x0F) << 8 | y->reg[c * 2]);
        break;
    }
    case 6:
        y->reg[6] = data & 0x1F;
        y->noise_per = data & 0x1F;
        break;
    case 7:
        y->reg[7] = data & 0x3F;
        for (int c = 0; c < 3; c++) {
            y->mixer_t[c] = (data >> c & 1) ? 0xFFFF : 0;
            y->mixer_n[c] = (data >> (c + 3) & 1) ? 0xFFFF : 0;
        }
        break;
    case 8: case 9: case 10: {
        int sh = 5 * (reg - 8);
        uint16_t m = (uint16_t)(0x1F << sh);
        y->reg[reg] = data & 0x1F;
        if (data & 0x10) {
            y->env_mask |= m;
            y->vol3 &= (uint16_t)~m;
        } else {
            y->env_mask &= (uint16_t)~m;
            y->vol3 = (uint16_t)((y->vol3 & ~m) | VOL4TO5[data & 15] << sh);
        }
        break;
    }
    case 11: case 12:
        y->env_per = (uint16_t)(y->reg[12] << 8 | y->reg[11]);
        break;
    case 13:
        y->reg[13] = data & 0x0F;
        y->env_pos = 0;             /* writing the shape restarts the envelope and starts a new phase */
        y->env_count = 0;
        y->env_shape = data & 0x0F;
        break;
    }
}

static uint32_t rnd(Ym2149 *y)
{
    if (y->rnd & 1) {               /* 17-stage LFSR, taps 17 and 14 */
        y->rnd = y->rnd >> 1 ^ 0x12000;
        return 0xFFFF;
    }
    y->rnd >>= 1;
    return 0;
}

void ym_run(Ym2149 *y, uint32_t n)
{
    int pos = y->wpos;
    for (uint32_t i = 0; i < n; i++) {
        y->freq_div2 ^= 1;
        if (y->freq_div2 == 0)
            y->noise_count++;
        if (y->noise_count >= y->noise_per) {
            y->noise_count = 0;
            y->noise_val = (uint16_t)rnd(y);
        }
        for (int c = 0; c < 3; c++)
            if (++y->tone_count[c] >= y->tone_per[c]) {
                y->tone_count[c] = 0;
                y->tone_val[c] ^= SQUARE_UP;
            }
        if (++y->env_count >= y->env_per) {
            y->env_count = 0;
            if (++y->env_pos >= 3 * 32)
                y->env_pos -= 2 * 32;
        }
        uint16_t env3 = env_waves[y->env_shape][y->env_pos] & y->env_mask;
        uint16_t tone3 = 0;
        for (int c = 0; c < 3; c++) {
            uint32_t bt = (y->tone_val[c] | y->mixer_t[c]) & (y->noise_val | y->mixer_n[c]);
            tone3 |= (uint16_t)((bt & 0x1F) << (5 * c));
        }
        tone3 &= (uint16_t)((env3 | y->vol3) & ~y->mute);
        int32_t x0 = vol5[tone3];
        /* PWM alias filter (David Savinkoff): rising edges through, falling edges smoothed */
        if (x0 >= y->lpf_y0)
            y->lpf_y0 = x0;
        else
            y->lpf_y0 = (3 * (x0 + y->lpf_x1) + (y->lpf_y0 << 1)) >> 3;
        y->lpf_x1 = x0;
        y->ring[pos] = (int16_t)y->lpf_y0;
        pos = (pos + 1) & (YM_RING - 1);
    }
    y->wpos = pos;
}

/* weighted average of the 250 kHz samples each output sample covers (Hatari, after MAME) */
int ym_pull(Ym2149 *y, int16_t *out, int max)
{
    uint32_t interval = (uint32_t)((YM_COUNTER * 0x10000ull) / y->rate);
    int margin = (int)ceil((double)YM_COUNTER / y->rate) + 2, n = 0;
    while (n < max && ((y->wpos - y->rpos) & (YM_RING - 1)) >= margin) {
        int64_t total = 0;
        if (y->pos_fract) {
            total += (int64_t)y->ring[y->rpos] * (0x10000 - y->pos_fract);
            y->rpos = (y->rpos + 1) & (YM_RING - 1);
            y->pos_fract -= 0x10000;
        }
        y->pos_fract += interval;
        while (y->pos_fract & 0xFFFF0000u) {
            total += (int64_t)y->ring[y->rpos] * 0x10000;
            y->rpos = (y->rpos + 1) & (YM_RING - 1);
            y->pos_fract -= 0x10000;
        }
        if (y->pos_fract)
            total += (int64_t)y->ring[y->rpos] * y->pos_fract;
        out[n++] = (int16_t)(total / interval);
    }
    return n;
}

void ym_set_mute(Ym2149 *y, int c, int m)
{
    uint16_t bits = (uint16_t)(0x1F << (5 * c));
    y->mute = (uint16_t)(m ? y->mute | bits : y->mute & ~bits);
}

int ym_env_level(const Ym2149 *y) { return env_waves[y->env_shape][y->env_pos] & 0x1F; }
int ym_tone_out(const Ym2149 *y, int c) { return y->tone_val[c] != 0; }
