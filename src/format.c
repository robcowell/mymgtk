#include "format.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ice.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

#define SONGHDR 0x44A          /* tag + state + song list + length + repeat */
#define INSTBLOCK 0x828        /* tag + 32 instruments + digiparams */

static char warning[160];
const char *mym_load_warning(void) { return warning; }

/* ---------------------------------------------------------------- buffers */
void buf_free(Buf *b)
{
    free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}

static void put(Buf *b, const void *p, size_t n)
{
    if (b->len + n > b->cap) {
        b->cap = (b->len + n) * 2 + 4096;
        b->data = realloc(b->data, b->cap);
    }
    if (p)
        memcpy(b->data + b->len, p, n);
    else
        memset(b->data + b->len, 0, n);
    b->len += n;
}

static void put32(Buf *b, uint32_t v)
{
    uint8_t q[4] = {v >> 24, v >> 16, v >> 8, v};
    put(b, q, 4);
}

static void set32(Buf *b, size_t at, uint32_t v)
{
    b->data[at] = v >> 24;
    b->data[at + 1] = v >> 16;
    b->data[at + 2] = v >> 8;
    b->data[at + 3] = v;
}

bool mym_write_file(const char *path, const Buf *b)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    bool ok = fwrite(b->data, 1, b->len, f) == b->len;
    return fclose(f) == 0 && ok;
}

/* ---------------------------------------------------------------- the song */
/* the RLE stream (formats.md 1.3): each row's byte 7 counts the empty rows after it; flat into memory */
static void unpack_patterns(MymSong *s, const uint8_t *p, const uint8_t *end)
{
    uint8_t *out = &s->patterns[0][0][0], *outend = out + sizeof s->patterns;
    memset(s->patterns, 0, sizeof s->patterns);
    while (p + 8 <= end && out + 8 <= outend) {
        memcpy(out, p, 7);
        out[7] = 0;
        out += 8 + 8 * (size_t)p[7];
        p += 8;
    }
}

static void load_songblock(MymSong *s, const uint8_t *p, const uint8_t *end)
{
    memcpy(s->tag, p, 8);
    memcpy(s->state, p + 8, 64);
    memcpy(s->songlist, p + 0x48, 1024);
    s->length = p[0x448];
    s->repeat = p[0x449];
    s->state[ST_EDITROW] = 0;
    unpack_patterns(s, p + SONGHDR, end);
}

const char *mym_load_mys(MymSong *s, const uint8_t *d, size_t len)
{
    warning[0] = 0;
    if (len < SONGHDR || memcmp(d, "MYM0TRAK", 8))
        return "it isn't a maxYMiser song (.MYS): no MYM0TRAK at its start";
    load_songblock(s, d, d + len);
    return NULL;
}

/* ---------------------------------------------------------------- the voices */
static const int8_t M0_SAMPLE[16] = {-128, -127, -126, -124, -123, -121, -118, -114,
                                     -108, -99, -86, -67, -40, 7, 82, 127};    /* the editor's table at $37e82 */

/* v: the 8 sample pointers (an INST tag 0x20 after them); seqend: the tag after the sequences; digi: the
 * DIGI tag; the INST and DIGI tags say each part's version (formats.md 3, 6.4) */
static const char *load_voices_as(MymSong *s, const uint8_t *base, size_t len, size_t v, size_t seqend, size_t digi,
                                  bool inst_m1, bool digi_m1);

static const char *load_voices(MymSong *s, const uint8_t *base, size_t len, size_t v, size_t seqend, size_t digi)
{
    const uint8_t *p = base + v;
    return load_voices_as(s, base, len, v, seqend, digi, p[0x22] == 'M' && p[0x23] == '1',
                          base[digi + 2] == 'M' && base[digi + 3] == '1');
}

/* inst_m1: 128-byte sequences (else the old 64-byte ones); digi_m1: 8-bit samples by length (else 4-bit, each
 * ended by a negative byte) */
static const char *load_voices_as(MymSong *s, const uint8_t *base, size_t len, size_t v, size_t seqend, size_t digi,
                                  bool inst_m1, bool digi_m1)
{
    const uint8_t *p = base + v;
    /* (the editor's loader leaves the sample buffers and their Starts as they are: each sample, and the byte
     * after it, is copied in at its Start; docs/re/samples.md 10) */
    uint32_t start[MYM_SAMPLES];
    memcpy(start, s->samplestart, sizeof start);
    int8_t *keep = malloc(MYM_DIGIMEM);
    memcpy(keep, s->digimem, MYM_DIGIMEM);
    mym_clear_voices(s);
    memcpy(s->digimem, keep, MYM_DIGIMEM);
    free(keep);
    memcpy(s->samplestart, start, sizeof start);
    memcpy(s->insttag, "MYM1INST", 8);
    memcpy(s->inst, p + 0x28, sizeof s->inst);
    memcpy(s->digiparams, p + INSTBLOCK, sizeof s->digiparams);
    size_t at = v + 0x848;
    if (inst_m1) {
        size_t n = seqend - at;
        if (n > sizeof s->seq)
            n = sizeof s->seq;
        memcpy(s->seq, base + at, n);
    } else {
        /* MYM0: 64-byte sequences (31 words, length, repeat), widened to 128 as the editor does */
        for (int k = 0; k < MYM_SEQUENCES && at + 64 <= seqend; k++, at += 64) {
            memset(s->seq[k], 0, MYM_SEQBYTES);
            memcpy(s->seq[k], base + at, 62);
            s->seq[k][126] = base[at + 62];
            s->seq[k][127] = base[at + 63];
        }
    }
    int truncated = 0;
    if (digi_m1) {
        for (int i = 0; i < MYM_SAMPLES; i++) {
            uint32_t n = be16(s->digiparams[i]);
            if (n > MYM_SAMPLE_MAX) {
                n = MYM_SAMPLE_MAX;
                s->digiparams[i][0] = n >> 8;
                s->digiparams[i][1] = n & 0xFF;
            }
            if (!n)
                continue;
            size_t from = v + 4 * (size_t)i + be32(p + 4 * i);   /* the replayer's way: follow the pointer */
            /* the sample and the byte after it (the editor reads that back too) */
            if (from < len)
                memcpy(mym_sample(s, i), base + from, from + n + 1 <= len ? n + 1 : len - from);
            if (from + n > len)
                truncated++;
        }
    } else {
        /* MYM0: 4-bit samples one after another, each ended by a negative byte */
        size_t q = digi + 8;
        for (int i = 0; i < MYM_SAMPLES; i++) {
            size_t start = q;
            while (q < len && !(base[q] & 0x80) && q - start < MYM_SAMPLE_MAX)
                q++;
            uint32_t n = (uint32_t)(q - start);
            while (q < len && !(base[q] & 0x80))
                q++;
            q++;                                  /* the end byte */
            s->digiparams[i][0] = n >> 8;
            s->digiparams[i][1] = n & 0xFF;
            for (uint32_t k = 0; k < n; k++)
                mym_sample(s, i)[k] = M0_SAMPLE[base[start + k] & 15];
        }
    }
    if (truncated)
        snprintf(warning, sizeof warning, "%d sample%s cut short (the file ends early): the missing part is silent",
                 truncated, truncated == 1 ? " is" : "s are");
    return NULL;
}

static long find(const uint8_t *d, size_t len, size_t from, const char *tag)
{
    size_t n = strlen(tag);
    for (size_t i = from & ~(size_t)1; i + n <= len; i += 2)        /* the tags are word-aligned */
        if (!memcmp(d + i, tag, n))
            return (long)i;
    return -1;
}

static long find2(const uint8_t *d, size_t len, size_t from, const char *a, const char *b)
{
    long x = find(d, len, from, a), y = find(d, len, from, b);
    return x < 0 ? y : y < 0 ? x : (x < y ? x : y);
}

const char *mym_load_myv(MymSong *s, const uint8_t *d, size_t len)
{
    warning[0] = 0;
    if (len < 0x848 || memcmp(d + 0x20, "MYM", 3) || memcmp(d + 0x24, "INST", 4))
        return "it isn't a maxYMiser voice set (.MYV): no MYM1INST";
    long digi = find2(d, len, 0x848, "MYM1DIGI", "MYM0DIGI");
    if (digi < 0)
        return "no MYM1DIGI block";
    return load_voices(s, d, len, 0, (size_t)digi, (size_t)digi);
}

static void copy_tag(const uint8_t *d, size_t len, const char *tag, char *out, size_t outlen)
{
    for (size_t i = 0; i + 4 < len && i < 0x400; i++)
        if (!memcmp(d + i, tag, 4)) {
            size_t k = 0;
            for (const uint8_t *p = d + i + 4; k + 1 < outlen && p < d + len && *p; p++)
                out[k++] = (char)*p;
            out[k] = 0;
            return;
        }
}

/* ---------------------------------------------------------------- maxYMiser's first versions' SNDHs
 * maxYMiser 2004-2006 (and a few later saves) wrote no INST/TRAK tags (and often no DIGI tag), so 1.67 can't
 * load them. Their layout is the same as 1.67's (formats.md 6.1), and the replayer in the file finds its data
 * the same way: its init takes a self-relative pointer to the track data (lea p(pc),a0 [adda.l #n,a0]
 * adda.l (a0),a0 [addq.l #8,a0: past the tag space, which the oldest have not]); the voice data follows that
 * pointer (8 sample pointers, 32 instruments, digiparams, sequences). What differs is read off the data: the
 * sequence size (64 bytes, 31 steps, in the first versions; 128 later): the one every sequence is plausible in
 * and the instruments' sequence numbers fit; the samples: 8-bit with lengths if each pointer is the last plus
 * its length and 1, else the old 4-bit ones. (Checked on the 121 such tunes in sndh.atari.org's archive.) */
static int seq_size_fits(const uint8_t *d, size_t s0, size_t span, int size, int maxref)
{
    if (!span || span % (size_t)size) return 0;
    size_t n = span / (size_t)size;
    if ((int)n <= maxref) return 0;
    for (size_t q = 0; q < n; q++) {
        const uint8_t *r = d + s0 + q * (size_t)size;
        int l = r[size - 2], rp = r[size - 1];
        if (l < 1 || l > size / 2 - 1 || rp >= l) return 0;
    }
    return 1;
}

static const char *load_untagged(MymSong *s, const uint8_t *d, size_t len)
{
    if (len < 0x100 || d[0] != 0x60 || d[1] != 0x00)
        return "its replayer doesn't start as maxYMiser's do";
    size_t init = 2 + (size_t)(int16_t)be16(d + 2), tp = 0, gap = 0;
    for (size_t o = init; o + 12 < len && o < init + 48; o += 2) {
        if (d[o] != 0x41 || d[o + 1] != 0xFA) continue;          /* lea d16(pc),a0 */
        size_t q = o + 2 + (size_t)(int16_t)be16(d + o + 2), k = o + 4;
        if (d[k] == 0xD1 && d[k + 1] == 0xFC) { q += (size_t)(int32_t)be32(d + k + 2); k += 6; }   /* adda.l #n,a0 */
        if (d[k] == 0xD1 && d[k + 1] == 0xD0) {                   /* adda.l (a0),a0 */
            tp = q;
            gap = d[k + 2] == 0x50 && d[k + 3] == 0x88 ? 8 : 0;    /* addq.l #8,a0 */
            break;
        }
    }
    if (!tp || tp + 0x900 > len)
        return "its replayer's pointer to the song wasn't found";
    size_t trak = tp + (size_t)(int32_t)be32(d + tp) + gap - 8, v = tp + 4;   /* (trak: where the tag would be) */
    size_t ptr[MYM_SAMPLES];
    for (int i = 0; i < MYM_SAMPLES; i++)
        ptr[i] = v + 4 * (size_t)i + (size_t)(int32_t)be32(d + v + 4 * (size_t)i);
    size_t digi = ptr[0] - 8, s0 = v + 0x848;
    if (trak <= s0 || trak + 0x44A > len || digi < trak + 0x44A || ptr[0] > len)
        return "its data isn't where its replayer says";
    int maxref = 0;
    for (int k = 0; k < MYM_INSTRUMENTS; k++)
        for (int q = 0; q < SEQ_KINDS; q++)
            if (d[v + 0x28 + 64 * (size_t)k + IN_SEQ + (size_t)q] > maxref) maxref = d[v + 0x28 + 64 * (size_t)k + IN_SEQ + (size_t)q];
    bool seq128 = seq_size_fits(d, s0, trak - s0, 128, maxref);
    if (!seq128 && !seq_size_fits(d, s0, trak - s0, 64, maxref))
        return "its sequences aren't laid out as maxYMiser's";
    bool digi8 = true;
    for (int i = 0; i + 1 < MYM_SAMPLES; i++)
        if (ptr[i + 1] - ptr[i] != (size_t)be16(d + v + 0x828 + 4 * (size_t)i) + 1) digi8 = false;
    const char *err = load_voices_as(s, d, len, v, trak, digi, seq128, digi8);
    if (err)
        return err;
    if (!seq128)                                     /* (seven sequences then: no PWM sequence, as the .MYI loader) */
        for (int k = 0; k < MYM_INSTRUMENTS; k++) s->inst[k][IN_SEQ + SEQ_PWM] = 0;
    load_songblock(s, d + trak, d + digi);
    copy_tag(d, len, "TITL", s->title, sizeof s->title);
    copy_tag(d, len, "COMM", s->artist, sizeof s->artist);
    copy_tag(d, len, "YEAR", s->year, sizeof s->year);
    snprintf(warning, sizeof warning, "imported from an early maxYMiser's SNDH (maxYMiser 1.67 can't load it)");
    return NULL;
}

const char *mym_load_sndh(MymSong *s, const uint8_t *d, size_t len)
{
    warning[0] = 0;
    if (len < 16 || memcmp(d + 12, "SNDH", 4))
        return "it isn't an SNDH file";
    /* the editor's own test (formats.md 6.4): CONV names maxYMiser */
    int conv = 0;
    for (size_t i = 0; i + 4 < len && i < 0x400; i++)
        if (!memcmp(d + i, "CONV", 4)) {
            conv = !memcmp(d + i + 4, "maxYMiser", 9) || !memcmp(d + i + 4, "Maxymiser", 9);
            break;
        }
    if (!conv)
        return "it wasn't saved by maxYMiser (its CONV tag names another program, or a hand-built SNDH)";
    long inst = find2(d, len, 16, "MYM1INST", "MYM0INST");
    long trak = inst >= 0 ? find(d, len, (size_t)inst, "MYM0TRAK") : -1;
    long digi = trak >= 0 ? find2(d, len, (size_t)trak, "MYM1DIGI", "MYM0DIGI") : -1;
    if (inst < 0 || trak < 0 || digi < 0)
        return load_untagged(s, d, len);
    const char *err = load_voices(s, d, len, (size_t)inst - 0x20, (size_t)trak, (size_t)digi);
    if (err)
        return err;
    load_songblock(s, d + trak, d + digi);
    copy_tag(d, len, "TITL", s->title, sizeof s->title);
    copy_tag(d, len, "COMM", s->artist, sizeof s->artist);
    copy_tag(d, len, "YEAR", s->year, sizeof s->year);
    return NULL;
}

const char *mym_load_file(MymSong *s, const char *path)
{
    warning[0] = 0;
    FILE *f = fopen(path, "rb");
    if (!f)
        return "it couldn't be opened";
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 16 * 1024 * 1024) {
        fclose(f);
        return "it's empty, or too big to be a maxYMiser file";
    }
    uint8_t *d = malloc((size_t)n);
    size_t got = fread(d, 1, (size_t)n, f);
    fclose(f);
    if (got >= 4 && !memcmp(d, "ICE!", 4)) {
        size_t raw;
        uint8_t *u = ice_depack(d, got, &raw);
        free(d);
        if (!u)
            return "it's ICE-packed, but the packed data is damaged";
        d = u;
        got = raw;
    }
    const char *err;
    if (got >= 16 && !memcmp(d + 12, "SNDH", 4))
        err = mym_load_sndh(s, d, got);
    else if (got >= 8 && !memcmp(d, "MYM0TRAK", 8))
        err = mym_load_mys(s, d, got);
    else
        err = mym_load_myv(s, d, got);
    free(d);
    return err;
}

/* ---------------------------------------------------------------- saving */
/* formats.md 1.3: row 0 of each pattern always, later rows only if not empty; byte 7 counts the empty rows
 * after a row */
void mym_pack_patterns(const MymSong *s, Buf *out)
{
    int n = mym_pattern_used_max(s);
    for (int p = 0; p <= n; p++) {
        size_t last = out->len;
        put(out, s->patterns[p][0], 8);
        int run = 0;
        for (int r = 1; r < MYM_ROWS; r++) {
            const uint8_t *row = s->patterns[p][r];
            bool empty = true;
            for (int k = 0; k < 8; k++)
                if (row[k])
                    empty = false;
            if (empty) {
                run++;
                continue;
            }
            out->data[last + 7] = (uint8_t)run;
            last = out->len;
            put(out, row, 8);
            run = 0;
        }
        out->data[last + 7] = (uint8_t)run;
    }
}

static void song_block(const MymSong *s, Buf *out)
{
    put(out, s->tag, 8);
    uint8_t st[64];
    memcpy(st, s->state, 64);
    st[0x1A] = st[0x1B] = st[0x1E] = st[0x25] = 0;    /* recording, pattern play, sequence edit position, mutes */
    put(out, st, 64);
    put(out, s->songlist, 1024);
    put(out, &s->length, 1);
    put(out, &s->repeat, 1);
}

void mym_save_mys(const MymSong *s, Buf *out)
{
    song_block(s, out);
    mym_pack_patterns(s, out);
}

static bool is_seq_effect(uint8_t t) { return t && strchr("LAVMNFI", t) != NULL; }

/* formats.md 3.4: the sequences instruments name, and those effects in the song's patterns name (not 8xx) */
int mym_used_sequences(const MymSong *s)
{
    bool used[256] = {0};
    used[0] = true;
    bool scanned[256] = {0};
    int pats[256 * 3 + 3], np = 0;
    for (int e = 0; e < s->length; e++)
        for (int t = 0; t < 3; t++)
            if (s->songlist[e][t] < MYM_REAL_PATTERNS)
                pats[np++] = s->songlist[e][t];
    for (int t = 0; t < 3; t++)
        pats[np++] = s->state[ST_CURPATT + t];
    for (int i = 0; i < np; i++) {
        int p = pats[i];
        if (scanned[p])
            continue;
        scanned[p] = true;
        for (int r = 0; r < MYM_ROWS; r++) {
            const uint8_t *row = s->patterns[p][r];
            if (is_seq_effect(row[ROW_FX1]))
                used[row[ROW_FX1V]] = true;
            if (is_seq_effect(row[ROW_FX2]))
                used[row[ROW_FX2V]] = true;
        }
    }
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        for (int k = 0; k < SEQ_KINDS; k++)
            used[s->inst[i][IN_SEQ + k]] = true;
    for (int i = 255; i >= 0; i--)
        if (used[i])
            return i + 1;
    return 1;
}

static uint32_t sample_len(const MymSong *s, int i) { return mym_sample_len(s, i); }

static void put_samples(const MymSong *s, Buf *out)
{
    for (int i = 0; i < MYM_SAMPLES; i++)       /* each, and the byte after it in its buffer (formats.md 3) */
        put(out, mym_sample_c(s, i), sample_len(s, i) + 1);
}

/* the 8 sample pointers, each from its own address: first, then + len + 1 - 4 */
static void put_pointers(const MymSong *s, Buf *out, uint32_t first)
{
    uint32_t p = first;
    for (int i = 0; i < MYM_SAMPLES; i++) {
        put32(out, p);
        p += sample_len(s, i) + 1 - 4;
    }
}

void mym_save_myv_n(const MymSong *s, Buf *out, int nseq)
{
    put_pointers(s, out, 0x28 + INSTBLOCK + (uint32_t)nseq * 128);
    put(out, s->insttag, 8);
    put(out, s->inst, sizeof s->inst);
    put(out, s->digiparams, sizeof s->digiparams);
    put(out, s->seq, (size_t)nseq * 128);
    put(out, "MYM1DIGI", 8);
    put_samples(s, out);
}

void mym_save_myv(const MymSong *s, Buf *out) { mym_save_myv_n(s, out, mym_used_sequences(s)); }

/* formats.md 6.2: the header tags inside the code block */
static void tag_text(uint8_t *at, const char *text, size_t room)
{
    memset(at, 0, room);
    for (size_t i = 0; i + 1 < room && text[i]; i++)
        at[i] = (uint8_t)text[i];
}

void mym_save_sndh_n(const MymSong *s, const uint8_t *code, size_t codelen, bool trailer, unsigned seconds,
                     int nseq, Buf *out)
{
    size_t start = out->len;
    put(out, code, codelen);
    uint8_t *h = out->data + start;
    if (codelen > 0xBA && !memcmp(h + 0x0C, "SNDHCOMM", 8)) {
        tag_text(h + 0x14, s->artist, 27);
        tag_text(h + 0x34, s->title, 27);
        if (!memcmp(h + 0x98, "YEAR", 4) && s->year[0])
            tag_text(h + 0x9C, s->year, 5);
        if (!memcmp(h + 0xA7, "TC", 2)) {
            char tc[8];
            snprintf(tc, sizeof tc, "%d", s->state[ST_TCHZ]);
            memset(h + 0xA9, 0, 4);
            memcpy(h + 0xA9, tc, strlen(tc));
        }
        if (!memcmp(h + 0xAE, "TIME", 4)) {
            h[0xB2] = (uint8_t)(seconds >> 8);
            h[0xB3] = (uint8_t)seconds;
        }
    }
    set32(out, start + codelen - 4, 8);                          /* voicedatapoint */
    Buf pat = {0};
    mym_pack_patterns(s, &pat);
    uint32_t trak = (uint32_t)nseq * 128 + 0x84C;
    put32(out, trak);                                             /* trakerdatapoint */
    put_pointers(s, out, trak + (uint32_t)pat.len + 0x44E);
    put(out, s->insttag, 8);
    put(out, s->inst, sizeof s->inst);
    put(out, s->digiparams, sizeof s->digiparams);
    put(out, s->seq, (size_t)nseq * 128);
    song_block(s, out);
    put(out, pat.data, pat.len);
    buf_free(&pat);
    put(out, "MYM1DIGI", 8);
    put_samples(s, out);
    if (trailer)
        put(out, "Ey up Grazey!!", 14);
}

void mym_save_sndh(const MymSong *s, const uint8_t *code, size_t codelen, bool trailer, unsigned seconds, Buf *out)
{
    mym_save_sndh_n(s, code, codelen, trailer, seconds, mym_used_sequences(s), out);
}

/* ---------------------------------------------------------------- instruments */
void mym_save_myi(const MymSong *s, int inst, Buf *out)
{
    const uint8_t *in = s->inst[(inst - 1) & 31];
    put(out, "MYM3.MYI", 8);
    put(out, in, 48);
    for (int k = 0; k < SEQ_KINDS; k++)
        put(out, s->seq[in[IN_SEQ + k]], 128);
    int d = in[IN_DIGI];
    if (d >= 1 && d <= MYM_SAMPLES) {
        put(out, mym_sample_c(s, d - 1), sample_len(s, d - 1));
        put(out, NULL, 1);
    }
}

/* the first sequence slot nothing uses (sub_3781c, with the 3.4 usage table) */
static int free_sequence(const MymSong *s, const bool *taken)
{
    bool used[256] = {0};
    used[0] = true;
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        for (int k = 0; k < SEQ_KINDS; k++)
            used[s->inst[i][IN_SEQ + k]] = true;
    for (int p = 0; p < MYM_REAL_PATTERNS; p++)
        for (int r = 0; r < MYM_ROWS; r++) {
            const uint8_t *row = s->patterns[p][r];
            if (is_seq_effect(row[ROW_FX1])) used[row[ROW_FX1V]] = true;
            if (is_seq_effect(row[ROW_FX2])) used[row[ROW_FX2V]] = true;
        }
    for (int i = 1; i < 256; i++)
        if (!used[i] && !taken[i])
            return i;
    return -1;
}

const char *mym_load_myi(MymSong *s, int inst, const uint8_t *d, size_t len)
{
    warning[0] = 0;
    if (len < 8 + 48 || memcmp(d, "MYM", 3) || memcmp(d + 4, ".MYI", 4) || d[3] < '0' || d[3] > '3')
        return "it isn't a maxYMiser instrument (.MYI)";
    int version = d[3] - '0';
    int nseq = version == 3 ? 8 : 7, seqsize = version >= 2 ? 128 : 64;
    size_t need = 8 + 48 + (size_t)nseq * seqsize;
    if (len < need)
        return "the instrument file is cut short";
    uint8_t *in = s->inst[(inst - 1) & 31];
    memcpy(in, d + 8, 48);
    memset(in + 48, 0, 16);
    bool taken[256] = {0};
    for (int k = 0; k < nseq; k++) {
        const uint8_t *q = d + 56 + (size_t)k * seqsize;
        uint8_t seq[MYM_SEQBYTES] = {0};
        if (seqsize == 128)
            memcpy(seq, q, 128);
        else {
            memcpy(seq, q, 62);
            seq[126] = q[62];
            seq[127] = q[63];
        }
        bool empty = seq[126] == 1 && seq[127] == 0;
        for (int w = 0; w < 126 && empty; w++)
            if (seq[w])
                empty = false;
        if (empty)
            continue;                                /* an unused sequence: the field stays 0 */
        int slot = free_sequence(s, taken);
        if (slot < 0)
            return "there's no free sequence slot for its sequences";
        taken[slot] = true;
        memcpy(s->seq[slot], seq, MYM_SEQBYTES);
        in[IN_SEQ + k] = (uint8_t)slot;
    }
    size_t rest = len - need;
    if (in[IN_DIGI] && rest) {
        int slot = -1;
        for (int i = 0; i < MYM_SAMPLES && slot < 0; i++)
            if (!sample_len(s, i))
                slot = i;
        if (slot < 0) {
            in[IN_DIGI] = 0;
            snprintf(warning, sizeof warning, "its sample wasn't loaded: all 8 sample slots are in use");
        } else {
            uint32_t n = version == 0 ? 0 : (uint32_t)(rest - 1);
            if (version == 0) {                       /* 4-bit, ended by a negative byte */
                while (n < rest && !(d[need + n] & 0x80)) n++;
            }
            if (n > MYM_SAMPLE_MAX)
                n = MYM_SAMPLE_MAX;
            mym_sample_clear(s, slot);
            for (uint32_t k = 0; k < n; k++)
                mym_sample(s, slot)[k] = version == 0 ? M0_SAMPLE[d[need + k] & 15] : (int8_t)d[need + k];
            mym_set_sample_len(s, slot, n);
            in[IN_DIGI] = (uint8_t)(slot + 1);
        }
    } else
        in[IN_DIGI] = 0;
    return NULL;
}

/* ---------------------------------------------------------------- MYM.CNF */
static const int CNF_CHAN[5] = {0x28, 0x29, 0x2A, 0x2B, 0x33}, CNF_INST[5] = {0x20, 0x21, 0x22, 0x23, 0x32};

void mym_cnf_capture(MymCnf *c, const MymSong *s)
{
    c->scroll = s->state[ST_SCROLL];
    memcpy(c->colours, s->state + 0x12, 7);
    for (int i = 0; i < 5; i++) {
        c->midichan[i] = s->state[CNF_CHAN[i]];
        c->midiinst[i] = s->state[CNF_INST[i]];
    }
    c->midienables = s->state[0x1F];
    c->latency = s->state[0x39];
}

void mym_cnf_apply(const MymCnf *c, MymSong *s)
{
    s->state[ST_SCROLL] = c->scroll;
    memcpy(s->state + 0x12, c->colours, 7);
    for (int i = 0; i < 5; i++) {
        s->state[CNF_CHAN[i]] = c->midichan[i];
        s->state[CNF_INST[i]] = c->midiinst[i];
    }
    s->state[0x1F] = c->midienables;
    s->state[0x39] = c->latency;
}

/* the order sub_34612 writes them in */
void mym_cnf_pack(const MymCnf *c, uint8_t o[MYM_CNF_SIZE])
{
    o[0] = c->scroll;
    memcpy(o + 1, c->colours, 7);
    memcpy(o + 8, c->showcpu, 2);
    o[10] = c->reload;
    o[11] = c->speaker;
    o[12] = c->vbfreq;
    memcpy(o + 13, c->year, 4);
    memcpy(o + 17, c->midichan, 4);
    o[21] = c->midichan[4];
    memcpy(o + 22, c->midiinst, 4);
    o[26] = c->midiinst[4];
    o[27] = c->midienables;
    o[28] = c->latency;
}

bool mym_cnf_unpack(MymCnf *c, const uint8_t *i, size_t len)
{
    if (len < MYM_CNF_SIZE)
        return false;
    c->scroll = i[0];
    memcpy(c->colours, i + 1, 7);
    memcpy(c->showcpu, i + 8, 2);
    c->reload = i[10];
    c->speaker = i[11];
    c->vbfreq = i[12];
    memcpy(c->year, i + 13, 4);
    memcpy(c->midichan, i + 17, 4);
    c->midichan[4] = i[21];
    memcpy(c->midiinst, i + 22, 4);
    c->midiinst[4] = i[26];
    c->midienables = i[27];
    c->latency = i[28];
    return true;
}
