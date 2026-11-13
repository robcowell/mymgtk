/* Instruments from recipes (src/recipe.h): every preset builds, reads back, sounds; sequences are shared and
 * freed; the checksum notices an instrument changed elsewhere; recipes survive .MYI and SNDH files. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "edit.h"
#include "engine/player.h"
#include "format.h"
#include "recipe.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int used_count(const MymSong *s)
{
    bool used[256];
    mym_sequences_used(s, used);
    int n = 0;
    for (int q = 1; q < 256; q++) n += used[q];
    return n;
}

static float buf[2 * 4800];
static double level(double seconds)
{
    int n = (int)(seconds * 48000);
    double sum = 0, sq = 0;
    for (int done = 0; done < n; done += 4800) {
        player_render(buf, 4800);
        for (int i = 0; i < 9600; i++) { sum += buf[i]; sq += buf[i] * buf[i]; }
    }
    double m = sum / (n * 2.0), v = sq / (n * 2.0) - m * m;
    return v > 0 ? sqrt(v) : 0;
}

/* the note's period in samples (from the autocorrelation, up to 25 ms), over 0.2 s of what plays */
static double period(void)
{
    static float m[9600];
    level(0.05);
    for (int k = 0; k < 2; k++) {
        player_render(buf, 4800);
        for (int i = 0; i < 4800; i++) m[k * 4800 + i] = buf[2 * i] + buf[2 * i + 1];
    }
    double mean = 0;
    for (int i = 0; i < 9600; i++) mean += m[i] / 9600;
    static double ac[3000];
    for (int lag = 0; lag < 3000; lag++) {
        double acc = 0;
        for (int i = 0; i + lag < 9600; i++) acc += (m[i] - mean) * (m[i + lag] - mean);
        ac[lag] = acc / (9600 - lag);
    }
    /* past the first dip below zero, the highest peak; the first of near-equal ones is the fundamental */
    int lag = 1;
    while (lag < 3000 && ac[lag] > 0) lag++;
    int best = 0;
    double bv = 0;
    for (; lag < 2999; lag++)
        if (ac[lag] >= ac[lag - 1] && ac[lag] >= ac[lag + 1] && ac[lag] > bv * 1.1) { bv = ac[lag]; best = lag; }
    return best;
}

static MymSong *fresh(void)
{
    MymSong *s = mym_new();
    mym_clear_song(s);
    mym_clear_voices(s);
    s->state[ST_DMAMODE] = 0;
    return s;
}

int main(void)
{
    MymSong *s = fresh();
    CHECK(recipe_npresets <= MYM_INSTRUMENTS, "%d presets fit a song", recipe_npresets);

    /* every preset, each in its own slot */
    for (int i = 0; i < recipe_npresets; i++) {
        const RecipePreset *p = &recipe_presets[i];
        CHECK(recipe_build(s, i + 1, &p->r, i + 1, p->name), "%s builds", p->name);
        Recipe r;
        int preset = -1;
        CHECK(recipe_read(s, i + 1, &r, &preset) && preset == i + 1, "%s reads back (preset %d)", p->name, preset);
        uint8_t a[9], b[9];
        Recipe want = p->r;
        want.sample = r.sample;                  /* (the slot it was given) */
        recipe_pack(&want, a);
        recipe_pack(&r, b);
        CHECK(!memcmp(a, b, 9), "%s: the same recipe", p->name);
        CHECK(!strncmp((char *)mym_inst(s, i + 1), p->name, IN_NAMELEN), "%s: named", p->name);
        CHECK(mym_inst(s, i + 1)[IN_SEQ + SEQ_VOL] && mym_inst(s, i + 1)[IN_SEQ + SEQ_MIX], "%s has a volume and a mixer", p->name);
    }
    int n0 = used_count(s);
    printf("  %d presets use %d sequences\n", recipe_npresets, n0);

    /* the same again: nothing changes */
    MymSong *c = mym_new();
    mym_copy(c, s);
    for (int i = 0; i < recipe_npresets; i++) recipe_build(s, i + 1, &recipe_presets[i].r, i + 1, NULL);
    CHECK(!memcmp(c->inst, s->inst, sizeof s->inst) && !memcmp(c->seq, s->seq, sizeof s->seq), "rebuilding changes nothing");

    /* a second Square Lead shares the first one's sequences */
    MymSong *t = fresh();
    recipe_build(t, 1, &recipe_presets[0].r, 1, "a");
    int one = used_count(t);
    recipe_build(t, 2, &recipe_presets[0].r, 1, "b");
    CHECK(used_count(t) == one && !memcmp(mym_inst(t, 1) + IN_SEQ, mym_inst(t, 2) + IN_SEQ, SEQ_KINDS),
          "a second copy shares its sequences (%d, %d)", one, used_count(t));
    /* changing one gives it its own, and the other keeps working */
    Recipe r = recipe_presets[0].r;
    r.decay = 1;
    recipe_build(t, 2, &r, 0, NULL);
    CHECK(mym_inst(t, 2)[IN_SEQ + SEQ_VOL] != mym_inst(t, 1)[IN_SEQ + SEQ_VOL] && recipe_read(t, 1, NULL, NULL) &&
          recipe_read(t, 2, NULL, NULL), "changed: its own volume sequence, both still known");
    /* changing it again reuses its sequences: nothing piles up */
    int before = used_count(t);
    for (int k = 0; k < 10; k++) { r.decay = (uint8_t)(k % 4 + 1); r.chord = (uint8_t)(k % 3); recipe_build(t, 2, &r, 0, NULL); }
    r.decay = 1; r.chord = 0;
    recipe_build(t, 2, &r, 0, NULL);
    CHECK(used_count(t) == before, "ten changes later: %d sequences (was %d)", used_count(t), before);
    /* a drum turned into a tone frees its fixed-frequency sequence */
    recipe_build(t, 3, &recipe_presets[14].r, 15, "kick");
    int q = mym_inst(t, 3)[IN_SEQ + SEQ_FIX];
    CHECK(q && mym_seq_length(t, q) > 1, "the kick has a fixed-frequency sequence (%d)", q);
    recipe_build(t, 3, &recipe_presets[0].r, 1, NULL);
    bool used[256];
    mym_sequences_used(t, used);
    CHECK(!used[q] && t->seq[q][126] == 1 && t->seq[q][0] == 0, "freed when it's a tone");

    /* the checksum: an instrument changed elsewhere is custom */
    recipe_build(t, 4, &recipe_presets[3].r, 4, "sid");
    CHECK(recipe_read(t, 4, NULL, NULL), "SID lead known");
    mym_inst(t, 4)[IN_VOLUME] ^= 1;
    CHECK(!recipe_read(t, 4, NULL, NULL), "its volume changed: custom");
    mym_inst(t, 4)[IN_VOLUME] ^= 1;
    int vq = mym_inst(t, 4)[IN_SEQ + SEQ_VOL];
    mym_seq_setword(t, vq, 0, (uint16_t)(mym_seq_word(t, vq, 0) ^ 1));
    CHECK(!recipe_read(t, 4, NULL, NULL), "a sequence step changed: custom");
    mym_seq_setword(t, vq, 0, (uint16_t)(mym_seq_word(t, vq, 0) ^ 1));
    CHECK(recipe_read(t, 4, NULL, NULL), "back as it was: known again");

    /* .MYI: saved and loaded into another slot (the sequences get new numbers), still known */
    {
        Buf b = { 0 };
        mym_save_myi(t, 4, &b);
        CHECK(!mym_load_myi(t, 9, b.data, b.len), "the .MYI loads");
        Recipe a, z;
        int pa, pz;
        CHECK(recipe_read(t, 9, &z, &pz) && recipe_read(t, 4, &a, &pa) && pz == pa && !memcmp(&a, &z, sizeof a),
              "a .MYI keeps the recipe");
        buf_free(&b);
    }
    /* SNDH */
    {
        Buf b = { 0 };
        mym_save_sndh(s, replay_sndh167, replay_sndh167_len, true, 0, &b);
        MymSong *l = mym_new();
        CHECK(!mym_load_sndh(l, b.data, b.len), "the SNDH loads");
        int known = 0;
        for (int i = 1; i <= recipe_npresets; i++) known += recipe_read(l, i, NULL, NULL);
        CHECK(known == recipe_npresets, "an SNDH keeps every recipe (%d of %d)", known, recipe_npresets);
        mym_free(l);
        buf_free(&b);
    }

    /* every preset sounds: a note jammed on voice A, then let go */
    player_open(48000);
    CHECK(!player_load(s), "the song with every preset loads");
    for (int i = 0; i < recipe_npresets; i++) {
        s->state[ST_CURINST] = (uint8_t)(i + 1);
        player_note(recipe_presets[i].r.kind == RK_TONE ? 48 : 60, i + 1, 0);
        double l = level(0.25);
        player_note(MYM_NOTE_OFF, 0, 0);
        level(0.3);
        CHECK(l > 0.004, "%s sounds (%.4f)", recipe_presets[i].name, l);
        if (l <= 0.004 || getenv("RECIPE_LEVELS")) printf("  %-22s %.4f\n", recipe_presets[i].name, l);
    }

    /* the new tone fields round-trip, and drums keep their drop and sample */
    for (int k = 0; k < 200; k++) {
        Recipe a = { .kind = RK_TONE, .chordspeed = (uint8_t)(k % 4 + 1), .octave = (int8_t)(k % 5 - 2),
                     .start = (uint8_t)(k % RS_KINDS), .click = (uint8_t)(k / 5 % 4), .arpdir = (uint8_t)(k / 3 % 3),
                     .vibspeed = (uint8_t)(k / 7 % 4), .trem = (uint8_t)(k / 11 % 4), .tremspeed = (uint8_t)(k / 13 % 2),
                     .pwmspeed = (uint8_t)(k / 17 % 4), .noisepitch = (uint8_t)(k % 32), .chord = (uint8_t)(k % 9) }, z;
        uint8_t p[9];
        recipe_pack(&a, p);
        recipe_unpack(p, &z);
        CHECK(!memcmp(&a, &z, sizeof a), "tone recipe %d round-trips", k);
    }
    /* an octave up halves the period, and down doubles it: square, and the sync-buzzer (its envelope follows its timer) */
    {
        const int which[] = { 0, 8 };            /* Square Lead, Sync-Buzzer Bass */
        for (size_t w = 0; w < 2; w++) {
            double per[4];
            for (int o = 0; o < 4; o++) {
                Recipe r = recipe_presets[which[w]].r;
                r.vibdepth = 0;
                r.octave = (int8_t)(o < 2 ? o : 1 - o);
                recipe_build(s, 30, &r, 0, "oct");
                player_load(s);
                player_note(48, 30, 0);
                per[o] = period();
                player_note(MYM_NOTE_OFF, 0, 0);
                level(0.3);
            }
            const double want[4] = { 1, 0.5, 2, 4 };
            for (int o = 1; o < 4; o++)
                CHECK(fabs(per[o] / per[0] - want[o]) < 0.05 * want[o], "%s octave %d: period %.0f -> %.0f",
                      recipe_presets[which[w]].name, o < 2 ? o : 1 - o, per[0], per[o]);
            if (getenv("RECIPE_LEVELS")) printf("  %s octave 0 +1 -1 -2: %.0f %.0f %.0f %.0f\n", recipe_presets[which[w]].name, per[0], per[1], per[2], per[3]);
        }
    }

    /* the one-line summary: what each kind of preset plays */
    {
        static const struct { const char *preset, *want; } sums[] = {
            { "Square Lead", "Square · vibrato" }, { "SID Lead", "Square · timer: SID · vibrato" },
            { "Buzzer Bass", "Buzzer" }, { "Sync-Buzzer Bass", "Buzzer · timer: sync-buzzer" },
            { "PWM Lead", "Square · timer: pulse width (PWM)" }, { "Major Chord", "Square · arpeggio" },
            { "Closed Hi-hat", "Noise" }, { "Kick", "Square + noise (changing over 2 steps) · fixed pitch" },
            { "Pluck Bass", "Square + noise (changing over 2 steps) · arpeggio" },
        };
        for (size_t k = 0; k < sizeof sums / sizeof sums[0]; k++) {
            int i = 0;
            while (i < recipe_npresets && strcmp(recipe_presets[i].name, sums[k].preset)) i++;
            char t[256];
            recipe_summary(s, i + 1, t, sizeof t);
            CHECK(!strcmp(t, sums[k].want), "%s sums up as \"%s\" (want \"%s\")", sums[k].preset, t, sums[k].want);
        }
        char t[256];
        for (int i = 0; i < recipe_npresets; i++)
            if (recipe_presets[i].r.kind == RK_DIGI) {
                recipe_summary(s, i + 1, t, sizeof t);
                CHECK(!strncmp(t, "Timer: digidrum, sample ", 24), "%s: \"%s\"", recipe_presets[i].name, t);
            }
    }

    printf("test_recipe: %s\n", fails ? "FAILED" : "ok");
    mym_free(s);
    mym_free(c);
    mym_free(t);
    return fails != 0;
}
