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

    mym_free(S);
    printf(fails ? "%d failed\n" : "edit: all passed\n", fails);
    return fails != 0;
}
