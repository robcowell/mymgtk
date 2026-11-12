/* The player on gwEm's example songs (third_party): plays from a position, follows, stops, jams, loops a pattern. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/player.h"
#include "format.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) { perror(p); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f) != *n) exit(2);
    fclose(f);
    return b;
}

static float buf[2 * 48000];

/* the level (about its mean) over seconds of output */
static double level(double seconds)
{
    int n = (int)(seconds * 48000);
    double sum = 0, sq = 0;
    for (int done = 0; done < n; done += 4800) {
        player_render(buf, 4800);
        for (int i = 0; i < 9600; i++) { sum += buf[i]; sq += buf[i] * buf[i]; }
    }
    double m = sum / (n * 2.0);
    double v = sq / (n * 2.0) - m * m;
    return v > 0 ? sqrt(v) : 0;
}

int main(void)
{
    const char *dir = "third_party/maxYMiser_replay-1.67/SOURCE/";
    char p[256];
    size_t n;
    static MymSong *s;
    s = mym_new();
    snprintf(p, sizeof p, "%sEXAMPLE1.MYS", dir);
    uint8_t *d = slurp(p, &n);
    CHECK(!mym_load_mys(s, d, n), "the example song loads");
    snprintf(p, sizeof p, "%sEXAMPLE1.MYV", dir);
    d = slurp(p, &n);
    CHECK(!mym_load_myv(s, d, n), "its voices load");
    player_open(48000);
    CHECK(!player_load(s), "the player takes it");
    int pos = -1, row = -1;
    CHECK(!player_position(&pos, &row), "loaded, it isn't playing");
    CHECK(level(0.3) < 0.001, "and it's silent (%.4f)", level(0.1));
    CHECK(!player_play(s, 0, false), "plays");
    double l = level(2);
    CHECK(l > 0.02, "the song sounds (%.4f)", l);
    CHECK(player_position(&pos, &row), "playing");
    CHECK(pos == 0 && row > 0, "at position %d row %d after 2 s", pos, row);
    player_stop();
    level(0.2);                                /* (the DC filter settles) */
    l = level(0.5);
    CHECK(!player_position(NULL, NULL) && l < 0.002, "stopped and silent (%.4f)", l);
    s->state[ST_CURINST] = 1;
    player_note(12 * 5, 1, 0);                 /* a C on track 1 with instrument 1 */
    l = level(0.3);
    CHECK(l > 0.01, "a jammed note sounds (%.4f)", l);
    /* from a later position */
    int len = s->length ? s->length : 1;
    if (len > 1) {
        CHECK(!player_play(s, 1, false), "plays from position 1");
        level(0.5);
        player_position(&pos, &row);
        CHECK(pos == 1, "at position %d", pos);
    }
    /* pattern play stays on its position */
    memcpy(s->state + ST_CURPATT, s->songlist[0], 4);
    CHECK(!player_play(s, 0, true), "plays a pattern");
    level(12);
    player_position(&pos, &row);
    CHECK(pos == 0, "still at position %d after 12 s", pos);
    /* mutes: the state byte the replayer reads (a muted track starts no new notes) */
    s->state[ST_MUTES] = 0x1F;
    CHECK(!player_play(s, 0, false), "plays muted");
    l = level(2);
    CHECK(l < 0.002, "all tracks muted: %.4f", l);
    s->state[ST_MUTES] = 0;
    player_sync(s);
    level(1);
    l = level(1);
    CHECK(l > 0.02, "unmuted, it sounds again: %.4f", l);
    CHECK(!player_error()[0], "no crash: %s", player_error());
    printf(fails ? "%d failed\n" : "player: all passed\n", fails);
    return fails != 0;
}
