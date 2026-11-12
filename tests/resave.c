/* tests/resave <in> <out.snd>: load a maxYMiser file and save it as maxYMiser 1.67 would (an SNDH with the
 * replayer assembled from gwEm's source). */
#include <stdio.h>

#include "format.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    MymSong *s = mym_new();
    const char *err = mym_load_file(s, argv[1]);
    if (err) { printf("%s: %s\n", argv[1], err); return 1; }
    Buf b = {0};
    mym_save_sndh(s, replay_sndh167, replay_sndh167_len, 1, 0, &b);
    if (!mym_write_file(argv[2], &b)) { printf("couldn't write %s\n", argv[2]); return 1; }
    printf("saved %s (%zu bytes)\n", argv[2], b.len);
    return 0;
}
