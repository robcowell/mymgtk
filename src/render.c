#include "render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/player.h"

#define CHUNK 4800                  /* frames between position checks */

struct Render {
    RenderOpts o;
    uint32_t rate;
    float *buf;
    uint32_t frames, cap;
    int last_pos, last_row, passes;
    uint32_t fade_from, fade_frames;     /* fading: from this frame, over this many (0: not yet) */
    bool done;
    const char *err;
};

Render *render_begin(const MymSong *s, const RenderOpts *o, const char **err)
{
    if (!player_loaded()) player_open(48000);
    const char *e = player_play(s, 0, false);
    if (e) { if (err) *err = e; return NULL; }
    Render *r = calloc(1, sizeof *r);
    r->o = *o;
    if (r->o.loops < 1) r->o.loops = 1;
    if (r->o.max_seconds <= 0) r->o.max_seconds = 15 * 60;
    r->rate = player_rate();
    r->last_pos = -1;
    return r;
}

static void grow(Render *r, uint32_t frames)
{
    if (r->frames + frames <= r->cap) return;
    uint32_t cap = r->cap ? r->cap : r->rate * 60;
    while (cap < r->frames + frames) cap *= 2;
    r->buf = realloc(r->buf, (size_t)cap * 2 * sizeof(float));
    r->cap = cap;
}

static void finish(Render *r)
{
    r->done = true;
    player_stop();
    uint32_t n = r->frames;
    if (r->fade_frames) {
        for (uint32_t f = r->fade_from; f < n; f++) {
            float g = 1.0f - (float)(f - r->fade_from) / (float)r->fade_frames;
            if (g < 0) g = 0;
            r->buf[2 * f] *= g;
            r->buf[2 * f + 1] *= g;
        }
    }
    if (r->o.normalise) {
        float peak = 0;
        for (uint32_t i = 0; i < 2 * n; i++) peak = fmaxf(peak, fabsf(r->buf[i]));
        if (peak > 1e-4f) {
            float g = 0.977f / peak;          /* (-0.2 dB) */
            for (uint32_t i = 0; i < 2 * n; i++) r->buf[i] *= g;
        }
    }
}

bool render_step(Render *r, double seconds)
{
    if (r->done) return false;
    uint32_t want = r->frames + (uint32_t)(seconds * r->rate);
    while (r->frames < want) {
        grow(r, CHUNK);
        player_render(r->buf + 2 * (size_t)r->frames, CHUNK);
        r->frames += CHUNK;
        if (r->fade_frames) {
            if (r->frames >= r->fade_from + r->fade_frames) { r->frames = r->fade_from + r->fade_frames; finish(r); return false; }
            continue;
        }
        int pos, row;
        if (!player_position(&pos, &row)) {
            const char *e = player_error();
            r->err = e && e[0] ? e : NULL;
            finish(r);
            return false;
        }
        /* a time through ends where the song goes back (to its repeat), or a one-position song starts over */
        bool wrapped = r->last_pos >= 0 && (pos < r->last_pos || (pos == r->last_pos && row < r->last_row));
        r->last_pos = pos;
        r->last_row = row;
        if (wrapped && ++r->passes >= r->o.loops) {
            if (r->o.fade > 0) {
                r->fade_from = r->frames;
                r->fade_frames = (uint32_t)(r->o.fade * r->rate);
                continue;
            }
            finish(r);
            return false;
        }
        if (r->frames >= r->o.max_seconds * r->rate) { finish(r); return false; }
    }
    return true;
}

double render_seconds(const Render *r) { return (double)r->frames / r->rate; }
const char *render_error(const Render *r) { return r->err; }
uint32_t render_rate(const Render *r) { return r->rate; }

const float *render_samples(const Render *r, uint32_t *frames)
{
    if (frames) *frames = r->frames;
    return r->buf;
}

static void le32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void le16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

bool render_write_wav(const Render *r, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    uint32_t n = r->frames;
    fwrite("RIFF", 1, 4, f); le32(f, 36 + n * 4); fwrite("WAVEfmt ", 1, 8, f);
    le32(f, 16); le16(f, 1); le16(f, 2); le32(f, r->rate); le32(f, r->rate * 4); le16(f, 4); le16(f, 16);
    fwrite("data", 1, 4, f); le32(f, n * 4);
    for (uint32_t i = 0; i < 2 * n; i++) {
        float v = r->buf[i] > 1 ? 1 : r->buf[i] < -1 ? -1 : r->buf[i];
        le16(f, (uint16_t)(int16_t)lrintf(v * 32767));
    }
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

void render_free(Render *r)
{
    if (!r) return;
    free(r->buf);
    free(r);
}
