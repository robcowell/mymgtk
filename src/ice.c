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
