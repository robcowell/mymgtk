/* A pattern as notes with lengths, for ymonkey's piano roll (docs/ymonkey.md). No GTK.
 *
 * A YM voice plays one note at a time: a note sounds from its row until the next note starts or a note off
 * (note 1) stops it. One still sounding at the end of the pattern holds on into what plays next. Everything
 * else (rows with only an instrument, volume or effects, note offs that stop nothing) is kept as it is, so
 * writing back an unedited pattern gives the same bytes.
 *
 * The DMA track's rows are drum hits: roll_read_dma / roll_write_dma give its first channel's hits as notes of
 * length 1 (the second channel and anything else stay as they are). */
#ifndef MYM_ROLL_H
#define MYM_ROLL_H

#include <stdbool.h>
#include <stdint.h>

#include "model.h"

typedef struct {
    int start, len;             /* rows; len to the note off, the next note or the pattern end */
    uint8_t row[7];             /* the note's row: note, instrument, volume, two effects (ROW_*) */
    bool off;                   /* stopped by a note off (else cut by the next note, or held past the end) */
    uint8_t offrow[7];          /* the note off's row (its other bytes) */
} RollNote;

typedef struct {
    int nnotes;
    RollNote notes[MYM_ROWS];
    uint8_t other[MYM_ROWS][7]; /* rows that aren't part of a note */
    bool hasother[MYM_ROWS];
} Roll;

void roll_read(const MymSong *s, int pattern, Roll *r);
/* notes sorted, each cut short where the next starts; the pattern's rows are rewritten */
void roll_write(MymSong *s, int pattern, Roll *r);
/* the instrument a note plays with: its own, or the last one set before it in the pattern (0: set earlier) */
int roll_instrument(const Roll *r, int index);
/* which note covers row (-1: none) */
int roll_note_at(const Roll *r, int row, int pitch);
/* add a note (cutting what overlaps), returns its index after sorting */
int roll_add(Roll *r, int start, int len, int note, int inst);
void roll_remove(Roll *r, int index);
void roll_sort(Roll *r);

/* the effects ymonkey offers (on the note's first effect column; the second is left alone) */
typedef enum { RFX_NONE, RFX_GLIDE, RFX_CHORD, RFX_OTHER } RollFx;
enum { GLIDE_SLOW, GLIDE_MEDIUM, GLIDE_FAST, GLIDE_KINDS };
enum { CHORD_MAJOR, CHORD_MINOR, CHORD_SUS2, CHORD_SUS4, CHORD_DIM, CHORD_AUG, CHORD_POWER, CHORD_OCTAVE, CHORD_KINDS };
extern const char *const roll_glide_names[GLIDE_KINDS];
extern const char *const roll_chord_names[CHORD_KINDS];
RollFx roll_fx(const RollNote *n, int *kind);     /* kind: the glide speed or chord type (-1: not one of ours) */
void roll_set_fx(RollNote *n, RollFx fx, int kind);

/* the DMA track (channel 1): a hit is a note (sample note), its sample (1-8) and volume */
void roll_read_dma(const MymSong *s, int pattern, Roll *r);
void roll_write_dma(MymSong *s, int pattern, Roll *r);

#endif
