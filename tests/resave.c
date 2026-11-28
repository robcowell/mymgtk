/* tests/resave [--demo] <in> [<in.MYV>] <out.snd>: load a maxYMiser file (or a .MYS and its .MYV) and save it as
 * maxYMiser 1.67 would (an SNDH with the replayer assembled from gwEm's source). --demo: Export SNDH for Demos
 * instead (the same file with an SNDH FLAG tag in the header's padding: sndhflag.h, formats.md 6.6). */
#include <stdio.h>
#include <string.h>

#include "sndhflag.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

int main(int argc, char **argv)
{
    bool demo = argc > 1 && !strcmp(argv[1], "--demo");
    if (demo) { argc--; argv++; }
    if (argc < 3 || argc > 4) { fprintf(stderr, "usage: resave [--demo] IN [IN.MYV] OUT.SND\n"); return 2; }
    MymSong *s = mym_new();
    for (int i = 1; i < argc - 1; i++) {
        const char *err = mym_load_file(s, argv[i]);
        if (err) { printf("%s: %s\n", argv[i], err); return 1; }
    }
    const char *out = argv[argc - 1];
    Buf b = {0};
    char flags[MYM_SNDH_FLAGS_MAX] = "";
    if (demo) {
        mym_sndh_flags(s, flags);
        const char *err = mym_save_sndh_demo(s, replay_sndh167, replay_sndh167_len, 1, 0, &b);
        if (err) { printf("%s: %s\n", out, err); return 1; }
    } else
        mym_save_sndh(s, replay_sndh167, replay_sndh167_len, 1, 0, &b);
    if (!mym_write_file(out, &b)) { printf("couldn't write %s\n", out); return 1; }
    printf("saved %s (%zu bytes)%s%s\n", out, b.len, demo ? ", FLAG~" : "", flags);
    return 0;
}
