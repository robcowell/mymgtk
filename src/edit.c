#include "edit.h"

#include <math.h>
#include <string.h>

/* calls fn on each YM row the range covers (DMA rows are left alone: their bytes mean other things) */
typedef int (*RowFn)(uint8_t *row, int inst, int arg);

static int each_row(MymSong *s, const MymRange *r, RowFn fn, int arg)
{
    int n = 0;
    bool seen[256] = {0};
    if (r->scope == SCOPE_SONG) {
        for (int e = 0; e < (s->length ? s->length : 256); e++)
            for (int t = 0; t < MYM_YM_TRACKS; t++) {
                int p = s->songlist[e][t];
                if (p >= MYM_REAL_PATTERNS || seen[p])
                    continue;
                seen[p] = true;
                for (int row = 0; row < MYM_ROWS; row++)
                    n += fn(mym_row(s, p, row), r->inst, arg);
            }
        return n;
    }
    if (r->pattern >= MYM_REAL_PATTERNS || r->track >= MYM_YM_TRACKS)
        return 0;
    int a = 0, b = MYM_ROWS - 1;
    if (r->scope == SCOPE_BLOCK) {
        a = r->row0 < r->row1 ? r->row0 : r->row1;
        b = r->row0 < r->row1 ? r->row1 : r->row0;
    }
    if (r->scope == SCOPE_PATTERN) {
        /* the pattern in every track that shows it is the same pattern: once */
        for (int row = 0; row < MYM_ROWS; row++)
            n += fn(mym_row(s, r->pattern, row), r->inst, arg);
        return n;
    }
    for (int row = a; row <= b; row++)
        n += fn(mym_row(s, r->pattern, row), r->inst, arg);
    return n;
}

/* the instrument a note plays with: notes without an instrument number keep the last one; maxYMiser's
 * transpose matches the row's own number (rows without one belong to every instrument only for "all") */
static bool matches(const uint8_t *row, int inst) { return !inst || row[ROW_INST] == inst; }

static int transpose_row(uint8_t *row, int inst, int semis)
{
    int n = row[ROW_NOTE];
    if (n < MYM_NOTE_C0 || !matches(row, inst))
        return 0;
    n += semis;
    if (n < MYM_NOTE_C0 || n > MYM_NOTE_MAX)
        return 0;                         /* (out of range: left as it was) */
    row[ROW_NOTE] = (uint8_t)n;
    return 1;
}

static int volume_row(uint8_t *row, int inst, int steps)
{
    if (!row[ROW_VOL] || !matches(row, inst))
        return 0;
    int att = row[ROW_VOL] & 0x0F;        /* ($10 is attenuation 0) */
    att -= steps;
    if (att < 0) att = 0;
    if (att > 15) att = 15;
    row[ROW_VOL] = att ? (uint8_t)att : MYM_VOL_ZERO;
    return 1;
}

int mym_transpose(MymSong *s, const MymRange *r, int semitones) { return each_row(s, r, transpose_row, semitones); }
int mym_volume(MymSong *s, const MymRange *r, int steps) { return each_row(s, r, volume_row, steps); }

void mym_zap(MymSong *s, bool song, bool instruments)
{
    if (song) {
        char title[27], artist[27], year[5];
        memcpy(title, s->title, sizeof title);
        memcpy(artist, s->artist, sizeof artist);
        memcpy(year, s->year, sizeof year);
        mym_clear_song(s);
        memcpy(s->title, title, sizeof title);
        memcpy(s->artist, artist, sizeof artist);
        memcpy(s->year, year, sizeof year);
    }
    if (instruments)
        mym_clear_voices(s);
}

static int remap_row(uint8_t *row, int unused, int fromto)
{
    (void)unused;
    int from = fromto >> 8, to = fromto & 0xFF;
    if (row[ROW_INST] != from)
        return 0;
    row[ROW_INST] = (uint8_t)to;
    return 1;
}

int mym_remap(MymSong *s, const MymRange *r, int from, int to)
{
    MymRange all = *r;
    all.inst = 0;
    return each_row(s, &all, remap_row, from << 8 | to);
}

void mym_copy_instrument(MymSong *s, int from, int to)
{
    if (from >= 1 && from <= 32 && to >= 1 && to <= 32 && from != to)
        memcpy(mym_inst(s, to), mym_inst(s, from), MYM_INSTBYTES);
}

void mym_expand(MymSong *s, int pattern)
{
    if (pattern >= MYM_REAL_PATTERNS) return;
    uint8_t (*rows)[MYM_ROWBYTES] = s->patterns[pattern];
    for (int r = MYM_ROWS / 2 - 1; r >= 0; r--) {
        memcpy(rows[2 * r], rows[r], MYM_ROWBYTES);
        memset(rows[2 * r + 1], 0, MYM_ROWBYTES);
    }
}

void mym_shrink(MymSong *s, int pattern)
{
    if (pattern >= MYM_REAL_PATTERNS) return;
    uint8_t (*rows)[MYM_ROWBYTES] = s->patterns[pattern];
    for (int r = 0; r < MYM_ROWS / 2; r++)
        memcpy(rows[r], rows[2 * r], MYM_ROWBYTES);
    memset(rows[MYM_ROWS / 2], 0, (size_t)(MYM_ROWS / 2) * MYM_ROWBYTES);
}

/* ---------------------------------------------------------------- the sample editor (docs/re/samples.md)
 * Each works on the length-word bytes from the sample's Start, in its buffer, as maxYMiser does. */
static int8_t *smp(MymSong *s, int i, uint32_t *len)
{
    *len = mym_sample_len(s, i);
    return mym_sample(s, i);
}

/* Amplify / attenuate: one click is one pass through a table: x or / sqrt(2) (3 dB; the manual says 1.5),
 * rounded half up, amplifying clipped (samples.md 3) */
void mym_sample_amplify(MymSong *s, int i, bool louder)
{
    uint32_t n;
    int8_t *p = smp(s, i, &n);
    int8_t table[256];
    for (int u = 0; u < 256; u++) {
        int v = u < 128 ? u : u - 256;
        double x = floor(louder ? v * M_SQRT2 + 0.5 : v / M_SQRT2 + 0.5);
        table[u] = (int8_t)(x > 127 ? 127 : x < -128 ? -128 : x);
    }
    for (uint32_t k = 0; k < n; k++)
        p[k] = table[(uint8_t)p[k]];
}

void mym_sample_sign(MymSong *s, int i)
{
    uint32_t n;
    int8_t *p = smp(s, i, &n);
    for (uint32_t k = 0; k < n; k++)
        p[k] = (int8_t)((uint8_t)p[k] ^ 0x80);
}

/* The replayer's 8-bit -> YM volume table (third_party/.../replay.s/digi_vol.s, by unsigned byte) */
static const uint8_t DIGI_VOL[256] = {
    13, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
    14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
    14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    0, 1, 2, 3, 3, 4, 5, 5, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9, 9, 10, 10,
    10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 12, 12,
    12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13
};

/* YMise: each byte through the YM's 16 levels and back, to the largest value of its level (samples.md 5) */
void mym_sample_ymise(MymSong *s, int i)
{
    int8_t level[16];
    for (int l = 0; l < 16; l++) {
        level[l] = -128;
        for (int v = -128; v < 128; v++)
            if (DIGI_VOL[(uint8_t)v] == l)
                level[l] = (int8_t)v;
    }
    uint32_t n;
    int8_t *p = smp(s, i, &n);
    for (uint32_t k = 0; k < n; k++)
        p[k] = level[DIGI_VOL[(uint8_t)p[k]]];
}

/* the four tuning routines' phases: each keeps its own for the whole session, as maxYMiser's do */
static uint16_t phase[4];
void mym_tune_reset(void) { memset(phase, 0, sizeof phase); }

/* a byte before the sample (tuning down can read one): for sample 0 at Start 0 that's the DIGI tag's last
 * letter, as in the editor's memory */
static int8_t before(MymSong *s, const int8_t *at)
{
    return at >= s->digimem ? *at : 'I';
}

void mym_sample_tune(MymSong *s, int i, MymTune t)
{
    uint32_t n;
    int8_t *p = smp(s, i, &n);
    if (!n)
        return;
    switch (t) {
    case TUNE_OCT_UP: {                            /* decimate (samples.md 6) */
        uint32_t m = n >> 1;
        if (!m) return;
        for (uint32_t k = 0; k < m; k++) p[k] = p[2 * k];
        mym_set_sample_len(s, i, m);
        return;
    }
    case TUNE_OCT_DOWN: {                          /* double, interpolating (samples.md 7) */
        if (n > 0x3FFF) return;
        for (uint32_t k = n; k-- > 0;) p[2 * k] = p[2 * k + 1] = p[k];
        for (uint32_t k = 1; k < 2 * n; k += 2) {
            int a = p[k - 1], b = p[k + 1];        /* (the last one reads the byte after the new end) */
            p[k] = (int8_t)(a + ((b - a) >> 1));
        }
        mym_set_sample_len(s, i, 2 * n);
        return;
    }
    case TUNE_SEMI_UP: case TUNE_FINE_UP: {        /* drop bytes on a phase (samples.md 8) */
        uint16_t step = t == TUNE_SEMI_UP ? 0xF1A2 : 0xFE29;
        uint16_t *ph = &phase[t == TUNE_SEMI_UP ? 0 : 1];
        int8_t *src = p, *dst = p;
        uint32_t left = n;
        for (;;) {
            int8_t b = *src++;
            if (--left == 0) break;
            uint32_t sum = (uint32_t)*ph + step;
            *ph = (uint16_t)sum;
            if (sum > 0xFFFF) *dst++ = b;
        }
        mym_set_sample_len(s, i, (uint32_t)(dst - p));
        return;
    }
    case TUNE_SEMI_DOWN: case TUNE_FINE_DOWN: {    /* duplicate bytes on a phase */
        uint32_t mul = t == TUNE_SEMI_DOWN ? 0x879D : 0x80EE;
        uint16_t step = t == TUNE_SEMI_DOWN ? 0x0F39 : 0x01DB;
        uint16_t *ph = &phase[t == TUNE_SEMI_DOWN ? 2 : 3];
        uint32_t m = (n * mul) >> 15;
        if (m >= 0x8000) return;
        mym_set_sample_len(s, i, m);
        int8_t *src = p + n, *dst = p + m;
        while (dst != p) {
            src--;
            int8_t b = before(s, src);
            *--dst = b;
            uint32_t sum = (uint32_t)*ph + step;
            *ph = (uint16_t)sum;
            if (sum > 0xFFFF && dst != p) *--dst = b;
        }
        return;
    }
    }
}
