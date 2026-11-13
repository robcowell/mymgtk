/* Offline rendering (src/render.h): once through is the song's length (arrange.h's times), loops and fades add
 * up, normalising brings the peak to just under full scale, and the WAV has the frames. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "arrange.h"
#include "format.h"
#include "render.h"
#include "engine/player.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static double peak(const Render *r)
{
    uint32_t n;
    const float *b = render_samples(r, &n);
    float p = 0;
    for (uint32_t i = 0; i < 2 * n; i++) p = fmaxf(p, fabsf(b[i]));
    return p;
}

static Render *run(const MymSong *s, RenderOpts o)
{
    const char *err = NULL;
    Render *r = render_begin(s, &o, &err);
    CHECK(r, "renders: %s", err);
    if (r) while (render_step(r, 5)) {}
    return r;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "examples/1FIRST.SND";
    MymSong *s = mym_new();
    CHECK(!mym_load_file(s, path), "%s loads", path);
    double t[512], len = arr_times(s, t, 256);
    player_open(48000);

    Render *r = run(s, (RenderOpts){ .loops = 1 });
    double once = render_seconds(r);
    CHECK(fabs(once - len) < 0.5, "once through: %.2f s, the song is %.2f s", once, len);
    CHECK(!render_error(r), "no error");
    CHECK(peak(r) > 0.05, "it sounds (peak %.3f)", peak(r));
    char wav[] = "build/test_render.wav";
    CHECK(render_write_wav(r, wav), "the WAV is written");
    FILE *f = fopen(wav, "rb");
    fseek(f, 0, SEEK_END);
    uint32_t frames;
    render_samples(r, &frames);
    CHECK(ftell(f) == 44 + (long)frames * 4, "the WAV holds every frame");
    fclose(f);
    remove(wav);
    render_free(r);

    double back = len - t[s->repeat * 2];     /* (a second time through starts at the repeat position) */
    r = run(s, (RenderOpts){ .loops = 2, .fade = 3, .normalise = true });
    CHECK(fabs(render_seconds(r) - (once + back + 3)) < 0.5, "twice with a fade: %.2f s (expected %.2f)",
          render_seconds(r), once + back + 3);
    CHECK(fabs(peak(r) - 0.977) < 0.001, "normalised: peak %.4f", peak(r));
    uint32_t n;
    const float *b = render_samples(r, &n);
    CHECK(fabsf(b[2 * (n - 1)]) < 0.01f, "faded out at the end");
    render_free(r);

    mym_free(s);
    printf("test_render: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
