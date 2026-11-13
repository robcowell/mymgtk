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
void mym_sample_ymise(MymSong *s, int sample);
uint32_t mym_sample_trim(MymSong *s, int sample);                  /* (mymgtk's) near-silent ends cut: the new length */
void mym_sample_reverse(MymSong *s, int sample);                   /* (mymgtk's) back to front */                    /* as a YM digidrum would play it */
typedef enum { TUNE_OCT_UP, TUNE_SEMI_UP, TUNE_FINE_UP, TUNE_OCT_DOWN, TUNE_SEMI_DOWN, TUNE_FINE_DOWN } MymTune;
void mym_sample_tune(MymSong *s, int sample, MymTune t);          /* up: shorter (higher), down: longer */
void mym_tune_reset(void);         /* the tuning phases back to 0 (they last the session, as in maxYMiser) */

/* what's used (maxYMiser's tables, docs/re/squish-seqgen.md): patterns in the song and shown; sequences from
 * instruments and the L A V M N F I effects; 'N' takes the first one that isn't (-1: none free) */
void mym_patterns_used(const MymSong *s, bool used[256]);
void mym_sequences_used(const MymSong *s, bool used[256]);
int mym_first_unused_pattern(const MymSong *s);
int mym_first_unused_sequence(const MymSong *s);
/* Zap/Pack's squish: duplicates merged into the lowest, presets for empty / note-off patterns, the gaps closed */
void mym_squish_patterns(MymSong *s);
void mym_squish_sequences(MymSong *s);
/* S.E.Ext.: generate (or modify: add to) sequence q's words over its length: a ramp (osc 0) or osc triangles,
 * up (Min to Max) or down; false if nothing could be written. Morph fills the sequences between c and d. */
bool mym_seq_generate(MymSong *s, int q, uint16_t min, uint16_t max, int osc, bool modify, bool down);
int mym_seq_morph(MymSong *s, int c, int d);

/* pattern editing as maxYMiser's keys (docs/re/keys.md). t: 0-2 YM tracks, 3/4 the DMA track's channels;
 * pats: the pattern on each of the 4 tracks (the current patterns, or a song entry). The clipboard rows are
 * 8 bytes (a DMA channel's three in bytes 0-2); mask: state +A (bit 7 = byte 0); mode: state +9. */
void mym_clip_read(MymSong *s, const uint8_t pats[4], int t, int first, int n, uint8_t (*buf)[MYM_ROWBYTES]);
void mym_clip_clear(MymSong *s, const uint8_t pats[4], int t, int first, int n, uint8_t mask);
void mym_clip_paste(MymSong *s, const uint8_t pats[4], int t, int first, int n, const uint8_t (*buf)[MYM_ROWBYTES],
                    uint8_t mask, int mode);
void mym_rows_shift(MymSong *s, int pattern, int t, int row, bool insert);   /* t 5: the DMA track's whole rows */
int mym_transpose_tracks(MymSong *s, const uint8_t pats[4], int mask, int first, int last, int inst_ym, int inst_dma,
                         bool all, int d);
int mym_transpose_song(MymSong *s, int keep, int inst_ym, int inst_dma, bool all, int d);   /* keep: a track mask */

#endif
