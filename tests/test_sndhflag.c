/* tests/test_sndhflag DIR: Export SNDH for Demos (sndhflag.c). The FLAG letters for the examples and for made-up
 * songs; the export is the normal save with only the tag's bytes, in the header's zero padding, changed; it
 * loads back to the same song; a full header or a tagged file is refused. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sndhflag.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static bool same_song(const MymSong *a, const MymSong *b)
{
    return !memcmp(a->patterns, b->patterns, sizeof a->patterns) && !memcmp(a->inst, b->inst, sizeof a->inst) &&
           !memcmp(a->seq, b->seq, sizeof a->seq) && !memcmp(a->songlist, b->songlist, sizeof a->songlist) &&
           a->length == b->length && a->repeat == b->repeat && !memcmp(a->state, b->state, sizeof a->state) &&
           !memcmp(a->digiparams, b->digiparams, sizeof a->digiparams) &&
           !memcmp(a->digimem, b->digimem, MYM_DIGIMEM) && !strcmp(a->title, b->title) &&
           !strcmp(a->artist, b->artist);
}

/* the export against the normal save: the same length, and only a run of zeros in the header became the tag */
static void export_check(const char *name, const MymSong *s, const char *want)
{
    int fails0 = fails;
    char flags[MYM_SNDH_FLAGS_MAX];
    mym_sndh_flags(s, flags);
    if (want) CHECK(!strcmp(flags, want), "%s: flags %s, expected %s", name, flags, want);
    Buf plain = {0}, demo = {0};
    mym_save_sndh(s, replay_sndh167, replay_sndh167_len, true, 0, &plain);
    const char *err = mym_save_sndh_demo(s, replay_sndh167, replay_sndh167_len, true, 0, &demo);
    CHECK(!err, "%s: %s", name, err);
    if (err) { buf_free(&plain); return; }
    CHECK(demo.len == plain.len, "%s: %zu bytes, the save has %zu", name, demo.len, plain.len);
    char tag[16];
    int tl = snprintf(tag, sizeof tag, "FLAG~%s", flags) + 1;
    size_t first = (size_t)-1, last = 0;
    for (size_t i = 0; i < plain.len && i < demo.len; i++)
        if (plain.data[i] != demo.data[i]) {
            CHECK(plain.data[i] == 0, "%s: +%zx was %02x, not padding", name, i, plain.data[i]);
            if (first == (size_t)-1) first = i;
            last = i;
        }
    CHECK(first != (size_t)-1 && first < 0x50 && last < first + (size_t)tl &&
          !memcmp(demo.data + first, tag, (size_t)tl), "%s: the tag isn't in the header as %s", name, tag);
    MymSong *t = mym_new(), *u = mym_new();         /* the same song as the normal save loads back as */
    err = mym_load_sndh(t, demo.data, demo.len);
    const char *err2 = mym_load_sndh(u, plain.data, plain.len);
    CHECK(!err && !err2 && same_song(u, t), "%s: the export loads back as another song (%s)", name, err ? err : "");
    Buf again = {0};                    /* and saving that is the normal save: the tag is gone */
    mym_save_sndh(t, replay_sndh167, replay_sndh167_len, true, 0, &again);
    CHECK(again.len == plain.len && !memcmp(again.data, plain.data, plain.len), "%s: resaved export differs", name);
    CHECK(mym_sndh_insert_flag(demo.data, demo.len, flags) != NULL, "%s: tagged twice", name);
    if (fails == fails0) printf("ok  %-14s FLAG~%s at +%zx\n", name, flags, first);
    buf_free(&again);
    mym_free(t);
    mym_free(u);
    buf_free(&plain);
    buf_free(&demo);
}

static void examples(const char *dir)
{
    static const struct { const char *file, *flags; } want[] = {
        {"2TIMERFX.SND", "abdy"},           /* timer effects on all three YM channels */
        {"3STEDRUM.SND", "abdely"},         /* $24 = 7, two DMA channels, U12..U16 */
    };
    DIR *d = opendir(dir);
    if (!d) { perror(dir); fails++; return; }
    int n = 0;
    for (struct dirent *e; (e = readdir(d));) {
        size_t l = strlen(e->d_name);
        if (l < 4 || strcmp(e->d_name + l - 4, ".SND")) continue;
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        MymSong *s = mym_new();
        const char *err = mym_load_file(s, path);
        CHECK(!err, "%s: %s", e->d_name, err);
        const char *flags = NULL;
        for (size_t k = 0; k < sizeof want / sizeof *want; k++)
            if (!strcmp(want[k].file, e->d_name)) flags = want[k].flags;
        if (!err) export_check(e->d_name, s, flags);
        mym_free(s);
        n++;
    }
    closedir(d);
    CHECK(n > 0, "no examples in %s", dir);
}

static void made_up(void)
{
    MymSong *s = mym_new();
    mym_clear_song(s);
    s->length = 2;
    s->songlist[0][0] = 0; s->songlist[0][1] = 1; s->songlist[0][2] = MYM_PAT_EMPTY; s->songlist[0][3] = MYM_PAT_EMPTY;
    s->songlist[1][0] = 1; s->songlist[1][1] = 1; s->songlist[1][2] = 1; s->songlist[1][3] = MYM_PAT_EMPTY;
    s->state[ST_TIMERS] = 0;
    s->state[ST_DMAMODE] = 0;
    strcpy(s->title, "Made up");
    export_check("no timers", s, "y");

    s->patterns[5][10][ROW_FX1] = 'Y';      /* pattern 5 isn't in the song list: it doesn't count */
    s->patterns[5][10][ROW_FX1V] = 7;
    s->songlist[4][0] = 5;                  /* nor past the song's length */
    export_check("unplayed Y", s, "y");

    s->patterns[1][20][ROW_FX2] = 'Y';      /* Y05 in the second effect column: timers A and D */
    s->patterns[1][20][ROW_FX2V] = 0xF5;
    export_check("Y in a pattern", s, "ady");

    s->state[ST_TIMERS] = 2;                /* and timer B from the start */
    s->state[ST_DMAMODE] = 4;               /* MIDI out: no DMA sound */
    export_check("state $24 = 2", s, "abdy");

    s->state[ST_DMAMODE] = 3;
    s->patterns[0][63][ROW_FX1] = 'U';
    s->patterns[0][63][ROW_FX1V] = 0x16;
    export_check("STe", s, "abdely");

    /* a 26-character title and artist leave no room */
    strcpy(s->title, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    strcpy(s->artist, "abcdefghijklmnopqrstuvwxyz");
    Buf b = {0};
    const char *err = mym_save_sndh_demo(s, replay_sndh167, replay_sndh167_len, true, 0, &b);
    CHECK(err && !b.len, "a full header is refused");
    if (err) printf("ok  full header: %s\n", err);
    strcpy(s->artist, "gwEm");               /* the artist's padding then */
    export_check("long title", s, "abdely");
    mym_free(s);
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    made_up();
    examples(argv[1]);
    printf("%s\n", fails ? "FAILED" : "all ok");
    return fails != 0;
}
