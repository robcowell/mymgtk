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
/* samples (S.E.Ext., docs/re/samples.md): the sample's length bytes from its Start */
void mym_sample_amplify(MymSong *s, int sample, bool louder);     /* one click: x or / sqrt(2) */
void mym_sample_sign(MymSong *s, int sample);                     /* signed <-> unsigned */
void mym_sample_ymise(MymSong *s, int sample);                    /* as a YM digidrum would play it */
typedef enum { TUNE_OCT_UP, TUNE_SEMI_UP, TUNE_FINE_UP, TUNE_OCT_DOWN, TUNE_SEMI_DOWN, TUNE_FINE_DOWN } MymTune;
void mym_sample_tune(MymSong *s, int sample, MymTune t);          /* up: shorter (higher), down: longer */
void mym_tune_reset(void);         /* the tuning phases back to 0 (they last the session, as in maxYMiser) */

#endif
