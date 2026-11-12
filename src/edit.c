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

void mym_sample_gain(MymSong *s, int i, int steps)
{
    if (i < 0 || i >= MYM_SAMPLES || !s->sample[i]) return;
    double g = pow(10.0, 1.5 * steps / 20.0);
    for (uint32_t k = 0; k < s->samplelen[i]; k++) {
        double v = s->sample[i][k] * g;
        s->sample[i][k] = (int8_t)(v > 127 ? 127 : v < -128 ? -128 : lround(v));
    }
}

void mym_sample_sign(MymSong *s, int i)
{
    if (i < 0 || i >= MYM_SAMPLES || !s->sample[i]) return;
    for (uint32_t k = 0; k < s->samplelen[i]; k++)
        s->sample[i][k] = (int8_t)((uint8_t)s->sample[i][k] ^ 0x80);
}
