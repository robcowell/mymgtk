/* Loading maxYMiser's files: the release's examples (MYMGTK_ORIG: the unpacked MYM_V167 folder). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "format.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void one(const char *dir, const char *name, int expect_ok)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    MymSong *s = mym_new();
    const char *err = mym_load_file(s, path);
    CHECK(!err == expect_ok, "%s: %s", name, err ? err : "loaded");
    if (!err) {
        int used = mym_pattern_used_max(s);
        int notes = 0;
        for (int p = 0; p <= used; p++)
            for (int r = 0; r < MYM_ROWS; r++)
                notes += mym_row(s, p, r)[ROW_NOTE] >= MYM_NOTE_C0;
        for (int i = 0; i < MYM_SAMPLES; i++)
            CHECK(s->samplelen[i] == (unsigned)(s->digiparams[i][0] << 8 | s->digiparams[i][1]), "%s sample %d", name, i);
        printf("ok  %-24s length %3d, patterns %3d, %5d notes, title '%s'\n", name, s->length, used + 1, notes, s->title);
    }
    mym_free(s);
}

int main(void)
{
    const char *dir = getenv("MYMGTK_ORIG");
    if (!dir) {
        printf("skipped: set MYMGTK_ORIG to the unpacked MYM_V167 folder\n");
        return 0;
    }
    const char *tunes[] = {"TUNES/CHP4CASH.SND", "TUNES/TRANS_Y.SND", "TUNES/PWMWVJAM.SND", "TUNES/SEQUENCE.SND",
                           "TUNES/FMERGENC.SND", "SOURCE/TEST_STE.SND", "SOURCE/EXAMPLE1.MYS", "SOURCE/EXAMPLE1.MYV",
                           "SOURCE/EXAMPLE2.MYS", "SOURCE/EXAMPLE2.MYV", "SOURCE/EXAMPLE3.MYS", "SOURCE/EXAMPLE3.MYV"};
    for (size_t i = 0; i < sizeof tunes / sizeof *tunes; i++)
        one(dir, tunes[i], 1);
    one(dir, "SOURCE/MULTSNDH.SND", 0);        /* hand-built from the binary replayer: not an editor file */
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails != 0;
}
