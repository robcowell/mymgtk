/* Editing operations on the song (no GTK): what maxYMiser's Transpose and Zap/Pack panels do. */
#ifndef MYM_EDIT_H
#define MYM_EDIT_H

#include "model.h"

typedef enum { SCOPE_TRACK, SCOPE_PATTERN, SCOPE_SONG, SCOPE_BLOCK } MymScope;

typedef struct {
    MymScope scope;
    int track;              /* the cursor's track (0..3) */
    int pattern;            /* the pattern it shows */
    int row0, row1;         /* the marked block (SCOPE_BLOCK) */
    int inst;               /* 0: every instrument, else only notes played with this one */
} MymRange;

/* each returns how many cells it changed */
int mym_transpose(MymSong *s, const MymRange *r, int semitones);
int mym_volume(MymSong *s, const MymRange *r, int steps);    /* +: louder (less attenuation) */
void mym_zap(MymSong *s, bool song, bool instruments);
int mym_remap(MymSong *s, const MymRange *r, int from, int to);   /* instrument numbers (r->inst unused) */
void mym_copy_instrument(MymSong *s, int from, int to);
/* the track's pattern at double (expand) or half (shrink) speed; expanding loses its second half */
void mym_expand(MymSong *s, int pattern);
void mym_shrink(MymSong *s, int pattern);
/* samples (manual 8.15) */
void mym_sample_gain(MymSong *s, int sample, int steps);          /* +-1.5dB a step */
void mym_sample_sign(MymSong *s, int sample);                     /* signed <-> unsigned */

#endif
