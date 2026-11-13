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
    if (instruments)
        mym_clear_voices(s);
    if (song)
        mym_clear_song(s);          /* (the title and artist go too, as in maxYMiser; the year stays) */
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

/* mymgtk's own: near-silence (within +-2 of 0) cut from both ends; the rest moved to the Start, the bytes after it
 * zeroed. Returns the new length. */
uint32_t mym_sample_trim(MymSong *s, int i)
{
    uint32_t n;
    int8_t *p = smp(s, i, &n);
    uint32_t a = 0, b = n;
    while (a < b && p[a] >= -2 && p[a] <= 2) a++;
    while (b > a && p[b - 1] >= -2 && p[b - 1] <= 2) b--;
    memmove(p, p + a, b - a);
    memset(p + (b - a), 0, n - (b - a));
    mym_set_sample_len(s, i, b - a);
    return b - a;
}

void mym_sample_reverse(MymSong *s, int i)
{
    uint32_t n;
    int8_t *p = smp(s, i, &n);
    for (uint32_t a = 0, b = n; a + 1 < b; a++, b--) {
        int8_t t = p[a];
        p[a] = p[b - 1];
        p[b - 1] = t;
    }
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

/* ---------------------------------------------------------------- what's used (docs/re/squish-seqgen.md) */
void mym_patterns_used(const MymSong *s, bool used[256])
{
    memset(used, 0, 256);
    int tracks = s->state[ST_DMAMODE] ? 4 : 3;
    int entries = ((s->length - 1) & 0xFF) + 1;          /* (length 0: all 256) */
    for (int e = 0; e < entries; e++)
        for (int t = 0; t < tracks; t++)
            if (s->songlist[e][t] < MYM_REAL_PATTERNS)
                used[s->songlist[e][t]] = true;
    for (int t = 0; t < tracks; t++)
        used[s->state[ST_CURPATT + t]] = true;
}

static bool seq_effect(uint8_t type)
{
    return type && strchr("LAVMNFI", type) != NULL;
}

static void mark_pattern_seqs(const MymSong *s, int p, bool used[256])
{
    for (int r = 0; r < MYM_ROWS; r++) {
        const uint8_t *row = s->patterns[p & 0xFF][r];
        if (seq_effect(row[ROW_FX1])) used[row[ROW_FX1V]] = true;
        if (seq_effect(row[ROW_FX2])) used[row[ROW_FX2V]] = true;
    }
}

void mym_sequences_used(const MymSong *s, bool used[256])
{
    memset(used, 0, 256);
    used[0] = true;
    for (int e = 0; e < s->length; e++)                  /* (length 0: none) */
        for (int t = 0; t < MYM_YM_TRACKS; t++)
            if (s->songlist[e][t] < MYM_REAL_PATTERNS)
                mark_pattern_seqs(s, s->songlist[e][t], used);
    for (int t = 0; t < MYM_YM_TRACKS; t++)
        mark_pattern_seqs(s, s->state[ST_CURPATT + t], used);
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        for (int k = 0; k < SEQ_KINDS; k++)
            used[s->inst[i][IN_SEQ + k]] = true;
}

int mym_first_unused_pattern(const MymSong *s)
{
    bool used[256];
    mym_patterns_used(s, used);
    for (int p = 0; p < MYM_REAL_PATTERNS; p++)
        if (!used[p]) return p;
    return -1;
}

int mym_first_unused_sequence(const MymSong *s)
{
    bool used[256];
    mym_sequences_used(s, used);
    for (int q = 1; q < MYM_SEQUENCES; q++)
        if (!used[q]) return q;
    return -1;
}

static int last_used_pattern(const bool used[256])
{
    for (int p = MYM_REAL_PATTERNS - 1; p >= 0; p--)
        if (used[p]) return p;
    return -1;
}

/* ---------------------------------------------------------------- squish (Zap/Pack) */
/* sub_376c4: pattern from moves to to (from left empty), every reference with it: the song list's four columns
 * (the whole list when the length is 0, where maxYMiser runs on through 64 KB) and the current patterns */
static void move_pattern(MymSong *s, int to, int from)
{
    memcpy(s->patterns[to], s->patterns[from], sizeof s->patterns[0]);
    memset(s->patterns[from], 0, sizeof s->patterns[0]);
    int entries = s->length ? s->length : MYM_SONGLEN;
    for (int e = 0; e < entries; e++)
        for (int t = 0; t < MYM_TRACKS; t++)
            if (s->songlist[e][t] == from) s->songlist[e][t] = (uint8_t)to;
    for (int t = 0; t < MYM_TRACKS; t++)
        if (s->state[ST_CURPATT + t] == from) s->state[ST_CURPATT + t] = (uint8_t)to;
}

static bool zero_from(const uint8_t *p, size_t from, size_t n)
{
    for (size_t i = from; i < n; i++)
        if (p[i]) return false;
    return true;
}

void mym_squish_patterns(MymSong *s)
{
    bool used[256];
    mym_patterns_used(s, used);
    int n = last_used_pattern(used);
    if (n < 0) return;
    /* presets: an empty pattern becomes $FF, one with just a note off at row 0 $FE */
    for (int p = 0; p <= n; p++) {
        if (!used[p]) continue;
        const uint8_t *b = &s->patterns[p][0][0];
        uint32_t first4 = (uint32_t)(b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
        int preset = first4 == 0 ? MYM_PAT_EMPTY : first4 == 0x01000000 ? MYM_PAT_NOTEOFF : -1;
        if (preset >= 0 && zero_from(b, 4, MYM_ROWS * MYM_ROWBYTES))
            move_pattern(s, preset, p);
    }
    /* duplicates: each set of identical patterns becomes its lowest */
    mym_patterns_used(s, used);
    n = last_used_pattern(used);
    if (n < 0) return;
    int lowest = 0;
    while (!used[lowest]) lowest++;
    for (int hi = n; hi != lowest;) {
        for (int lo = 0; lo < hi; lo++)
            if (used[lo] && !memcmp(s->patterns[lo], s->patterns[hi], sizeof s->patterns[0]))
                move_pattern(s, lo, hi);
        do hi--; while (hi > lowest && !used[hi]);
    }
    /* close the gaps: the highest into the lowest hole, again and again (not in order) */
    for (;;) {
        mym_patterns_used(s, used);
        int last = last_used_pattern(used), hole = -1;
        for (int p = 0; p < MYM_REAL_PATTERNS && hole < 0; p++)
            if (!used[p]) hole = p;
        if (last < 0 || hole < 0 || last < hole) break;
        move_pattern(s, hole, last);
    }
    memcpy(s->state + ST_CURPATT, s->songlist[s->state[ST_SONGPOS]], 4);
}

static void rewrite_seq_refs(MymSong *s, int p, int from, int to)
{
    for (int r = 0; r < MYM_ROWS; r++) {
        uint8_t *row = s->patterns[p & 0xFF][r];
        if (seq_effect(row[ROW_FX1]) && row[ROW_FX1V] == from) row[ROW_FX1V] = (uint8_t)to;
        if (seq_effect(row[ROW_FX2]) && row[ROW_FX2V] == from) row[ROW_FX2V] = (uint8_t)to;
    }
}

/* sub_3744c: sequence from moves to to (from left as an empty one), with its references: the instruments'
 * fields but not the PWM one, and the L A V M N F I effects (not 8): maxYMiser's own omissions, kept */
static void move_sequence(MymSong *s, int to, int from)
{
    memcpy(s->seq[to], s->seq[from], MYM_SEQBYTES);
    memset(s->seq[from], 0, MYM_SEQBYTES);
    s->seq[from][126] = 1;
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        for (int k = 0; k < SEQ_PWM; k++)
            if (s->inst[i][IN_SEQ + k] == from) s->inst[i][IN_SEQ + k] = (uint8_t)to;
    for (int e = 0; e < s->length; e++)
        for (int t = 0; t < MYM_YM_TRACKS; t++)
            rewrite_seq_refs(s, s->songlist[e][t], from, to);
    for (int t = 0; t < MYM_YM_TRACKS; t++)
        rewrite_seq_refs(s, s->state[ST_CURPATT + t], from, to);
}

void mym_squish_sequences(MymSong *s)
{
    bool used[256];
    mym_sequences_used(s, used);
    int hi = 255;
    while (hi > 0 && !used[hi]) hi--;
    while (hi != 0) {                            /* duplicates (sequence 0, the empty one, takes part) */
        for (int lo = 0; lo < hi; lo++)
            if (used[lo] && !memcmp(s->seq[lo], s->seq[hi], MYM_SEQBYTES))
                move_sequence(s, lo, hi);
        do hi--; while (hi > 0 && !used[hi]);
    }
    for (int stuck = -1;;) {
        mym_sequences_used(s, used);
        int last = 255, hole = -1;
        while (last > 0 && !used[last]) last--;
        for (int q = 1; q < MYM_SEQUENCES && hole < 0; q++)
            if (!used[q]) hole = q;
        /* (an instrument's PWM field isn't rewritten but counts as a use, so its sequence can stay the last used
         * however often it moves: maxYMiser's loop never ends then (sub_373d0 $3742e); here it stops) */
        if (hole < 0 || last < hole || last == stuck) break;
        move_sequence(s, hole, last);
        stuck = last;
    }
    s->state[0x1E] = 0;                           /* (the sequence editor's step) */
}

/* ---------------------------------------------------------------- the sequence generator and Morph (S.E.Ext.) */
static uint16_t lerp16(uint16_t a, uint16_t b, int i, int n)
{
    int32_t d = (int16_t)(uint16_t)(b - a);
    return (uint16_t)(a + d * i / n);
}

bool mym_seq_generate(MymSong *s, int q, uint16_t min, uint16_t max, int osc, bool modify, bool down)
{
    int len = s->seq[q][126];
    uint16_t a = down ? max : min, b = down ? min : max;
    int at = 0;
#define OUT(v) do { uint16_t v_ = (v); mym_seq_setword(s, q, at, modify ? (uint16_t)(v_ + mym_seq_word(s, q, at)) : v_); at++; } while (0)
    if (osc == 0) {                                /* a ramp, A to B */
        int n = len - 1;
        if (n <= 0) return false;                  /* (maxYMiser divides by zero here) */
        for (int i = 0; i <= n; i++) OUT(lerp16(a, b, i, n));
        return true;
    }
    int rem = len, k = osc;                        /* triangles: each rises from A toward B, then falls */
    bool wrote = false;
    for (;;) {
        int seg = rem / k;
        if (seg < 2) break;
        int h1 = (seg + 1) >> 1, h2 = seg - h1;
        for (int i = 0; i < h1; i++) OUT(lerp16(a, b, i, h1));
        for (int i = 0; i < h2; i++) OUT(lerp16(b, a, i, h2));
        wrote = true;
        if (--k == 0) break;
        rem -= seg;
    }
#undef OUT
    return wrote;
}

int mym_seq_morph(MymSong *s, int c, int d)
{
    if (c == d) return 0;
    int lo = c < d ? c : d, hi = c < d ? d : c;   /* (maxYMiser compares them signed: it runs away across $80) */
    int len = s->seq[lo][126];
    if (len != s->seq[hi][126]) return 0;          /* (lengths must match) */
    int n = hi - lo;
    if (n < 2) return 0;                           /* (side by side: maxYMiser divides by zero) */
    int cur = lo, made = 0;
    for (;;) {
        int next = cur + 1;
        for (int w = 0; w < MYM_SEQSTEPS; w++) {
            uint16_t a = mym_seq_word(s, cur, w), b = mym_seq_word(s, hi, w);
            mym_seq_setword(s, next, w, (uint16_t)(a + (int16_t)(uint16_t)(b - a) / n));
        }
        s->seq[next][126] = (uint8_t)len;          /* (its repeat stays as it was) */
        made++;
        if (--n == 1) break;
        cur = next;
    }
    return made;
}

/* ---------------------------------------------------------------- pattern editing, as maxYMiser's keys do it
 * (docs/re/keys.md 3, 4). Tracks here are maxYMiser's five: 0-2 the YM tracks, 3 and 4 the DMA track's two
 * channels (bytes 0-2 and 3-5 of its rows). The column mask (state +A) has bit 7 for row byte 0 ... bit 0 for
 * byte 7; a DMA channel uses bits 7, 6, 5 for its note, sample and volume. */
static uint8_t *row_of(MymSong *s, const uint8_t pats[4], int t, int r)
{
    return mym_row(s, pats[t < 3 ? t : 3], r) + (t == 4 ? 3 : 0);
}

static int row_bytes(int t) { return t < 3 ? MYM_ROWBYTES : 3; }

void mym_clip_read(MymSong *s, const uint8_t pats[4], int t, int first, int n, uint8_t (*buf)[MYM_ROWBYTES])
{
    for (int r = 0; r < n; r++) {
        memset(buf[r], 0, MYM_ROWBYTES);
        memcpy(buf[r], row_of(s, pats, t, first + r), (size_t)row_bytes(t));
    }
}

void mym_clip_clear(MymSong *s, const uint8_t pats[4], int t, int first, int n, uint8_t mask)
{
    for (int r = 0; r < n; r++) {
        uint8_t *d = row_of(s, pats, t, first + r);
        for (int i = 0; i < row_bytes(t); i++)
            if (mask & (0x80 >> i)) d[i] = 0;
    }
}

/* one row by the paste mode (state +9): 0 overwrite, 1 overlay (a note brings its whole row; otherwise only
 * what's there), 2 underlay (a row with a note is kept; otherwise only gaps are filled) */
static void paste_row(uint8_t *d, const uint8_t *src, int nb, uint8_t mask, int mode)
{
    bool note = mask & 0x80;
    for (int i = 0; i < nb; i++) {
        if (!(mask & (0x80 >> i))) continue;
        if (mode == 1) {
            if ((note && src[0]) || src[i]) d[i] = src[i];
        } else if (mode == 2) {
            if (note && d[0]) return;
            if (!d[i]) d[i] = src[i];
        } else
            d[i] = src[i];
    }
}

void mym_clip_paste(MymSong *s, const uint8_t pats[4], int t, int first, int n, const uint8_t (*buf)[MYM_ROWBYTES],
                    uint8_t mask, int mode)
{
    for (int r = 0; r < n && first + r < MYM_ROWS; r++)
        paste_row(row_of(s, pats, t, first + r), buf[r], row_bytes(t), mask, mode);
}

/* Insert (a blank row at row, the rest down) or Backspace (row-1 removed, the rest up) on one track: a YM
 * track's whole rows, a DMA channel's three bytes; t = 5: the DMA track's whole rows */
void mym_rows_shift(MymSong *s, int pattern, int t, int row, bool insert)
{
    int off = t == 4 ? 3 : 0, nb = t == 3 || t == 4 ? 3 : MYM_ROWBYTES;     /* (t 0-2, 5: whole rows) */
    uint8_t (*p)[MYM_ROWBYTES] = s->patterns[pattern & 0xFF];
    if (insert) {
        for (int r = MYM_ROWS - 1; r > row; r--) memcpy(p[r] + off, p[r - 1] + off, (size_t)nb);
        memset(p[row] + off, 0, (size_t)nb);
    } else if (row > 0) {
        for (int r = row - 1; r < MYM_ROWS - 1; r++) memcpy(p[r] + off, p[r + 1] + off, (size_t)nb);
        memset(p[MYM_ROWS - 1] + off, 0, (size_t)nb);
    }
}

/* sub_22d6a: semitones (or octaves) on the tracks in mask (5-way), rows first..last of the patterns pats.
 * inst: the instrument (YM) or sample+1 (DMA) a note must play with, by the last number seen (rows without one
 * keep it; it carries from track to track), or -1 for all. Notes leaving C-0..G-9 wrap by nine octaves. */
int mym_transpose_tracks(MymSong *s, const uint8_t pats[4], int mask, int first, int last, int inst_ym, int inst_dma,
                         bool all, int d)
{
    if (last < first) return 0;            /* (maxYMiser runs on for 256 rows here) */
    int changed = 0, seen = 0, tracks = s->state[ST_DMAMODE] ? 5 : 3;
    for (int t = 0; t < tracks; t++) {
        if (!(mask & (1 << t))) continue;
        int inst = t < 3 ? inst_ym : inst_dma;
        for (int r = first; r <= last; r++) {
            uint8_t *row = row_of(s, pats, t, r);
            if (!all) {
                if (row[1]) seen = row[1];
                if (seen != inst) continue;
            }
            if (row[0] < MYM_NOTE_C0) continue;
            int n = row[0] + d;
            if (n > MYM_NOTE_MAX) n -= 108;
            else if (n < MYM_NOTE_C0) n += 108;
            row[0] = (uint8_t)n;
            changed++;
        }
    }
    return changed;
}

/* the Transpose panel's Song row (L_22e6a): each song entry's tracks whose pattern hasn't come up before */
int mym_transpose_song(MymSong *s, int keep, int inst_ym, int inst_dma, bool all, int d)
{
    bool seen[256] = {0};
    int n = 0;
    for (int e = 0; e < (s->length ? s->length : 256); e++) {
        int mask = 0;
        for (int t = 0; t < 4; t++) {
            int p = s->songlist[e][t];
            if (seen[p] || p >= MYM_REAL_PATTERNS) continue;
            seen[p] = true;
            mask |= t < 3 ? 1 << t : 0x18;
        }
        n += mym_transpose_tracks(s, s->songlist[e], mask & keep, 0, MYM_ROWS - 1, inst_ym, inst_dma, all, d);
    }
    return n;
}
