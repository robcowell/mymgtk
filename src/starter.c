#include "starter.h"

#include <stdio.h>
#include <string.h>

#include "recipe.h"
#include "roll.h"

static MymSong *blank(void)
{
    MymSong *s = mym_new();
    mym_clear_song(s);
    mym_clear_voices(s);
    s->state[ST_DMAMODE] = 0;                  /* plain ST: the STe drums are a switch away */
    s->state[ST_DMAVOL] = 2;
    s->length = 1;
    s->repeat = 0;
    return s;
}

static int preset(const char *name)
{
    for (int i = 0; i < recipe_npresets; i++)
        if (!strcmp(recipe_presets[i].name, name)) return i;
    return 0;
}

static void add_preset(MymSong *s, int inst, const char *name)
{
    int i = preset(name);
    recipe_build(s, inst, &recipe_presets[i].r, i + 1, recipe_presets[i].name);
}

MymSong *starter_empty(void)
{
    MymSong *s = blank();
    uint8_t e[4] = { 0, 1, 2, MYM_PAT_EMPTY };
    memcpy(s->songlist[0], e, 4);
    add_preset(s, 1, "Square Lead");
    return s;
}

/* "A-4" (as maxYMiser shows notes) to a note number */
static int note(const char *t)
{
    static const char names[] = "C-C#D-D#E-F-F#G-G#A-A#B-";
    for (int k = 0; k < 12; k++)
        if (t[0] == names[2 * k] && t[1] == names[2 * k + 1]) return 12 * (t[2] - '0' + 1) + k;
    return 60;
}

static Roll r;

static void add(int row, int len, const char *n, int inst) { roll_add(&r, row, len, note(n), inst); }

static void add_fx(int row, int len, const char *n, int inst, RollFx fx, int kind)
{
    int i = roll_add(&r, row, len, note(n), inst);
    if (i >= 0) roll_set_fx(&r.notes[i], fx, kind);
}

enum { LEAD = 1, CHORDS, BASS, KICK, SNARE, HAT, OPENHAT };

MymSong *starter_beat(void)
{
    MymSong *s = blank();
    snprintf(s->title, sizeof s->title, "My First Tune");
    s->state[ST_SPEED] = 6;
    add_preset(s, LEAD, "Square Lead");
    add_preset(s, CHORDS, "Pluck");
    add_preset(s, BASS, "Square Bass");
    add_preset(s, KICK, "Kick");
    add_preset(s, SNARE, "Snare");
    add_preset(s, HAT, "Closed Hi-hat");
    add_preset(s, OPENHAT, "Open Hi-hat");

    /* Am F C G, a bar (16 rows) each */
    const char *chord[4] = { "A-3", "F-3", "C-4", "G-3" };
    const int kind[4] = { CHORD_MINOR, CHORD_MAJOR, CHORD_MAJOR, CHORD_MAJOR };
    const char *root[4] = { "A-2", "F-2", "C-3", "G-2" }, *root8[4] = { "A-3", "F-3", "C-4", "G-3" };

    /* 0: chords, a pluck on each beat */
    memset(&r, 0, sizeof r);
    for (int bar = 0; bar < 4; bar++)
        for (int beat = 0; beat < 4; beat++) add_fx(bar * 16 + beat * 4, 3, chord[bar], CHORDS, RFX_CHORD, kind[bar]);
    roll_write(s, 0, &r);

    /* 1: the bass, the root and its octave */
    memset(&r, 0, sizeof r);
    static const int at[6] = { 0, 3, 6, 8, 11, 14 }, len[6] = { 3, 3, 2, 3, 3, 2 }, up[6] = { 0, 0, 1, 0, 0, 1 };
    for (int bar = 0; bar < 4; bar++)
        for (int k = 0; k < 6; k++) add(bar * 16 + at[k], len[k], up[k] ? root8[bar] : root[bar], BASS);
    roll_write(s, 1, &r);

    /* 2: hats; 3: the beat (one voice: a drum at a time) */
    memset(&r, 0, sizeof r);
    for (int row = 0; row < 64; row += 2) add(row, 1, "C-6", row % 16 == 14 ? OPENHAT : HAT);
    roll_write(s, 2, &r);
    memset(&r, 0, sizeof r);
    for (int bar = 0; bar < 4; bar++) {
        int b = bar * 16;
        add(b + 0, 2, "C-4", KICK);
        add(b + 2, 2, "C-6", HAT);
        add(b + 4, 2, "C-4", SNARE);
        add(b + 6, 2, "C-6", HAT);
        add(b + 8, 2, "C-4", KICK);
        add(b + 10, 2, bar == 3 ? "C-4" : "C-6", bar == 3 ? KICK : HAT);
        add(b + 12, 2, "C-4", SNARE);
        add(b + 14, 2, "C-6", bar == 3 ? SNARE : OPENHAT);
    }
    roll_write(s, 3, &r);

    /* 4 and 5: the tune */
    static const struct { int row, len; const char *n; } t4[] = {
        { 0, 4, "E-4" }, { 4, 4, "A-4" }, { 8, 2, "C-5" }, { 10, 2, "B-4" }, { 12, 4, "A-4" },
        { 16, 6, "C-5" }, { 22, 2, "A-4" }, { 24, 4, "F-4" }, { 28, 4, "A-4" },
        { 32, 4, "E-5" }, { 36, 2, "D-5" }, { 38, 2, "C-5" }, { 40, 4, "D-5" }, { 44, 4, "E-5" },
        { 48, 6, "D-5" }, { 54, 2, "B-4" }, { 56, 6, "G-4" },
    }, t5[] = {
        { 0, 2, "A-4" }, { 2, 2, "C-5" }, { 4, 4, "E-5" }, { 8, 2, "D-5" }, { 10, 2, "C-5" }, { 12, 4, "B-4" },
        { 16, 8, "A-4" }, { 24, 2, "F-4" }, { 26, 2, "A-4" }, { 28, 4, "C-5" },
        { 32, 4, "E-5" }, { 36, 4, "G-5" }, { 40, 2, "E-5" }, { 42, 2, "D-5" }, { 44, 4, "C-5" },
        { 48, 4, "B-4" }, { 52, 4, "D-5" }, { 56, 8, "A-4" },
    };
    memset(&r, 0, sizeof r);
    for (size_t i = 0; i < sizeof t4 / sizeof t4[0]; i++) add(t4[i].row, t4[i].len, t4[i].n, LEAD);
    roll_write(s, 4, &r);
    memset(&r, 0, sizeof r);
    for (size_t i = 0; i < sizeof t5 / sizeof t5[0]; i++) add(t5[i].row, t5[i].len, t5[i].n, LEAD);
    int last = roll_note_at(&r, 56, -1);
    if (last >= 0) roll_set_fx(&r.notes[last], RFX_GLIDE, GLIDE_MEDIUM);
    roll_write(s, 5, &r);

    /* the song: chords and hats, then the beat and the tune; it repeats from the second position */
    static const uint8_t list[4][4] = {
        { 0, 1, 2, MYM_PAT_EMPTY }, { 0, 1, 3, MYM_PAT_EMPTY }, { 4, 1, 3, MYM_PAT_EMPTY }, { 5, 1, 3, MYM_PAT_EMPTY },
    };
    memcpy(s->songlist, list, sizeof list);
    s->length = 4;
    s->repeat = 1;
    return s;
}

void starter_ste_kit(MymSong *s)
{
    /* the DMA track plays a sample at its own rate on C-4: 16576 Hz (mkexamples.c) */
    for (int d = 0; d < 4; d++)
        if (!mym_sample_len(s, d)) recipe_drum_sample(s, d, d, 16576.0);
}
