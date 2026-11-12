/* Plays a .MYS/.MYV pair through gwEm's replayer on the emulated ST into a WAV (16-bit stereo):
 *   play_wav REPLAY.BIN SONG.MYV SONG.MYS SECONDS OUT.WAV [TC_HZ] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/st.h"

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

static void le32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void le16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

int main(int argc, char **argv)
{
    if (argc < 6) { fprintf(stderr, "usage: play_wav REPLAY.BIN SONG.MYV SONG.MYS SECONDS OUT.WAV [TC_HZ]\n"); return 2; }
    size_t rl, vl, sl;
    uint8_t *r = slurp(argv[1], &rl), *v = slurp(argv[2], &vl), *s = slurp(argv[3], &sl);
    const uint32_t rate = getenv("MYM_RATE") ? (uint32_t)atoi(getenv("MYM_RATE")) : 48000;
    st_open(rate);
    const char *err = st_load(r, rl, v, vl, s, sl);
    if (err) { fprintf(stderr, "%s\n", err); return 1; }
    int tc = argc > 6 ? atoi(argv[6]) : st_ram()[st_song_addr() + 8 + 0x0E];
    st_set_rate(tc);
    if (getenv("MYM_TRACE")) st_trace(fopen(getenv("MYM_TRACE"), "w"));
    if (!st_call(REPLAY_INIT, 0, 0, 0)) { fprintf(stderr, "init: %s\n", st_crash()); return 1; }
    st_ticking(true);
    int frames = (int)(atof(argv[4]) * rate);
    FILE *f = fopen(argv[5], "wb");
    fwrite("RIFF", 1, 4, f); le32(f, 36 + (uint32_t)frames * 4); fwrite("WAVEfmt ", 1, 8, f);
    le32(f, 16); le16(f, 1); le16(f, 2); le32(f, rate); le32(f, rate * 4); le16(f, 4); le16(f, 16);
    fwrite("data", 1, 4, f); le32(f, (uint32_t)frames * 4);
    static float buf[2 * 4800];
    double sum = 0, dc = 0;
    long n = 0;
    for (int done = 0; done < frames; done += 4800) {
        int k = frames - done < 4800 ? frames - done : 4800;
        st_render(buf, k);
        for (int i = 0; i < 2 * k; i++) {
            float x = buf[i];
            dc += x; n++;
            int16_t q = (int16_t)lrintf(fmaxf(-1, fminf(1, x)) * 32767);
            le16(f, (uint16_t)q);
        }
    }
    fclose(f);
    dc /= (double)n;
    /* the level about its mean: is anything playing? */
    st_render(buf, 4800);
    for (int i = 0; i < 2 * 4800; i++) sum += (buf[i] - dc) * (buf[i] - dc);
    printf("TC %d Hz, %d frames, rms %.4f, %llu cycles, crash: %s\n", tc, frames, sqrt(sum / 9600),
           (unsigned long long)st_cycles(), st_crash()[0] ? st_crash() : "none");
    return st_crash()[0] != 0;
}
