#include "format.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

#define SONGHDR 0x44A          /* tag + state + song list + length + repeat */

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
    if (len < SONGHDR || memcmp(d, "MYM0TRAK", 8))
        return "it isn't a maxYMiser song (.MYS): no MYM0TRAK at its start";
    load_songblock(s, d, d + len);
    return NULL;
}

/* the voices: 8 self-relative sample pointers at v, then the INST block (tag, instruments, digiparams),
 * the sequences up to the DIGI tag at digi */
static const char *load_voices(MymSong *s, const uint8_t *base, size_t len, size_t v, size_t digi)
{
    const uint8_t *p = base + v;
    if (memcmp(p + 0x20, "MYM1INST", 8))
        return memcmp(p + 0x20, "MYM0INST", 8) ? "no MYM1INST block" :
               "it has maxYMiser's oldest voice layout (MYM0), which this version can't read yet";
    mym_clear_voices(s);
    memcpy(s->insttag, p + 0x20, 8);
    memcpy(s->inst, p + 0x28, sizeof s->inst);
    memcpy(s->digiparams, p + 0x828, sizeof s->digiparams);
    size_t seqbytes = digi - (v + 0x848);
    if (seqbytes > sizeof s->seq)
        seqbytes = sizeof s->seq;
    memcpy(s->seq, p + 0x848, seqbytes);
    for (int i = 0; i < MYM_SAMPLES; i++) {
        uint32_t n = be16(s->digiparams[i]);
        size_t at = v + 4 * (size_t)i + be32(p + 4 * i);     /* the replayer's way: follow the pointer */
        if (!n)
            continue;
        if (at + n > len)
            return "a sample runs past the end of the file";
        s->sample[i] = malloc(n);
        memcpy(s->sample[i], base + at, n);
        s->samplelen[i] = n;
    }
    return NULL;
}

static long find(const uint8_t *d, size_t len, size_t from, const char *tag)
{
    size_t n = strlen(tag);
    for (size_t i = from; i + n <= len; i += 2)        /* the tags are word-aligned */
        if (!memcmp(d + i, tag, n))
            return (long)i;
    return -1;
}

static long find_digi(const uint8_t *d, size_t len, size_t from)
{
    long a = find(d, len, from, "MYM1DIGI"), b = find(d, len, from, "MYM0DIGI");
    return a < 0 ? b : b < 0 ? a : (a < b ? a : b);
}

const char *mym_load_myv(MymSong *s, const uint8_t *d, size_t len)
{
    if (len < 0x848 || memcmp(d + 0x20, "MYM", 3) || memcmp(d + 0x24, "INST", 4))
        return "it isn't a maxYMiser voice set (.MYV): no MYM1INST";
    long digi = find_digi(d, len, 0x848);
    if (digi < 0)
        return "no MYM1DIGI block";
    return load_voices(s, d, len, 0, (size_t)digi);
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

const char *mym_load_sndh(MymSong *s, const uint8_t *d, size_t len)
{
    if (len < 16 || memcmp(d + 12, "SNDH", 4))
        return "it isn't an SNDH file";
    /* the editor's own test (formats.md 6.4): CONV naming maxYMiser in the header */
    int conv = 0;
    for (size_t i = 0; i + 4 < len && i < 0x400; i++)
        if (!memcmp(d + i, "CONV", 4)) {
            conv = !memcmp(d + i + 4, "maxYMiser", 9) || !memcmp(d + i + 4, "Maxymiser", 9);
            break;
        }
    if (!conv)
        return "it wasn't saved by maxYMiser (its CONV tag names another program, or a hand-built SNDH)";
    long inst = find(d, len, 16, "MYM1INST");
    if (inst < 0)
        inst = find(d, len, 16, "MYM0INST");
    long trak = inst >= 0 ? find(d, len, (size_t)inst, "MYM0TRAK") : -1;
    long digi = trak >= 0 ? find_digi(d, len, (size_t)trak) : -1;
    if (inst < 0 || trak < 0 || digi < 0)
        return "it says maxYMiser made it, but its song isn't in maxYMiser's layout";
    const char *err = load_voices(s, d, len, (size_t)inst - 0x20, (size_t)trak);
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
    const char *err;
    if (got >= 4 && !memcmp(d, "ICE!", 4))
        err = "it's ICE-packed, which this version can't read yet";
    else if (got >= 16 && !memcmp(d + 12, "SNDH", 4))
        err = mym_load_sndh(s, d, got);
    else if (got >= 8 && !memcmp(d, "MYM0TRAK", 8))
        err = mym_load_mys(s, d, got);
    else
        err = mym_load_myv(s, d, got);
    free(d);
    return err;
}
