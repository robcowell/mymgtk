/* Rendering a song offline (WAV export, for mymgtk and ymonkey): the emulated ST plays it through the player
 * (player.h: the same machine as playback, so playback stops), a number of times through, with a fade-out at
 * the end if asked, optionally normalised. It's done in steps, so a window can stay responsive. No GTK. */
#ifndef MYM_RENDER_H
#define MYM_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include "model.h"

typedef struct {
    int loops;              /* times through the song (>= 1) */
    double fade;            /* seconds of fade-out after the last time through (0: stop where it loops) */
    bool normalise;         /* the loudest peak to just under full scale */
    double max_seconds;     /* stop here anyway (0: 15 minutes) */
} RenderOpts;

typedef struct Render Render;

/* NULL with *err set if the replayer can't take the song */
Render *render_begin(const MymSong *s, const RenderOpts *o, const char **err);
/* render about seconds more; false once it's finished (or the player stopped: render_error) */
bool render_step(Render *r, double seconds);
double render_seconds(const Render *r);           /* rendered so far */
const char *render_error(const Render *r);        /* NULL, or why the replayer stopped */
uint32_t render_rate(const Render *r);
/* the result, stereo interleaved (valid until render_free) */
const float *render_samples(const Render *r, uint32_t *frames);
bool render_write_wav(const Render *r, const char *path);   /* 16-bit stereo */
void render_free(Render *r);

#endif
