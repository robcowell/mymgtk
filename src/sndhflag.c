/* Export SNDH for Demos: the SNDH FLAG tag (sndhflag.h, docs/re/formats.md 6.6). No GTK. */
#include <stdio.h>
#include <string.h>

#include "sndhflag.h"

void mym_sndh_flags(const MymSong *s, char out[MYM_SNDH_FLAGS_MAX])
{
    unsigned timers = s->state[ST_TIMERS] & 7;   /* b2 timer A (YM A), b1 timer B (YM B), b0 timer D (YM C) */
    bool lmc = false;
    bool seen[MYM_REAL_PATTERNS] = {0};
    int n = ((s->length - 1) & 0xFF) + 1;        /* (0 = 256, as mym_pattern_used_max counts it) */
    for (int e = 0; e < n; e++)
        for (int t = 0; t < MYM_YM_TRACKS; t++) {        /* (the DMA track's rows have no effect columns) */
            int p = s->songlist[e][t];
            if (p >= MYM_REAL_PATTERNS || seen[p]) continue;
            seen[p] = true;
            for (int r = 0; r < MYM_ROWS; r++) {
                const uint8_t *row = s->patterns[p][r];
                for (int c = ROW_FX1; c <= ROW_FX2; c += 2) {
                    if (row[c] == 'Y') timers |= row[c + 1] & 7u;    /* dynamic timer: state $24 = v & 7 */
                    if (row[c] == 'U') lmc = true;
                }
            }
        }
    char *o = out;
    if (timers & 4) *o++ = 'a';
    if (timers & 2) *o++ = 'b';
    if (timers & 1) *o++ = 'd';
    if (s->state[ST_DMAMODE] >= 1 && s->state[ST_DMAMODE] <= 3) *o++ = 'e';    /* (4 is MIDI out) */
    if (lmc) *o++ = 'l';
    *o++ = 'y';
    *o = 0;
}

/* the zero run after the text of the tag at i (up to end): where it starts (after the text's NUL), its length */
static size_t pad_after(const uint8_t *d, size_t i, size_t end, size_t *at)
{
    size_t k = i + 4;
    while (k < end && d[k]) k++;
    if (k >= end) return 0;
    *at = ++k;
    while (k < end && !d[k]) k++;
    return k - *at;
}

const char *mym_sndh_insert_flag(uint8_t *d, size_t len, const char *flags)
{
    static char why[128];
    if (len < 16 || memcmp(d + 12, "SNDH", 4)) return "it isn't an SNDH file";
    size_t hdns = 0;
    for (size_t i = 16; i + 4 <= len && i < 0x400; i++)
        if (!memcmp(d + i, "HDNS", 4)) { hdns = i; break; }
    if (!hdns) return "its header has no HDNS tag";
    char tag[16];
    int tl = snprintf(tag, sizeof tag, "FLAG~%s", flags) + 1;           /* with its NUL */
    for (size_t i = 16; i + 4 <= hdns; i++)
        if (!memcmp(d + i, "FLAG", 4)) return "it already has a FLAG tag";
    static const char *const after[] = {"TITL", "COMM"};
    for (int t = 0; t < 2; t++)
        for (size_t i = 16; i + 4 <= hdns; i++) {
            if (memcmp(d + i, after[t], 4) || (i > 16 && d[i - 1])) continue;   /* (a tag, not text) */
            size_t at = 0, room = pad_after(d, i, hdns, &at);
            if (room >= (size_t)tl) {
                memcpy(d + at, tag, (size_t)tl);
                return NULL;
            }
            break;
        }
    snprintf(why, sizeof why, "there's no room for %s in the header: shorten the title or the artist to %d "
             "characters", tag, 27 - tl);
    return why;
}

const char *mym_save_sndh_demo(const MymSong *s, const uint8_t *code, size_t codelen, bool trailer,
                               unsigned seconds, Buf *out)
{
    char flags[MYM_SNDH_FLAGS_MAX];
    mym_sndh_flags(s, flags);
    Buf b = {0};
    mym_save_sndh(s, code, codelen, trailer, seconds, &b);
    const char *err = mym_sndh_insert_flag(b.data, b.len, flags);
    if (err) {
        buf_free(&b);
        return err;
    }
    *out = b;
    return NULL;
}
