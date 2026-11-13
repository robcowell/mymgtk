/* ymonkey's new songs (src/starter.h): saved as an SNDH they load back the same, and they play. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "arrange.h"
#include "engine/player.h"
#include "format.h"
#include "recipe.h"
#include "starter.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static float buf[2 * 4800];

static void check(MymSong *s, const char *what, double seconds)
{
    Buf b = { 0 };
    mym_save_sndh(s, replay_sndh167, replay_sndh167_len, true, 0, &b);
    MymSong *l = mym_new();
    CHECK(!mym_load_sndh(l, b.data, b.len), "%s: the SNDH loads", what);
    int len = arr_length(s);
    CHECK(l->length == s->length && l->repeat == s->repeat && !memcmp(l->songlist, s->songlist, (size_t)len * 4),
          "%s: the same song list", what);
    CHECK(!memcmp(l->patterns, s->patterns, sizeof s->patterns[0] * (size_t)(mym_pattern_used_max(s) + 1)),
          "%s: the same patterns", what);
    CHECK(!memcmp(l->inst, s->inst, sizeof s->inst), "%s: the same instruments", what);
    int known = 0, used = 0;
    for (int i = 1; i <= MYM_INSTRUMENTS; i++) {
        if (!mym_inst(l, i)[0]) continue;
        used++;
        known += recipe_read(l, i, NULL, NULL);
    }
    CHECK(used && known == used, "%s: every instrument's recipe kept (%d of %d)", what, known, used);
    if (seconds > 0) {
        CHECK(!player_play(l, 0, false), "%s plays", what);
        double sq = 0;
        int n = 0, pos = 0, row = 0, maxpos = 0;
        for (double t = 0; t < seconds; t += 0.1) {
            player_render(buf, 4800);
            for (int i = 0; i < 9600; i++) sq += buf[i] * buf[i];
            n += 9600;
            CHECK(player_position(&pos, &row), "%s: still playing at %.1f s (%s)", what, t, player_error());
            if (pos > maxpos) maxpos = pos;
        }
        double rms = sqrt(sq / n);
        CHECK(rms > 0.03, "%s sounds (%.4f)", what, rms);
        CHECK(maxpos == len - 1, "%s: reached its last position (%d)", what, maxpos);
        player_stop();
        printf("  %s: %.0f s, level %.3f, %d bytes\n", what, seconds, rms, (int)b.len);
    }
    mym_free(l);
    buf_free(&b);
}

int main(void)
{
    player_open(48000);
    MymSong *s = starter_beat();
    double t[16];
    double total = arr_times(s, t, 8);
    CHECK(s->length == 4 && fabs(total - 4 * 7.68) < 0.01, "four positions, %.2f s", total);
    check(s, "My First Tune", total + 2);
    mym_free(s);
    s = starter_empty();
    CHECK(s->length == 1 && recipe_read(s, 1, NULL, NULL), "the empty song has a position and an instrument");
    check(s, "the empty song", 0);
    starter_ste_kit(s);
    for (int i = 0; i < 4; i++) CHECK(mym_sample_len(s, i) > 500, "kit sample %d (%u bytes)", i + 1, mym_sample_len(s, i));
    mym_free(s);
    printf("test_starter: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
