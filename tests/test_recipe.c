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

    printf("test_recipe: %s\n", fails ? "FAILED" : "ok");
    mym_free(s);
    mym_free(c);
    mym_free(t);
    return fails != 0;
}
