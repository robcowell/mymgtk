/* Pack-Ice v2.31+ depacker (the byte-stream variant), after temisu's 'ancient' IceDecompressor, by way of
 * SuperFly64's tools/unice.py. The stream is read backwards, the output written backwards. */
#include "ice.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *d;
    size_t start, pos;
    unsigned buf, blen;
    int bad;
} Back;

static unsigned byte(Back *r)
{
    if (r->pos <= r->start) {
        r->bad = 1;
        return 0;
    }
    return r->d[--r->pos];
}

static unsigned bits(Back *r, unsigned n)
{
    unsigned v = 0;
    while (n) {
        if (!r->blen) {
            r->buf = byte(r);
            r->blen = 8;
        }
        unsigned m = n < r->blen ? n : r->blen;
        r->blen -= m;
        v = (v << m) | ((r->buf >> r->blen) & ((1u << m) - 1));
        n -= m;
    }
    return v;
}

static size_t available(const Back *r) { return (r->pos - r->start) * 8 + r->blen; }

typedef struct {
    int n;
    unsigned len[6], off[6];
} Vlc;

static Vlc vlc(int n, const unsigned *lens)
{
    Vlc v = {.n = n};
    unsigned acc = 0;
    for (int i = 0; i < n; i++) {
        v.len[i] = lens[i];
        v.off[i] = acc;
        acc += 1u << lens[i];
    }
    return v;
}

static unsigned cascade(Back *r, const Vlc *c)
{
    for (int i = 0; i < c->n; i++) {
        unsigned t = bits(r, c->len[i]);
        if (i == c->n - 1 || t != (1u << c->len[i]) - 1)
            return c->off[i] - (unsigned)i + t;
    }
    r->bad = 1;
    return 0;
}

static unsigned decode(Back *r, const Vlc *c, unsigned base) { return c->off[base] + bits(r, c->len[base]); }

uint8_t *ice_depack(const uint8_t *in, size_t len, size_t *outlen)
{
    if (len < 12 || memcmp(in, "ICE!", 4))
        return NULL;
    size_t packed = (size_t)in[4] << 24 | in[5] << 16 | in[6] << 8 | in[7];
    size_t raw = (size_t)in[8] << 24 | in[9] << 16 | in[10] << 8 | in[11];
    if (packed > len || packed < 12 || raw == 0 || raw > 64 * 1024 * 1024)
        return NULL;
    static const unsigned LITL[] = {1, 2, 2, 3, 8, 15}, CBL[] = {1, 1, 1, 1}, CNTL[] = {0, 0, 1, 2, 10},
                          DBL[] = {1, 1}, DSTL[] = {5, 8, 12};
    Vlc LIT = vlc(6, LITL), CNT_BASE = vlc(4, CBL), CNT = vlc(5, CNTL), DST_BASE = vlc(2, DBL), DST = vlc(3, DSTL);
    Back r = {.d = in, .start = 12, .pos = packed};
    unsigned v = byte(&r), t = v, count = 0;
    while (t & 0xFF) {
        t = (t << 1) & 0xFF;
        count++;
    }
    if (count)
        count--;
    if (count) {                          /* the data bits sit above the lowest set (marker) bit */
        r.buf = v >> (8 - count);
        r.blen = count;
    }
    uint8_t *out = calloc(1, raw);
    size_t o = raw;
    while (!r.bad) {
        if (bits(&r, 1)) {
            unsigned n = cascade(&r, &LIT) + 1;
            for (unsigned i = 0; i < n && !r.bad; i++) {
                if (!o) { r.bad = 1; break; }
                out[--o] = (uint8_t)byte(&r);
            }
        }
        if (o == 0 || r.bad)
            break;
        unsigned cb = cascade(&r, &CNT_BASE);
        unsigned cnt = decode(&r, &CNT, cb) + 2, dist;
        if (cnt == 2) {
            dist = bits(&r, 1) ? bits(&r, 9) + 0x40 : bits(&r, 6);
            dist += cnt - 1;
        } else {
            unsigned db = cascade(&r, &DST_BASE);
            if (db < 2)
                db ^= 1;
            dist = decode(&r, &DST, db);
            dist = dist ? dist + cnt - 1 : 1;
        }
        for (unsigned i = 0; i < cnt; i++) {
            if (o == 0 || o + dist - 1 >= raw) { r.bad = 1; break; }
            out[o - 1] = out[o + dist - 1];
            o--;
        }
    }
    if (r.bad) {
        free(out);
        return NULL;
    }
    /* picture mode (bitplanes interleaved), never used by maxYMiser but part of the format */
    if (available(&r) && bits(&r, 1)) {
        size_t psize = 32000;
        if (available(&r) >= 17 && bits(&r, 1))
            psize = (size_t)bits(&r, 16) * 8 + 8;
        for (size_t i = raw > psize ? raw - psize : 0; i + 8 <= raw; i += 8) {
            unsigned vals[4] = {0};
            for (int j = 0; j < 8; j += 2) {
                unsigned tmp = (unsigned)(out[i + 6 - j] << 8 | out[i + 7 - j]);
                for (int k = 0; k < 16; k++) {
                    vals[k & 3] = ((vals[k & 3] << 1) | (tmp >> 15)) & 0xFFFF;
                    tmp = (tmp << 1) & 0xFFFF;
                }
            }
            for (int j = 0; j < 4; j++) {
                out[i + j * 2] = (uint8_t)(vals[j] >> 8);
                out[i + j * 2 + 1] = (uint8_t)vals[j];
            }
        }
    }
    *outlen = raw;
    return out;
}

/* ---------------------------------------------------------------- packing
 * A line-by-line port of the editor's packer (sub_35b5c and sub_35db8..sub_35eae, docs/re). It scans forward;
 * literal bytes go straight to the output, codes go through a bit buffer that's written a byte at a time; the
 * depacker reads it all backwards. The ST packs in place (output behind the input in one buffer): its "keep 50
 * bytes clear" guard is kept, with the same arithmetic. Two things the ST leaves to chance are fixed here: the
 * bytes past the end of the data (read when counting byte pairs) are 0, and unused hash-list slots end a
 * search. */
typedef struct {
    uint8_t *out;
    size_t o, cap;
    unsigned d6, d7;            /* the bit buffer: bits left, byte so far */
} Packer;

static void out_byte(Packer *p, uint8_t b)
{
    if (p->o >= p->cap) {
        p->cap = p->cap * 2 + 4096;
        p->out = realloc(p->out, p->cap);
    }
    p->out[p->o++] = b;
}

/* sub_35e9a: n bits of v, lowest first, each shifted in at the top of d7 */
static void emit(Packer *p, uint32_t v, int n)
{
    for (int i = 0; i < n; i++) {
        p->d7 = (p->d7 >> 1) | ((v & 1) << 7);
        v >>= 1;
        if (p->d6 == 0) {
            out_byte(p, (uint8_t)p->d7);
            p->d7 = 0;
            p->d6 = 7;
        } else
            p->d6--;
    }
}

/* sub_35db8: the count of literal bytes since the last code */
static const uint16_t LIT_T[7] = {0, 1, 2, 5, 8, 15, 0x10e};
static const uint8_t LIT_B[7][2] = {{1, 1}, {1, 2}, {2, 4}, {2, 6}, {3, 9}, {8, 17}, {15, 32}};

static void emit_literals(Packer *p, uint32_t *d5, size_t *end, size_t a0)
{
    if (*d5 > 0x810d)
        *end = a0;
    int i = 6;
    while (i > 0 && (uint16_t)*d5 < LIT_T[i])
        i--;
    uint32_t v = (uint16_t)(*d5 - LIT_T[i]);
    v |= 0xFFFFFFFFu << LIT_B[i][0];
    *d5 = 0;
    emit(p, v, LIT_B[i][1]);
}

/* sub_35e10: the distance of a match of 3 or more */
static void emit_distance(Packer *p, unsigned d)
{
    static const uint16_t T[3] = {0, 0x20, 0x120}, C[3] = {0x0606, 0x0908, 0x0c0d};
    int i = 2;
    while (i > 0 && d < T[i])
        i--;
    d -= T[i];
    unsigned shift = C[i] >> 8, n = (C[i] & 15) + 1;
    emit(p, (0xFFFFu << shift) | d, (int)n);
}

/* sub_35e48: the distance of a match of 2 */
static void emit_distance2(Packer *p, unsigned d)
{
    if (d > 0x3f)
        emit(p, (d - 0x40) | 0x200, 10);
    else
        emit(p, d, 7);
}

/* sub_35e66: the length */
static void emit_length(Packer *p, unsigned len)
{
    static const uint8_t T[5] = {2, 3, 4, 6, 10}, B[5] = {1, 1, 2, 3, 10};
    int i = 4;
    while (i > 0 && len < T[i])
        i--;
    len -= T[i];
    emit(p, (0xFFFFu << B[i]) | len, B[i] + i);
}

uint8_t *ice_pack(const uint8_t *in, size_t len, size_t *outlen)
{
    enum { PAD = 0x8000 + 0x1600 };
    uint8_t *b = calloc(1, len + PAD);         /* the data, then zeros (sub_35eae reads past the end) */
    memcpy(b, in, len);
    uint16_t *W = calloc(0x10001, sizeof *W);   /* per byte pair: where its list starts (bytes, as on the ST) */
    uint16_t *L = malloc(0x10000 * sizeof *L);   /* the lists of positions in the window */
    Packer P = {.cap = len / 2 + 4096};
    P.out = malloc(P.cap);
    memcpy(P.out, "ICE!", 4);
    memset(P.out + 4, 0, 4);
    P.out[8] = (uint8_t)(len >> 24); P.out[9] = (uint8_t)(len >> 16);
    P.out[10] = (uint8_t)(len >> 8); P.out[11] = (uint8_t)len;
    P.o = 12;
    P.d6 = 7;
    P.d7 = 0;
    size_t end = len, a0 = 0;
    long window = -0x100000;                    /* d_35f1e: its start (nothing yet) */
    uint32_t d5 = 0;                            /* literals since the last code */
    int16_t guard = 0;                          /* d_35f36 (a word; static on the ST: 0 here) */
    emit(&P, 0, 1);

#define PAIR(q) ((unsigned)b[(q)] << 8 | b[(q) + 1])
    /* (the ST checks for 3 bytes left after each step, not before the first) */
    for (int first = 1;; first = 0) {
        if (!first && (long)end - (long)a0 - 3 < 0)
            break;
        /* a run of the same byte (up to $409 on) */
        size_t a4 = a0 + 0x409 < end ? a0 + 0x409 : end;
        size_t a3 = a0 + 1;
        uint8_t d0 = b[a0];
        while (1) {
            uint8_t c = b[a3++];
            if (c != d0 || a3 >= a4)
                break;
        }
        long run = (long)a3 - (long)a0 - 2;
        unsigned best_len = 1, best_len_w = 0, best_dist = 0;
        int use_run = run == 0x409;
        if (!use_run) {
            a3 = a0 + 0x1580 < end ? a0 + 0x1580 : end;
            /* the hash lists: rebuilt every $6a80 bytes, for the $8000 from here */
            if ((long)a0 - window >= 0x6a80) {
                window = (long)a0;
                for (int pass = 0; pass < 2; pass++) {
                    /* sub_35eae: count each pair over $8000 positions, then starts by running sums */
                    memset(W, 0, 0x10001 * sizeof *W);
                    for (size_t q = 0; q < 0x8000; q++)
                        W[PAIR(window + q) + 1] += 2;
                    for (unsigned k = 0; k < 0x10000; k++)
                        W[k + 1] = (uint16_t)(W[k + 1] + W[k]);
                    if (pass == 0) {
                        for (size_t k = 0; k < 0x10000; k++)
                            L[k] = 0x7fff;      /* (unused slots: end a search) */
                        size_t n = end - a0 > 0x8000 ? 0x8000 : end - a0;
                        for (size_t q = 0; q < n; q++) {
                            unsigned pr = PAIR(window + q);
                            L[W[pr] / 2] = (uint16_t)q;
                            W[pr] = (uint16_t)(W[pr] + 2);
                        }
                    }
                }
            }
            /* find this position in its pair's list; the candidates are the ones after it */
            unsigned pr = PAIR(a0);
            size_t li = W[pr] / 2;
            while (li < 0x10000 && (size_t)(window + L[li]) != a0)
                li++;
            li++;
            W[pr] = (uint16_t)(li * 2);
            for (;;) {
                if (li >= 0x10000)
                    break;
                size_t q = (size_t)(window + (int16_t)L[li++]);
                if (a3 <= q)
                    break;
                if (b[q] != b[a0] || b[q + 1] != b[a0 + 1])
                    break;
                /* how long the match is: not past the candidate, nor past a3 */
                size_t a5 = a0, a6 = q;
                while (1) {
                    int eq = b[a5++] == b[a6++];
                    if (!eq || a5 > q || !(a3 > a6))
                        break;
                }
                long L1 = (long)a5 - (long)a0 - 1;
                long D2 = (long)a6 - (long)a5 - L1 + 1;
                if (best_len == 0x409)
                    break;
                if (L1 > 0x409) {
                    D2 += L1 - 0x409;
                    L1 = 0x409;
                }
                if ((long)best_len < L1) {
                    if (L1 <= 2 || D2 <= 0x111f) {
                        best_len = (unsigned)L1;
                        best_len_w = (unsigned)L1;
                        best_dist = (unsigned)D2;
                    }
                }
                if (!(a3 > q + 1))
                    break;
            }
            if (run > 1 && run >= (long)best_len)
                use_run = 1;
        }
        unsigned len_out, dist;
        if (use_run) {
            len_out = (unsigned)run;
            dist = 0;
        } else {
            len_out = best_len_w;
            dist = best_dist;
            if (best_len == 1 || (best_len == 2 && dist > 0x23f)) {
                /* a literal byte */
                out_byte(&P, b[a0++]);
                d5++;
                if (--guard < 0) {
                    long room = (long)(0x974 + a0) - (long)(12 + P.o) - 50;
                    if (room < 0)
                        break;
                    guard = (int16_t)room;
                }
                continue;
            }
        }
        if (len_out == 2) {
            if (dist > 0x23f) {                 /* (never: a run's distance is 0) */
                out_byte(&P, b[a0++]);
                d5++;
                continue;
            }
            emit_literals(&P, &d5, &end, a0);
            emit_distance2(&P, dist);
        } else {
            emit_literals(&P, &d5, &end, a0);
            emit_distance(&P, dist);
        }
        emit_length(&P, len_out);
        d5 = 0;
        a0 += len_out;
    }
#undef PAIR
    while (a0 < end) {                          /* the last bytes: literals */
        out_byte(&P, b[a0++]);
        d5++;
    }
    emit_literals(&P, &d5, &end, a0);
    P.d7 |= 1u << P.d6;                         /* the end marker */
    out_byte(&P, (uint8_t)P.d7);
    P.out[4] = (uint8_t)(P.o >> 24); P.out[5] = (uint8_t)(P.o >> 16);
    P.out[6] = (uint8_t)(P.o >> 8); P.out[7] = (uint8_t)P.o;
    free(b);
    free(W);
    free(L);
    *outlen = P.o;
    return P.out;
}
