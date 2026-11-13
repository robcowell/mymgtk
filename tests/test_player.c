/* The player on gwEm's example songs (third_party): plays from a position, follows, stops, jams, loops a pattern. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/player.h"
#include "engine/st.h"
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

/* MIDI out, captured */
static uint8_t mout[65536];
static int nout;
static void capture(const uint8_t *m, int n) { if (nout + n <= (int)sizeof mout) { memcpy(mout + nout, m, (size_t)n); nout += n; } }
static int count(uint8_t b) { int k = 0; for (int i = 0; i < nout; i++) k += mout[i] == b; return k; }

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
    player_note(MYM_NOTE_OFF, 0, 0);           /* its key let go */
    level(0.2);
    l = level(0.3);
    CHECK(l < 0.002, "a note off stops it (%.4f)", l);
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
    /* the song as the player loads it (patterns unpacked, all sequences) plays as the packed .MYS does: the same
     * YM writes, cycle for cycle */
    {
        static char a[1 << 20], b[1 << 20];
        snprintf(p, sizeof p, "%sEXAMPLE3.MYS", dir);
        uint8_t *mys = slurp(p, &n);
        size_t mysn = n;
        snprintf(p, sizeof p, "%sEXAMPLE3.MYV", dir);
        uint8_t *myv = slurp(p, &n);
        size_t myvn = n;
        MymSong *x = mym_new();
        mym_load_mys(x, mys, mysn);
        mym_load_myv(x, myv, myvn);
        FILE *f = fmemopen(a, sizeof a, "w");
        CHECK(!player_play(x, 0, false), "example 3 plays");
        st_trace(f);
        level(3);
        st_trace(NULL);
        fclose(f);
        extern const unsigned char replay_bin167[];
        extern const unsigned int replay_bin167_len;
        st_open(48000);
        st_load(replay_bin167, replay_bin167_len, myv, myvn, mys, mysn);
        st_set_rate(50);
        st_call(REPLAY_INIT, 0, 0, 0);
        st_ticking(true);
        f = fmemopen(b, sizeof b, "w");
        st_trace(f);
        for (int i = 0; i < 30; i++) st_render(buf, 4800);
        st_trace(NULL);
        fclose(f);
        /* the same writes, and the same gaps between them within a call (across calls they differ by up to a few
         * hundred cycles: reading an unpacked row takes another time than a packed one, as in maxYMiser's editor,
         * which plays its unpacked patterns too) */
        int same = 0, gaps = 0, lines = 0;
        long long pa_c = -1, pb_c = -1;
        for (char *pa = a, *pb = b; *pa && *pb; lines++) {
            long long ca, cb;
            int ra, va, rb, vb;
            sscanf(pa, "%lld %d %d", &ca, &ra, &va);
            sscanf(pb, "%lld %d %d", &cb, &rb, &vb);
            same += ra == rb && va == vb;
            gaps += pa_c < 0 || ca - pa_c == cb - pb_c || ca - pa_c > 20000;
            pa_c = ca;
            pb_c = cb;
            pa = strchr(pa, '\n') + 1;
            pb = strchr(pb, '\n') + 1;
        }
        CHECK(lines > 1000 && same == lines && gaps >= lines - 2,
              "unpacked and packed play the same: %d of %d writes, %d gaps", same, lines, gaps);
        mym_free(x);
    }
    /* edits reach the replayer as it plays: a silent pattern gets notes, then a volume sequence goes to 0 */
    {
        MymSong *x = mym_new();
        snprintf(p, sizeof p, "%sEXAMPLE1.MYV", dir);
        d = slurp(p, &n);
        mym_load_myv(x, d, n);
        x->songlist[0][0] = 5;
        x->songlist[0][1] = x->songlist[0][2] = x->songlist[0][3] = MYM_PAT_EMPTY;
        memcpy(x->state + ST_CURPATT, x->songlist[0], 4);
        CHECK(!player_play(x, 0, true), "plays an empty pattern");
        level(0.5);
        l = level(0.5);
        CHECK(l < 0.002, "silent: %.4f", l);
        for (int r = 0; r < 64; r += 4) {
            mym_row(x, 5, r)[ROW_NOTE] = 12 * 5;
            mym_row(x, 5, r)[ROW_INST] = 1;
        }
        CHECK(player_update(x), "the pattern edit goes in live");
        l = level(2);
        CHECK(l > 0.02, "the notes play: %.4f", l);
        uint8_t vs = mym_inst(x, 1)[IN_SEQ + SEQ_VOL];
        for (int k = 0; k < MYM_SEQSTEPS; k++) mym_seq_setword(x, vs, k, 0);
        CHECK(player_update(x), "the sequence edit goes in live");
        level(0.3);
        l = level(1);
        CHECK(l < 0.002, "its volume sequence is 0 now: %.4f", l);
        mym_set_sample_len(x, 0, mym_sample_len(x, 0) + 1);
        CHECK(!player_update(x), "a sample's length can't change live");
        mym_set_sample_len(x, 0, mym_sample_len(x, 0) - 1);
        mym_free(x);
    }
    /* MIDI out: start, a clock of 6 a row (speed 6 at 50 Hz: 50 a second), stop */
    {
        MymSong *x = mym_new();
        snprintf(p, sizeof p, "%sEXAMPLE1.MYV", dir); d = slurp(p, &n); mym_load_myv(x, d, n);
        snprintf(p, sizeof p, "%sEXAMPLE1.MYS", dir); d = slurp(p, &n); mym_load_mys(x, d, n);
        x->state[ST_SPEED] = 6;
        player_set_midi_out(capture);
        nout = 0;
        CHECK(!player_play(x, 0, false), "plays");
        level(1);
        CHECK(nout && mout[0] == 0xFA, "FA first");
        nout = 0;
        level(2);
        int c = count(0xF8);
        CHECK(c >= 98 && c <= 102, "%d clocks in 2 s at 6 per row, 50 rows... (100 expected)", c);
        x->state[ST_SPEED] = 4;                   /* 6/4: 1, 2, 1, 2 ... */
        player_sync(x);
        nout = 0;
        level(2);
        c = count(0xF8);
        CHECK(c >= 148 && c <= 152, "speed 4: %d clocks in 2 s (150)", c);
        nout = 0;
        player_stop();
        CHECK(nout >= 1 && mout[0] == 0xFC, "FC on stop");
        level(1);
        CHECK(!count(0xF8), "no clock while stopped");
        /* DMA "mid": the STe channels' notes out, legato without a sample */
        mym_clear_song(x);
        x->state[ST_DMAMODE] = 4;
        x->state[0x2B] = 5;                       /* DMA 1 on MIDI channel 6 */
        x->state[ST_SPEED] = 6;
        uint8_t *r = mym_row(x, 9, 0);
        r[DROW_NOTE1] = 60; r[DROW_SAMPLE1] = 1;
        mym_row(x, 9, 8)[DROW_NOTE1] = 64;            /* no sample: the sample stays set: off then on */
        mym_row(x, 9, 16)[DROW_NOTE1] = MYM_NOTE_OFF;
        mym_row(x, 9, 24)[DROW_NOTE1] = 67;           /* after a note off: legato (on, then off) */
        mym_row(x, 9, 32)[DROW_NOTE1] = 69;
        memset(x->songlist[0], 0xFF, 4);
        x->songlist[0][3] = 9;
        memcpy(x->state + ST_CURPATT, x->songlist[0], 4);
        nout = 0;
        CHECK(!player_play(x, 0, true), "plays the DMA track");
        level(5);
        player_stop();
        /* the channel-6 messages in order */
        char seen[512] = "";
        for (int i = 0; i + 2 < nout; i++)
            if (mout[i] == 0x95) {
                char t[16];
                snprintf(t, sizeof t, "%d/%d ", mout[i + 1], mout[i + 2]);
                if (strlen(seen) + strlen(t) < sizeof seen) strcat(seen, t);
                i += 2;
            }
        /* (with a sample, off then on; after the note-off row (note 1) legato: on, then off) */
        static const char *want = "0/0 60/127 60/0 64/127 64/0 67/127 1/0 69/127 67/0 ";
        CHECK(!strncmp(seen, want, strlen(want)),
              "note out: %s", seen);
        player_set_midi_out(NULL);
        mym_free(x);
    }
    CHECK(!player_error()[0], "no crash: %s", player_error());
    printf(fails ? "%d failed\n" : "player: all passed\n", fails);
    return fails != 0;
}
