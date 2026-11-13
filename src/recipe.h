/* Instruments from recipes (ymonkey, docs/ymonkey.md): plain settings (what sounds, an envelope, a chord,
 * vibrato, a timer effect, drum shapes) built into a maxYMiser instrument and its sequences. The recipe is kept
 * in the instrument's reserved bytes (formats.md 3.1.1) with a checksum of what it built, so an instrument
 * changed elsewhere is known to be custom. No GTK. */
#ifndef MYM_RECIPE_H
#define MYM_RECIPE_H

#include <stdbool.h>
#include <stdint.h>

#include "model.h"

typedef enum { RK_TONE, RK_KICK, RK_SNARE, RK_HAT, RK_TOM, RK_SWEEP, RK_DIGI, RK_KINDS } RecipeKind;
typedef enum { RT_NONE, RT_SID, RT_SYNCBUZZ, RT_PWM, RT_KINDS } RecipeTimer;
#define RECIPE_WAVES 4                 /* the buzzer's shapes offered: saw down, triangle, saw up, triangle inverted */

typedef struct {
    uint8_t kind;                      /* RecipeKind */
    bool tone, noise, buzzer;          /* (RK_TONE) what sounds: the square, the noise, the buzzer (envelope) */
    uint8_t wave;                      /* the buzzer's shape, 0..3 */
    uint8_t attack;                    /* ticks to full volume, 0..15 */
    uint8_t decay;                     /* ticks a volume step on the way down to the sustain, 0..15 (0: none) */
    uint8_t sustain;                   /* the volume held, 0..15 */
    uint8_t level;                     /* the instrument's attenuation, 0 (loudest)..15 */
    uint8_t chord;                     /* 0 none, else 1 + a roll.h CHORD_ type */
    uint8_t chordspeed;                /* ticks a chord note, 1..4 */
    uint8_t vibdepth, vibdelay;        /* 0..15 */
    uint8_t timer;                     /* RecipeTimer */
    uint8_t timerdepth;                /* SID: its detune; sync-buzzer: the buzzer's pitch; PWM: the sweep's depth */
    uint8_t noisepitch;                /* 0..31 (low: high-pitched hiss) */
    uint8_t drop;                      /* (drums) how fast the pitch falls, 0..15 */
    uint8_t sample;                    /* (RK_DIGI) the sample slot, 1..8 */
    /* (RK_TONE) more shaping; 0 is always the plain sound, so older recipes read the same */
    int8_t octave;                     /* -2..+2 octaves (through the arpeggio sequence) */
    uint8_t start;                     /* the start of the note: RecipeStart */
    uint8_t click;                     /* ticks of noise as the note starts, 0..3 */
    uint8_t arpdir;                    /* the chord's order: 0 up, 1 down, 2 up and down */
    uint8_t vibspeed;                  /* 0 normal, 1 fast, 2 slow, 3 slower */
    uint8_t trem, tremspeed;           /* tremolo (the volume wobbling): depth 0..3; speed 0 fast, 1 slow */
    uint8_t pwmspeed;                  /* the pulse-width sweep: 0 normal, 1 fast, 2 slow, 3 slower */
} Recipe;

typedef enum { RS_PLAIN, RS_BLIP_OCTAVE, RS_BLIP_FIFTH, RS_ZIP, RS_SCOOP, RS_KINDS } RecipeStart;

typedef struct {
    const char *name;
    const char *group;                 /* "Leads", "Bass", "Chords", "Drums" */
    const char *about;                 /* a sentence for the library */
    Recipe r;
} RecipePreset;

extern const RecipePreset recipe_presets[];
extern const int recipe_npresets;
extern const char *const recipe_kind_names[RK_KINDS];
extern const char *const recipe_timer_names[RT_KINDS];
extern const char *const recipe_wave_names[RECIPE_WAVES];
extern const char *const recipe_start_names[RS_KINDS];

/* build recipe r into instrument inst (1..32), named name (NULL: keep the name), recording preset (0: made in
 * the designer, else 1 + its index). Sequences: identical ones are shared, the instrument's own are reused, and
 * the rest come from free slots; ones it no longer needs that nothing else uses are freed. A digi drum gets a
 * sample made for it (in its slot, or a free one). false (nothing changed) if there aren't enough free
 * sequences or samples. */
bool recipe_build(MymSong *s, int inst, const Recipe *r, int preset, const char *name);
/* the recipe kept in instrument inst, if what it built is still there: its preset (0: the designer's) */
bool recipe_read(const MymSong *s, int inst, Recipe *r, int *preset);
uint32_t recipe_checksum(const MymSong *s, int inst);
void recipe_pack(const Recipe *r, uint8_t out[9]);
void recipe_unpack(const uint8_t in[9], Recipe *r);

/* a drum sample made into sample slot (0..7), at a rate in Hz: drum 0 kick, 1 snare, 2 closed hat, 3 open hat */
void recipe_drum_sample(MymSong *s, int slot, int drum, double rate);

/* the first instrument slot with nothing in it (no name, no sequences, not played): 1..32, or 0 */
int recipe_free_slot(const MymSong *s);
bool recipe_slot_empty(const MymSong *s, int inst);

/* what the song plays: the voices (bits 0-2: A, B, C) each instrument plays on, from the notes of every clip */
void recipe_voices(const MymSong *s, uint8_t voices[MYM_INSTRUMENTS + 1]);
/* whether an instrument uses the chip's one noise generator, or its one envelope (the buzzer) */
bool recipe_uses_noise(const MymSong *s, int inst);
bool recipe_uses_buzzer(const MymSong *s, int inst);
int recipe_timer_type(const MymSong *s, int inst);   /* the mixer's first timer effect (0: none) */

/* what an instrument plays, in one line: the sounds its mixer turns on, its timer effects (SID, sync-buzzer,
 * PWM, digidrum, FM) and what moves its pitch, e.g. "Square · timer: SID". From the instrument itself, so it
 * works for any instrument, made anywhere */
void recipe_summary(const MymSong *s, int inst, char *out, size_t n);
const char *recipe_timer_effect_name(int type);   /* a mixer timer nibble, in words ("" for none) */

/* the instrument in words: its fields and sequences, for "Under the Hood" (free() it) */
char *recipe_describe(const MymSong *s, int inst);

#endif
