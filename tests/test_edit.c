/* The sample editor's functions against the behaviour read from maxYMiser (docs/re/samples.md). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "edit.h"
#include "format.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static MymSong *S;

static void set(int i, const int8_t *v, uint32_t n)
{
    mym_sample_clear(S, i);
    memcpy(mym_sample(S, i), v, n);
    mym_set_sample_len(S, i, n);
}

static uint32_t len_after(MymTune t, uint32_t n)
{
    mym_sample_clear(S, 0);
    mym_set_sample_len(S, 0, n);
    mym_tune_reset();
    mym_sample_tune(S, 0, t);
    return mym_sample_len(S, 0);
}

int main(void)
{
    S = mym_new();
    /* amplify / attenuate: x or / sqrt 2 a click, rounded half up, clipped */
    int8_t all[256];
    for (int k = 0; k < 256; k++) all[k] = (int8_t)(k - 128);
    set(0, all, 256);
    mym_sample_amplify(S, 0, true);
    int bad = 0;
    for (int k = 0; k < 256; k++) {
        double x = floor((k - 128) * M_SQRT2 + 0.5);
        bad += mym_sample(S, 0)[k] != (x > 127 ? 127 : x < -128 ? -128 : x);
    }
    CHECK(!bad, "amplify: %d values differ", bad);
    set(0, all, 256);
    mym_sample_amplify(S, 0, false);
    bad = 0;
    for (int k = 0; k < 256; k++) bad += mym_sample(S, 0)[k] != floor((k - 128) / M_SQRT2 + 0.5);
    CHECK(!bad, "attenuate: %d values differ", bad);

    /* trim (mymgtk's): +-2 at the ends cut, the middle kept (zeros inside it too) */
    {
        static const int8_t T[10] = {0, 1, -2, 50, 0, -60, 2, 0, -1, 2};
        set(0, T, 10);
        uint32_t n = mym_sample_trim(S, 0);
        CHECK(n == 3 && mym_sample_len(S, 0) == 3, "trim: length %u", n);
        CHECK(mym_sample(S, 0)[0] == 50 && mym_sample(S, 0)[1] == 0 && mym_sample(S, 0)[2] == -60 && mym_sample(S, 0)[3] == 0,
              "trim: wrong bytes");
        static const int8_t R[5] = {1, 2, 3, 4, 5};
        set(0, R, 5);
        mym_sample_reverse(S, 0);
        CHECK(mym_sample(S, 0)[0] == 5 && mym_sample(S, 0)[2] == 3 && mym_sample(S, 0)[4] == 1, "reverse");
    }

    /* YMise: to the top of each YM level (those are the 16 values the editor's 4-bit loaders use too) */
    set(0, all, 256);
    mym_sample_ymise(S, 0);
    static const int8_t LEVEL[16] = {-128, -127, -126, -124, -123, -121, -118, -114, -108, -99, -86, -67, -40, 7, 82, 127};
    int distinct = 0;
    bad = 0;
    for (int k = 0; k < 256; k++) {
        int found = 0;
        for (int l = 0; l < 16; l++) found |= mym_sample(S, 0)[k] == LEVEL[l];
        bad += !found;
        distinct += k == 0 || mym_sample(S, 0)[k] != mym_sample(S, 0)[k - 1];
    }
    CHECK(!bad && distinct == 16, "YMise gives the 16 levels (%d other values, %d runs)", bad, distinct);
    int8_t once[256];
    memcpy(once, mym_sample(S, 0), 256);
    mym_sample_ymise(S, 0);
    CHECK(!memcmp(once, mym_sample(S, 0), 256), "YMise twice is YMise once");

    /* octave down: doubled, the odd bytes the floor of halfway to the next (the last to the byte past the end) */
    static const int8_t four[4] = {0, 10, -10, 127};
    set(0, four, 4);
    mym_sample_tune(S, 0, TUNE_OCT_DOWN);
    static const int8_t eight[8] = {0, 5, 10, 0, -10, 58, 127, 63};
    CHECK(mym_sample_len(S, 0) == 8 && !memcmp(mym_sample(S, 0), eight, 8), "octave down");
    mym_sample_tune(S, 0, TUNE_OCT_UP);
    CHECK(mym_sample_len(S, 0) == 4 && !memcmp(mym_sample(S, 0), four, 4), "octave up takes every other byte");
    CHECK(mym_sample(S, 0)[4] == -10, "and leaves the rest of the buffer (the byte after: %d)", mym_sample(S, 0)[4]);
    CHECK(len_after(TUNE_OCT_UP, 1) == 1 && len_after(TUNE_OCT_DOWN, 0x4000) == 0x4000, "octave limits");

    /* semitone / fine: lengths from phase 0 */
    CHECK(len_after(TUNE_SEMI_UP, 10) == 8 && len_after(TUNE_SEMI_UP, 100) == 93 && len_after(TUNE_SEMI_UP, 32767) == 30927,
          "semitone up lengths");
    CHECK(len_after(TUNE_FINE_UP, 10) == 8 && len_after(TUNE_FINE_UP, 100) == 98, "fine up lengths");
    CHECK(len_after(TUNE_SEMI_UP, 2) == 0 && len_after(TUNE_SEMI_UP, 1) == 0, "a 1 or 2 byte sample tuned up empties");
    CHECK(len_after(TUNE_SEMI_DOWN, 16) == 16 && len_after(TUNE_SEMI_DOWN, 17) == 18, "semitone down rounds down");
    CHECK(len_after(TUNE_SEMI_DOWN, 30928) > 30928 && len_after(TUNE_SEMI_DOWN, 30929) == 30929, "semitone down's limit");
    CHECK(len_after(TUNE_FINE_DOWN, 137) == 137 && len_after(TUNE_FINE_DOWN, 32531) > 32531 &&
          len_after(TUNE_FINE_DOWN, 32532) == 32532, "fine down's limits");
    /* the phase carries over from one press to the next */
    mym_tune_reset();
    set(0, all, 100);
    mym_sample_tune(S, 0, TUNE_SEMI_UP);
    set(0, all, 100);
    mym_sample_tune(S, 0, TUNE_SEMI_UP);
    int8_t second[100];
    memcpy(second, mym_sample(S, 0), 100);
    uint32_t n2 = mym_sample_len(S, 0);
    mym_tune_reset();
    set(0, all, 100);
    mym_sample_tune(S, 0, TUNE_SEMI_UP);
    CHECK(n2 != mym_sample_len(S, 0) || memcmp(second, mym_sample(S, 0), n2), "the second press starts on another phase");

    /* Len and Start: no data moves; a longer length shows what the buffer holds */
    set(1, four, 4);
    mym_sample_tune(S, 1, TUNE_OCT_DOWN);
    mym_sample_tune(S, 1, TUNE_OCT_UP);
    mym_set_sample_len(S, 1, 6);
    CHECK(mym_sample(S, 1)[4] == -10 && mym_sample(S, 1)[5] == 58, "a longer Len shows the old bytes");
    S->samplestart[1] = 2;
    CHECK(mym_sample(S, 1)[0] == -10, "Start 2 begins at the third byte");
    Buf b = {0};
    mym_save_myv(S, &b);
    CHECK(b.len > 0, "saves");
    MymSong *t = mym_new();
    CHECK(!mym_load_myv(t, b.data, b.len), "loads back");
    CHECK(mym_sample_len(t, 1) == 6 && !memcmp(mym_sample(t, 1), mym_sample(S, 1), 7),
          "the sample from its Start, and the byte after it");
    buf_free(&b);
    mym_free(t);
    mym_sample_clear(S, 1);
    CHECK(!mym_sample_len(S, 1) && !S->samplestart[1] && !mym_sample_buf(S, 1)[4], "Clr: empty, Start 0, zeroed");

    /* squish patterns: used 0, 2, 5, 7 (all different) -> 0, 1 (old 7), 2, 3 (old 5): highest into lowest hole */
    mym_free(S);
    S = mym_new();
    S->state[ST_DMAMODE] = 0;
    for (int p = 0; p < 8; p++) mym_row(S, p, 1)[ROW_NOTE] = (uint8_t)(40 + p);
    S->length = 4;
    static const int USED[4] = {0, 2, 5, 7};
    for (int e = 0; e < 4; e++) { S->songlist[e][0] = (uint8_t)USED[e]; S->songlist[e][1] = S->songlist[e][2] = 0; }
    memcpy(S->state + ST_CURPATT, S->songlist[0], 4);
    mym_squish_patterns(S);
    CHECK(S->songlist[0][0] == 0 && S->songlist[1][0] == 2 && S->songlist[2][0] == 3 && S->songlist[3][0] == 1,
          "squish: %d %d %d %d", S->songlist[0][0], S->songlist[1][0], S->songlist[2][0], S->songlist[3][0]);
    CHECK(mym_row(S, 1, 1)[ROW_NOTE] == 47 && mym_row(S, 3, 1)[ROW_NOTE] == 45 && !mym_row(S, 7, 1)[ROW_NOTE],
          "the patterns moved with them");
    /* duplicates and presets */
    mym_clear_song(S);
    S->state[ST_DMAMODE] = 0;
    S->length = 3;
    mym_row(S, 1, 5)[ROW_NOTE] = 50;
    mym_row(S, 3, 5)[ROW_NOTE] = 50;              /* 3 = 1 */
    mym_row(S, 4, 0)[ROW_NOTE] = MYM_NOTE_OFF;    /* just a note off: $FE */
    static const uint8_t L3[3][4] = {{1, 2, 4, 0}, {3, 2, 1, 0}, {1, 1, 1, 0}};
    memcpy(S->songlist, L3, sizeof L3);
    memcpy(S->state + ST_CURPATT, S->songlist[0], 4);
    mym_squish_patterns(S);
    CHECK(S->songlist[0][1] == MYM_PAT_EMPTY && S->songlist[0][2] == MYM_PAT_NOTEOFF && S->songlist[1][0] == S->songlist[0][0],
          "presets and duplicates: %02X %02X %02X / %02X", S->songlist[0][0], S->songlist[0][1], S->songlist[0][2], S->songlist[1][0]);
    CHECK(S->songlist[0][0] == 0 && mym_row(S, 0, 5)[ROW_NOTE] == 50, "and the survivor moved to 0");
    CHECK(S->songlist[0][3] == 0, "the DMA column of entries: pattern 0 there stays 0");

    /* squish sequences: a duplicate merges into the lower; a referenced empty one becomes 0; PWM isn't rewritten */
    mym_clear_voices(S);
    for (int q = 5; q <= 6; q++) { mym_seq_setword(S, q, 0, 0x0F); S->seq[q][126] = 1; }
    mym_inst(S, 1)[IN_SEQ + SEQ_VOL] = 6;
    mym_inst(S, 2)[IN_SEQ + SEQ_VOL] = 5;
    mym_inst(S, 3)[IN_SEQ + SEQ_ARP] = 9;         /* empty: the same as sequence 0 */
    mym_seq_setword(S, 12, 0, 0x100);
    mym_inst(S, 4)[IN_SEQ + SEQ_MIX] = 12;
    mym_squish_sequences(S);
    /* (6 merges into 5; then the highest into the lowest hole: 12 -> 1, 5 -> 2) */
    CHECK(mym_inst(S, 1)[IN_SEQ] == 2 && mym_inst(S, 2)[IN_SEQ] == 2 && mym_seq_word(S, 2, 0) == 0x0F,
          "duplicates into the lowest, then the gaps closed: %d %d", mym_inst(S, 1)[IN_SEQ], mym_inst(S, 2)[IN_SEQ]);
    CHECK(mym_inst(S, 3)[IN_SEQ + SEQ_ARP] == 0, "an empty sequence becomes 0");
    CHECK(mym_inst(S, 4)[IN_SEQ + SEQ_MIX] == 1 && mym_seq_word(S, 1, 0) == 0x100, "compacted: %d",
          mym_inst(S, 4)[IN_SEQ + SEQ_MIX]);
    /* a PWM field isn't rewritten (as in maxYMiser), and its sequence stays used: compaction stops there */
    mym_seq_setword(S, 40, 0, 0x7);
    mym_inst(S, 5)[IN_SEQ + SEQ_MIX] = 40;
    mym_inst(S, 5)[IN_SEQ + SEQ_PWM] = 40;
    mym_squish_sequences(S);
    CHECK(mym_inst(S, 5)[IN_SEQ + SEQ_MIX] == 3 && mym_inst(S, 5)[IN_SEQ + SEQ_PWM] == 40,
          "the mixer field moves, the PWM field doesn't: %d %d", mym_inst(S, 5)[IN_SEQ + SEQ_MIX],
          mym_inst(S, 5)[IN_SEQ + SEQ_PWM]);

    /* the generator: a ramp ends exactly; triangles split the length */
    S->seq[20][126] = 5;
    CHECK(mym_seq_generate(S, 20, 0, 0x100, 0, false, false), "ramp");
    CHECK(mym_seq_word(S, 20, 0) == 0 && mym_seq_word(S, 20, 2) == 0x80 && mym_seq_word(S, 20, 4) == 0x100, "ramp values");
    CHECK(mym_seq_generate(S, 20, 0, 0x100, 0, true, true), "modify, down");
    CHECK(mym_seq_word(S, 20, 0) == 0x100 && mym_seq_word(S, 20, 4) == 0x100, "added to what was there");
    S->seq[21][126] = 63;
    CHECK(mym_seq_generate(S, 21, 0, 0xF, 4, false, false), "triangles");
    CHECK(mym_seq_word(S, 21, 0) == 0 && mym_seq_word(S, 21, 8) == 0xF && mym_seq_word(S, 21, 15) == 0 &&
          mym_seq_word(S, 21, 31) == 0 && mym_seq_word(S, 21, 47) == 0, "15 + 16 + 16 + 16");
    S->seq[22][126] = 7;
    CHECK(!mym_seq_generate(S, 22, 0, 0xF, 4, false, false), "too short for 4 triangles: nothing");
    /* Morph: the sequences between, each from the last (remaining distance / remaining steps) */
    for (int q = 30; q <= 34; q++) S->seq[q][126] = 3;
    mym_seq_setword(S, 30, 0, 0);
    mym_seq_setword(S, 34, 0, 10);
    CHECK(mym_seq_morph(S, 34, 30) == 3, "three between");
    CHECK(mym_seq_word(S, 31, 0) == 2 && mym_seq_word(S, 32, 0) == 4 && mym_seq_word(S, 33, 0) == 7,
          "morph: %d %d %d", mym_seq_word(S, 31, 0), mym_seq_word(S, 32, 0), mym_seq_word(S, 33, 0));
    CHECK(!mym_seq_morph(S, 30, 31), "side by side: nothing (maxYMiser crashes)");
    S->seq[34][126] = 4;
    CHECK(!mym_seq_morph(S, 30, 34), "different lengths: nothing");

    /* clipboards: the mask (bit 7 = the note) and the three paste modes */
    mym_clear_song(S);
    uint8_t pats[4] = {1, 2, 3, 4};
    uint8_t *a = mym_row(S, 1, 0), *q = mym_row(S, 2, 0);
    a[0] = 50; a[1] = 3; a[2] = 5;               /* source: note, instrument, volume */
    q[0] = 0;  q[1] = 0; q[2] = 9; q[3] = 'A';   /* destination: volume and an effect */
    uint8_t buf[64][8];
    mym_clip_read(S, pats, 0, 0, 1, buf);
    mym_clip_paste(S, pats, 1, 0, 1, (const uint8_t (*)[8])buf, 0xFF, 0);
    CHECK(q[0] == 50 && q[2] == 5 && q[3] == 0, "overwrite takes every byte");
    q[0] = 0; q[1] = 0; q[2] = 9; q[3] = 'A';
    buf[0][0] = 0;                                /* no note: overlay copies only what's there */
    mym_clip_paste(S, pats, 1, 0, 1, (const uint8_t (*)[8])buf, 0xFF, 1);
    CHECK(q[1] == 3 && q[2] == 5 && q[3] == 'A', "overlay without a note keeps the effect");
    q[0] = 40; q[1] = 0; q[2] = 9;
    mym_clip_paste(S, pats, 1, 0, 1, (const uint8_t (*)[8])buf, 0xFF, 2);
    CHECK(q[1] == 0 && q[2] == 9, "underlay leaves a row with a note");
    q[0] = 0; q[1] = 0; q[2] = 9;
    mym_clip_paste(S, pats, 1, 0, 1, (const uint8_t (*)[8])buf, 0xFF, 2);
    CHECK(q[1] == 3 && q[2] == 9, "underlay fills the gaps only");
    memset(q, 0, 8);
    buf[0][0] = 50;
    mym_clip_paste(S, pats, 1, 0, 1, (const uint8_t (*)[8])buf, 0x80, 0);
    CHECK(q[0] == 50 && q[1] == 0, "mask $80: the note only");
    mym_clip_clear(S, pats, 0, 0, 1, 0x20);
    CHECK(a[0] == 50 && a[2] == 0, "cut clears the masked volume only");
    /* a DMA channel: its three bytes, the other channel left alone */
    uint8_t *d = mym_row(S, 4, 5);
    d[0] = 60; d[1] = 1; d[3] = 62; d[4] = 2;
    mym_rows_shift(S, 4, 4, 5, true);
    CHECK(d[0] == 60 && d[3] == 0 && mym_row(S, 4, 6)[3] == 62 && mym_row(S, 4, 6)[0] == 0,
          "insert on DMA channel 2 moves only its bytes");
    mym_rows_shift(S, 4, 4, 6, false);
    CHECK(d[3] == 62 && d[4] == 2, "backspace brings it back");

    /* transpose: the last instrument seen; wrap by nine octaves */
    mym_clear_song(S);
    S->state[ST_DMAMODE] = 0;
    uint8_t *r0 = mym_row(S, 1, 0), *r1 = mym_row(S, 1, 1), *r2 = mym_row(S, 1, 2);
    r0[0] = 40; r0[1] = 2; r1[0] = 42; r2[0] = 44; r2[1] = 3;
    CHECK(mym_transpose_tracks(S, pats, 1, 0, 63, 2, 1, false, 1) == 2, "instrument 2's notes (two)");
    CHECK(r0[0] == 41 && r1[0] == 43 && r2[0] == 44, "the row without a number counts as instrument 2");
    r0[0] = 127;
    mym_transpose_tracks(S, pats, 1, 0, 0, 0, 0, true, 1);
    CHECK(r0[0] == 20, "127 + 1 wraps to %d", r0[0]);
    r0[0] = 12;
    mym_transpose_tracks(S, pats, 1, 0, 0, 0, 0, true, -1);
    CHECK(r0[0] == 119, "12 - 1 wraps to %d", r0[0]);
    r0[0] = MYM_NOTE_OFF;
    CHECK(!mym_transpose_tracks(S, pats, 1, 0, 0, 0, 0, true, 1), "a note off isn't a note");

    mym_free(S);
    printf(fails ? "%d failed\n" : "edit: all passed\n", fails);
    return fails != 0;
}
