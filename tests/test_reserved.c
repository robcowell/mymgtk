/* The instrument record's reserved bytes (22-31, 42-47, 56-63: formats.md 3.1) don't change what the replayer
 * does: every song given here plays with the same YM writes (cycle for cycle) and the same output with those
 * bytes scrambled as with them zeroed. ymonkey keeps its instrument recipes there (docs/ymonkey.md). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/player.h"
#include "engine/st.h"
#include "format.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const int reserved[][2] = { { 22, 32 }, { 42, 48 }, { 56, 64 } };

static void fill(MymSong *s, unsigned seed)
{
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        for (int r = 0; r < 3; r++)
            for (int b = reserved[r][0]; b < reserved[r][1]; b++) {
                seed = seed * 1103515245u + 12345u;
                s->inst[i][b] = seed ? (uint8_t)(seed >> 16) : 0;
            }
}

#define SECONDS 20
#define FRAMES (48000 * SECONDS)
static float outa[2 * FRAMES], outb[2 * FRAMES];
static char tra[8 << 20], trb[8 << 20];

static void run(const MymSong *s, float *out, char *tr, size_t trn)
{
    FILE *f = fmemopen(tr, trn, "w");
    if (player_play(s, 0, false)) { CHECK(0, "plays: %s", player_error()); fclose(f); return; }
    st_trace(f);
    for (int done = 0; done < FRAMES; done += 4800) player_render(out + 2 * done, 4800);
    st_trace(NULL);
    fclose(f);
    player_stop();
}

int main(int argc, char **argv)
{
    player_open(48000);
    for (int a = 1; a < argc; a++) {
        MymSong *s = mym_new();
        const char *e = mym_load_file(s, argv[a]);
        if (e) { CHECK(0, "%s loads: %s", argv[a], e); continue; }
        fill(s, 0);
        memset(tra, 0, sizeof tra);
        run(s, outa, tra, sizeof tra);
        fill(s, 0x5eed0000u + (unsigned)a);
        memset(trb, 0, sizeof trb);
        run(s, outb, trb, sizeof trb);
        size_t n = strlen(tra);
        CHECK(n > 1000, "%s writes to the YM (%zu bytes of trace)", argv[a], n);
        CHECK(!strcmp(tra, trb), "%s: the same YM writes with the reserved bytes set", argv[a]);
        CHECK(!memcmp(outa, outb, sizeof outa), "%s: the same sound with the reserved bytes set", argv[a]);
        mym_free(s);
    }
    printf("test_reserved: %d songs, %s\n", argc - 1, fails ? "FAILED" : "ok");
    return fails != 0;
}
