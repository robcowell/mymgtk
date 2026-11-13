/* ymonkey's arrangement (src/arrange.h) and piano roll (src/roll.h) layers: what they read from the songs given
 * (every pattern back to its bytes unedited), and the edits on a song built here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arrange.h"
#include "format.h"
#include "roll.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static MymSong *S;

/* every pattern of a song as notes and back: the same bytes; every song list cell is in a lane */
static void round_trip(const char *path)
{
    MymSong *s = mym_new();
    const char *e = mym_load_file(s, path);
    if (e) { CHECK(0, "%s loads: %s", path, e); mym_free(s); return; }
    MymSong *c = mym_new();
    mym_copy(c, s);
    static Roll r;
    int notes = 0;
    bool dma[256] = {0};
    for (int p = 0; p < arr_length(s); p++)
        if (s->songlist[p][3] < MYM_REAL_PATTERNS) dma[s->songlist[p][3]] = true;
    for (int p = 0; p < MYM_REAL_PATTERNS; p++) {
        if (dma[p]) { roll_read_dma(c, p, &r); roll_write_dma(c, p, &r); }
        else { roll_read(c, p, &r); notes += r.nnotes; roll_write(c, p, &r); }
        CHECK(!memcmp(c->patterns[p], s->patterns[p], sizeof s->patterns[p]), "%s: pattern %d back as it was", path, p);
    }
    CHECK(notes > 0, "%s has notes", path);
    double times[512];
    double total = arr_times(s, times, 256);
    CHECK(total > 1 && total < 3600, "%s: %.1f s once through", path, total);
    for (int p = 1; p < arr_length(s); p++)
        CHECK(times[p * 2] >= times[p * 2 - 2], "%s: position %d starts after %d", path, p, p - 1);
    printf("  %s: %d notes, %d positions, %.1f s\n", path, notes, arr_length(s), total);
    mym_free(c);
    mym_free(s);
}

static void song(void)
{
    mym_clear_song(S);
    mym_clear_voices(S);
    S->state[ST_SPEED] = 6;
    S->state[ST_TCHZ] = 50;
    S->length = 2;
    S->repeat = 1;
    memset(S->songlist, 0, sizeof S->songlist);
    uint8_t e0[4] = { 0, 1, MYM_PAT_EMPTY, MYM_PAT_EMPTY }, e1[4] = { 0, 2, MYM_PAT_EMPTY, MYM_PAT_EMPTY };
    memcpy(S->songlist[0], e0, 4);
    memcpy(S->songlist[1], e1, 4);
    mym_row(S, 0, 0)[ROW_NOTE] = 12 * 5;
    mym_row(S, 0, 0)[ROW_INST] = 1;
    mym_row(S, 1, 0)[ROW_NOTE] = 12 * 4;
    mym_row(S, 2, 4)[ROW_NOTE] = 12 * 4 + 7;
}

int main(int argc, char **argv)
{
    S = mym_new();
    for (int a = 1; a < argc; a++) round_trip(argv[a]);

    /* times: 64 rows of 6 ticks at 50 Hz = 7.68 s a position; a B on row 31 halves one; S changes the speed */
    song();
    double t[8];
    CHECK(arr_times(S, t, 4) == 7.68 * 2, "two positions, %.2f s", arr_times(S, t, 4));
    mym_row(S, 1, 31)[ROW_FX2] = 'B';
    CHECK(arr_rows(S, 0) == 32 && arr_rows(S, 1) == 64, "B ends position 0 after row 31 (%d rows)", arr_rows(S, 0));
    CHECK(arr_times(S, t, 4) == 7.68 * 1.5, "%.2f s", arr_times(S, t, 4));
    mym_row(S, 1, 31)[ROW_FX2] = 0;
    mym_row(S, 0, 32)[ROW_FX1] = 'S';
    mym_row(S, 0, 32)[ROW_FX1V] = 3;
    CHECK(arr_speed_at(S, 1) == 3, "the speed after an S3: %d", arr_speed_at(S, 1));
    CHECK(arr_row_time(S, 0, 40, 0) == (32 * 6 + 8 * 3) / 50.0, "row 40 at %.3f s", arr_row_time(S, 0, 40, 0));
    S->songlist[1][2] = MYM_PAT_LOOP;
    CHECK(!arr_skipped(S, 1), "$FD at the last position plays");
    arr_insert_pos(S, 2);
    CHECK(arr_skipped(S, 1) && arr_times(S, t, 4) > 0 && t[3] == 0, "$FD in the middle is skipped");

    /* positions */
    song();
    CHECK(arr_insert_pos(S, 0) && S->length == 3 && S->repeat == 2, "insert before: length %d, repeat %d", S->length, S->repeat);
    CHECK(S->songlist[0][0] == MYM_PAT_EMPTY && S->songlist[1][1] == 1, "an empty position in front");
    CHECK(arr_delete_pos(S, 0) && S->length == 2 && S->repeat == 1, "delete it: repeat %d", S->repeat);
    CHECK(arr_copy_pos(S, 1, 2, true) && S->songlist[2][1] == 2 && arr_uses(S, 2) == 2, "a linked copy");
    CHECK(arr_copy_pos(S, 1, 3, false) && S->songlist[3][1] != 2 && S->songlist[3][0] != 0 &&
          S->songlist[3][0] != S->songlist[3][1], "a copy with new patterns (%d %d)", S->songlist[3][0], S->songlist[3][1]);
    CHECK(!memcmp(S->patterns[S->songlist[3][1]], S->patterns[2], sizeof S->patterns[0]), "holding the same rows");
    CHECK(arr_move_pos(S, 1, 3) && S->repeat == 3 && S->songlist[3][1] == 2, "move the loop position: repeat %d", S->repeat);
    for (int k = 0; k < 4; k++) arr_delete_pos(S, 0);
    CHECK(S->length == 1, "the last position stays");

    /* clips */
    song();
    CHECK(!arr_place(S, 0, 0, 3, 0, true, true), "a YM clip doesn't go in the DMA lane");
    CHECK(arr_place(S, 1, 0, 2, 0, false, false) && S->songlist[0][1] == MYM_PAT_EMPTY && S->songlist[0][2] == 1, "move B to C");
    CHECK(arr_place(S, 0, 0, 0, 4, true, true) && S->length == 5 && S->songlist[4][0] == 0 &&
          S->songlist[3][0] == MYM_PAT_EMPTY, "a linked copy past the end grows the song with gaps");
    CHECK(arr_uses(S, 0) == 3, "pattern 0 played 3 times");
    CHECK(arr_transpose(S, 0, 4, 2, false) == 1 && S->songlist[4][0] != 0 && mym_row(S, S->songlist[4][0], 0)[0] == 62 &&
          mym_row(S, 0, 0)[0] == 60, "transpose one clip: made unique");
    CHECK(arr_transpose(S, 0, 0, -12, true) == 1 && mym_row(S, 0, 0)[0] == 48 && S->songlist[1][0] == 0, "or every copy");
    CHECK(arr_set_new(S, 2, 1) && mym_pattern_empty(S, S->songlist[1][2]), "a new clip");

    /* the roll's edits */
    song();
    static Roll r;
    roll_read(S, 2, &r);
    CHECK(r.nnotes == 1 && r.notes[0].start == 4 && r.notes[0].len == 60, "held to the end");
    int i = roll_add(&r, 8, 4, 12 * 5, 2);
    CHECK(r.nnotes == 2 && i == 1 && r.notes[0].len == 4, "a note after cuts the first");
    roll_set_fx(&r.notes[1], RFX_CHORD, CHORD_MINOR);
    roll_write(S, 2, &r);
    CHECK(mym_row(S, 2, 8)[ROW_NOTE] == 60 && mym_row(S, 2, 8)[ROW_FX1] == 'X' && mym_row(S, 2, 12)[ROW_NOTE] == MYM_NOTE_OFF,
          "written with an X and a note off");
    int kind;
    roll_read(S, 2, &r);
    CHECK(roll_fx(&r.notes[1], &kind) == RFX_CHORD && kind == CHORD_MINOR, "read back as a minor chord");
    CHECK(roll_instrument(&r, 1) == 2 && roll_instrument(&r, 0) == 0, "instruments %d %d", roll_instrument(&r, 1), roll_instrument(&r, 0));
    mym_row(S, 2, 30)[ROW_VOL] = 5;            /* a volume change on its own */
    roll_read(S, 2, &r);
    r.notes[1].start = 40;                     /* move the second note */
    roll_write(S, 2, &r);
    CHECK(mym_row(S, 2, 30)[ROW_VOL] == 5 && mym_row(S, 2, 8)[ROW_NOTE] == MYM_NOTE_OFF && mym_row(S, 2, 40)[ROW_NOTE] == 60 &&
          mym_row(S, 2, 44)[ROW_NOTE] == MYM_NOTE_OFF && mym_row(S, 2, 12)[ROW_NOTE] == 0,
          "the other row stays, the note and its note off move (the first keeps its own)");
    roll_read(S, 2, &r);
    CHECK(r.notes[0].len == 4 && r.notes[0].off && r.notes[1].len == 4, "lengths %d %d", r.notes[0].len, r.notes[1].len);

    printf("test_arrange: %s\n", fails ? "FAILED" : "ok");
    mym_free(S);
    return fails != 0;
}
