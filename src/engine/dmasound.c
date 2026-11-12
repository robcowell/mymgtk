/* Ported from Hatari 2.4.1 src/dmaSnd.c and the DC filter of src/sound.c (GPL-2.0-or-later); see dmasound.h. */
#include "dmasound.h"

#include <math.h>
#include <string.h>

static const int RATES[4] = {6258, 12517, 25033, 50066};

/* LMC1992 gains (*65536), 2 dB steps */
static const uint16_t MASTER_T[64] = {
    7, 8, 10, 13, 16, 21, 26, 33, 41, 52, 66, 83, 104, 131, 165, 207, 261, 328, 414, 521,
    655, 825, 1039, 1308, 1646, 2072, 2609, 3285, 4135, 5206, 6554, 8250, 10387, 13076, 16462, 20724, 26090,
    32846, 41350, 52057, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535,
    65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535,
};
static const uint16_t LR_T[32] = {
    655, 825, 1039, 1308, 1646, 2072, 2609, 3285, 4135, 5206, 6554, 8250, 10387, 13076, 16462, 20724,
    26090, 32846, 41350, 52057, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535,
    65535, 65535,
};
static const int TONE_T[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 12, 12, 12};

static void set_tone(DmaSound *d)
{
    const DmaShelf *t = &d->treb_t[TONE_T[d->treble & 15]], *b = &d->bass_t[TONE_T[d->bass & 15]];
    d->coef[0] = t->a1 + b->a1;
    d->coef[1] = t->a1 * b->a1;
    d->coef[2] = t->b0 * b->b0;
    d->coef[3] = t->b0 * b->b1 + t->b1 * b->b0;
    d->coef[4] = t->b1 * b->b1;
}

static void set_gains(DmaSound *d)
{
    d->gain_l = (float)((d->left * (uint32_t)d->master) * (2.0 / (65536.0 * 65536.0)));
    d->gain_r = (float)((d->right * (uint32_t)d->master) * (2.0 / (65536.0 * 65536.0)));
}

static DmaShelf bass_shelf(float g, float fc, float fs)
{
    DmaShelf s;
    float t = tanf((float)M_PI * fc / fs);
    s.a1 = g < 1.0f ? (t - g) / (t + g) : (t - 1.0f) / (t + 1.0f);
    s.b0 = (1.0f + s.a1) * (g - 1.0f) / 2.0f + 1.0f;
    s.b1 = (1.0f + s.a1) * (g - 1.0f) / 2.0f + s.a1;
    return s;
}

static DmaShelf treble_shelf(float g, float fc, float fs)
{
    DmaShelf s;
    float t = tanf((float)M_PI * fc / fs);
    s.a1 = g < 1.0f ? (g * t - 1.0f) / (g * t + 1.0f) : (t - 1.0f) / (t + 1.0f);
    s.b0 = 1.0f + (1.0f - s.a1) * (g - 1.0f) / 2.0f;
    s.b1 = s.a1 + (s.a1 - 1.0f) * (g - 1.0f) / 2.0f;
    return s;
}

void dma_init(DmaSound *d, uint32_t rate)
{
    memset(d, 0, sizeof *d);
    d->rate = rate;
    /* the LMC1992 as TOS 1.62 sets it: 0 dB, flat, the YM mixed in */
    d->master = MASTER_T[0x28];
    d->left = d->right = LR_T[0x14];
    d->mixing = 1;
    d->bass = d->treble = 6;
    float fc_bt = 118.2763f, fc_tt = 8438.756f, fs = (float)rate, db_adj = 2.0f, db;
    if (fs < 8000.0f || fs > 96000.0f) fs = 44100.0f;
    if (fc_tt > 0.5f * 0.8f * fs) {
        fc_tt = 0.5f * 0.8f * fs;
        db_adj = 2.0f * 0.5f * 0.8f * fs / fc_tt;
    }
    int n;
    for (db = db_adj * (LMC_TONE_STEPS - 1) / 2, n = LMC_TONE_STEPS; n--; db -= db_adj)
        d->treb_t[n] = treble_shelf(powf(10.0f, db / 20.0f), fc_tt, fs);
    for (db = 12.0f, n = LMC_TONE_STEPS; n--; db -= 2.0f)
        d->bass_t[n] = bass_shelf(powf(10.0f, db / 20.0f), fc_bt, fs);
    set_tone(d);
    set_gains(d);
}

/* ---------------------------------------------------------------- frames and the FIFO */
static void start_frame(DmaSound *d)
{
    d->fstart = (uint32_t)(d->io[0x03] << 16 | d->io[0x05] << 8 | (d->io[0x07] & ~1));
    d->fend = (uint32_t)(d->io[0x0F] << 16 | d->io[0x11] << 8 | (d->io[0x13] & ~1));
    d->fcount = d->fstart;
    if (d->fstart == d->fend && !(d->ctrl & 2))
        d->ctrl &= (uint8_t)~1;     /* (an empty frame without loop stops at once) */
}

static void refill(DmaSound *d, const uint8_t *ram, uint32_t size)
{
    if (!(d->ctrl & 1))
        return;
    while (8 - d->fifo_n >= 2) {
        uint32_t a = d->fcount & 0xFFFFFF;
        d->fifo[(d->fifo_pos + d->fifo_n) & 7] = (int8_t)(a < size ? ram[a] : 0);
        d->fifo[(d->fifo_pos + d->fifo_n + 1) & 7] = (int8_t)(a + 1 < size ? ram[a + 1] : 0);
        d->fifo_n += 2;
        d->fcount += 2;
        if (d->fcount == d->fend) {                     /* the end of the frame: loop or stop */
            if (d->ctrl & 2)
                start_frame(d);
            else {
                d->ctrl &= (uint8_t)~1;
                break;
            }
        }
    }
}

static int8_t pull(DmaSound *d, const uint8_t *ram, uint32_t size)
{
    if (d->fifo_n == 0) {
        refill(d, ram, size);
        if (d->fifo_n == 0)
            return 0;
    }
    int8_t s = d->fifo[d->fifo_pos];
    d->fifo_pos = (d->fifo_pos + 1) & 7;
    d->fifo_n--;
    return s;
}

static int16_t lowpass(int16_t f[2], int on, int16_t in)
{
    int16_t out = on ? (int16_t)(f[0] + (f[1] << 1) + in) : (int16_t)(f[1] << 2);
    f[0] = f[1];
    f[1] = in;
    return out;                     /* gain 4 */
}

/* ---------------------------------------------------------------- the microwire */
static void lmc_command(DmaSound *d)
{
    uint16_t cmd = 0;
    int len = 0, i;
    for (i = 15; i >= 0; i--)
        if (d->mw_mask & (1 << i)) {
            do {
                cmd = (uint16_t)(cmd << 1);
                len++;
                if (d->mw_data & (1 << i)) cmd |= 1;
                i--;
            } while (i >= 0 && (d->mw_mask & (1 << i)));
            if (len >= 11 && ((cmd >> (len - 2)) & 3) == 2)
                break;
            if (i < 0)
                return;
            cmd = 0;
            len = 0;
        }
    if (len < 11 || ((cmd >> (len - 2)) & 3) != 2)
        return;
    switch ((cmd >> 6) & 7) {
    case 0: d->mixing = cmd & 3; break;
    case 1: d->bass = cmd & 15; set_tone(d); break;
    case 2: d->treble = cmd & 15; set_tone(d); break;
    case 3: d->master = MASTER_T[cmd & 0x3F]; set_gains(d); break;
    case 4: d->right = LR_T[cmd & 0x1F]; set_gains(d); break;
    case 5: d->left = LR_T[cmd & 0x1F]; set_gains(d); break;
    }
}

static int mw_steps(const DmaSound *d, uint64_t cycle)
{
    uint64_t k = cycle > d->mw_start ? (cycle - d->mw_start) / 8 : 0;   /* one bit every 8 CPU cycles */
    return k > 16 ? 16 : (int)k;
}

void dma_advance(DmaSound *d, uint64_t cycle)
{
    if (d->mw_busy && mw_steps(d, cycle) >= 16) {
        d->mw_busy = 0;
        d->mw_done = 1;
        lmc_command(d);
    }
}

/* ---------------------------------------------------------------- registers */
void dma_write(DmaSound *d, uint32_t addr, uint8_t v, uint64_t cycle)
{
    int r = addr & 0x3F;
    dma_advance(d, cycle);
    switch (r) {
    case 0x01: {
        uint8_t old = d->ctrl;
        d->ctrl = v & 3;
        if (!(old & 1) && (d->ctrl & 1)) {
            d->init_sample = 1;
            d->frac = 0;
            start_frame(d);
        }
        break;
    }
    case 0x03: case 0x09: case 0x0F: d->io[r] = v & 0x3F; break;
    case 0x07: case 0x13: d->io[r] = v & 0xFE; break;
    case 0x05: case 0x0B: case 0x0D: case 0x11: d->io[r] = v; break;
    case 0x21: {
        uint8_t m = v & 0x8F;
        if ((d->mode & 0x80) && !(m & 0x80) && (d->fifo_pos & 1)) {     /* to stereo: keep L/R on even/odd */
            d->fifo_pos = (d->fifo_pos + 1) & 7;
            if (d->fifo_n > 0) d->fifo_n--;
        }
        d->mode = m;
        break;
    }
    case 0x22: d->io[r] = v; break;
    case 0x23:
        d->io[r] = v;
        if (!d->mw_busy) {                              /* a write while sending is lost */
            d->mw_data = (uint16_t)(d->io[0x22] << 8 | v);
            d->mw_busy = 1;
            d->mw_done = 0;
            d->mw_start = cycle;
        }
        break;
    case 0x24: d->io[r] = v; break;
    case 0x25:
        d->io[r] = v;
        if (!d->mw_busy) d->mw_mask = (uint16_t)(d->io[0x24] << 8 | v);
        break;
    default: break;
    }
}

uint8_t dma_read(DmaSound *d, uint32_t addr, uint64_t cycle)
{
    int r = addr & 0x3F;
    dma_advance(d, cycle);
    uint16_t data = (uint16_t)(d->io[0x22] << 8 | d->io[0x23]), mask = (uint16_t)(d->io[0x24] << 8 | d->io[0x25]);
    if (d->mw_busy || d->mw_done) {                     /* the registers shift as the bits go out */
        int k = d->mw_busy ? mw_steps(d, cycle) : 16;
        data = (uint16_t)(k >= 16 ? 0 : d->mw_data << k);
        mask = (uint16_t)(k == 0 || k == 16 ? d->mw_mask : (d->mw_mask << k | d->mw_mask >> (16 - k)));
    }
    uint32_t count = (d->ctrl & 1) ? d->fcount : (uint32_t)(d->io[0x03] << 16 | d->io[0x05] << 8 | (d->io[0x07] & ~1));
    switch (r) {
    case 0x01: return d->ctrl;
    case 0x03: case 0x05: case 0x07: case 0x0F: case 0x11: case 0x13: return d->io[r];
    case 0x09: return (uint8_t)(count >> 16);
    case 0x0B: return (uint8_t)(count >> 8);
    case 0x0D: return (uint8_t)count;
    case 0x21: return d->mode;
    case 0x22: return (uint8_t)(data >> 8);
    case 0x23: return (uint8_t)data;
    case 0x24: return (uint8_t)(mask >> 8);
    case 0x25: return (uint8_t)mask;
    default: return 0;
    }
}

/* ---------------------------------------------------------------- the output stage */
static int32_t hpf(int32_t s[3], int32_t x0)            /* DC filter: x1, y1, y0 */
{
    s[1] += ((x0 - s[0]) << 15) - (s[2] << 6);
    s[2] = s[1] >> 15;
    s[0] = x0;
    return s[2];
}

static float iir(DmaSound *d, float st[2], float gain, float xn)
{
    float a = gain * xn - d->coef[0] * st[0] - d->coef[1] * st[1];
    float yn = d->coef[2] * a + d->coef[3] * st[0] + d->coef[4] * st[1];
    st[1] = st[0];
    st[0] = a;
    return yn;
}

static float clip(float s) { return (s < -32767 ? -32767 : s > 32767 ? 32767 : s) / 32768.0f; }

void dma_mix(DmaSound *d, const uint8_t *ram, uint32_t size, const int16_t *ym, float *out, int n)
{
    int active = (d->ctrl & 1) || d->fifo_n;
    int rate = RATES[d->mode & 3], mono = (d->mode & 0x80) != 0;
    d->lowpass = rate > (int)d->rate;
    uint64_t ratio = ((uint64_t)rate << 32) / d->rate;
    for (int i = 0; i < n; i++) {
        if (active && d->init_sample) {
            int8_t l = pull(d, ram, size), r = mono ? l : pull(d, ram, size);
            d->frame_l = lowpass(d->lp_l, d->lowpass, l);
            d->frame_r = lowpass(d->lp_r, d->lowpass, r);
            d->init_sample = 0;
        }
        /* DMA at 3/4 of the YM, the STe's half-range YM table, the low-pass's gain, and inverted by the LMC1992 */
        int dl = d->mute ? 0 : d->frame_l * -12, dr = d->mute ? 0 : d->frame_r * -12;
        int16_t ml, mr;
        if (d->mixing == 1) { ml = (int16_t)(ym[i] + dl); mr = (int16_t)(ym[i] + (mono && active ? dl : dr)); }
        else { ml = (int16_t)dl; mr = (int16_t)(mono && active ? dl : dr); }
        if (active) {
            d->frac += ratio;
            for (unsigned k = (unsigned)(d->frac >> 32); k > 0; k--) {
                int8_t l = pull(d, ram, size), r = mono ? l : pull(d, ram, size);
                d->frame_l = lowpass(d->lp_l, d->lowpass, l);
                d->frame_r = lowpass(d->lp_r, d->lowpass, r);
            }
            d->frac &= 0xFFFFFFFFu;
        }
        out[2 * i] = clip(iir(d, d->iir_l, d->gain_l, (float)hpf(d->hpf_l, ml)));
        out[2 * i + 1] = clip(iir(d, d->iir_r, d->gain_r, (float)hpf(d->hpf_r, mr)));
        refill(d, ram, size);                           /* (on the STe the DMA tops the FIFO up every line) */
        active = (d->ctrl & 1) || d->fifo_n;
    }
}
