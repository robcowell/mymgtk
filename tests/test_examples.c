/* tests/test_examples DIR: every example song in DIR loads, and saves back byte-identical (an SNDH as
 * maxYMiser 1.67 writes it, with the file's own TIME tag). */
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include "format.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    DIR *d = opendir(argv[1]);
    if (!d) { perror(argv[1]); return 1; }
    int n = 0, bad = 0;
    for (struct dirent *e; (e = readdir(d));) {
        size_t l = strlen(e->d_name);
        if (l < 4 || strcmp(e->d_name + l - 4, ".SND")) continue;
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", argv[1], e->d_name);
        FILE *f = fopen(path, "rb");
        static uint8_t in[1 << 20];
        size_t len = fread(in, 1, sizeof in, f);
        fclose(f);
        MymSong *s = mym_new();
        const char *err = mym_load_sndh(s, in, len);
        unsigned secs = 0;
        if (len > 0xB4 && !memcmp(in + 0xAE, "TIME", 4))     /* a 16-bit word (formats.md 6.2) */
            secs = (unsigned)(in[0xB2] << 8 | in[0xB3]);
        Buf b = {0};
        if (!err) mym_save_sndh(s, replay_sndh167, replay_sndh167_len, true, secs, &b);
        bool same = !err && b.len == len && !memcmp(b.data, in, len);
        printf("%-14s %s\n", e->d_name, err ? err : same ? "ok" : "saves back different");
        bad += !same;
        n++;
        buf_free(&b);
        mym_free(s);
    }
    closedir(d);
    printf("%d examples, %d failed\n", n, bad);
    return bad || !n;
}
