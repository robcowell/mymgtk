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
        /* as maxYMiser's first versions saved it (no INST/TRAK/DIGI tags): found through the replayer's
         * pointers, the same song (format.c load_untagged) */
        static uint8_t old[1 << 20];
        memcpy(old, in, len);
        for (size_t i = 0; i + 8 <= len; i++)
            if (!memcmp(old + i, "MYM1INST", 8) || !memcmp(old + i, "MYM0TRAK", 8) || !memcmp(old + i, "MYM1DIGI", 8))
                memset(old + i, 0, 8);
        MymSong *t = mym_new();
        const char *err2 = mym_load_sndh(t, old, len);
        bool same2 = !err2 && !memcmp(t->patterns, s->patterns, sizeof s->patterns) &&
                     !memcmp(t->inst, s->inst, sizeof s->inst) && !memcmp(t->seq, s->seq, sizeof s->seq) &&
                     !memcmp(t->songlist, s->songlist, sizeof s->songlist) && t->length == s->length &&
                     !memcmp(t->digimem, s->digimem, MYM_DIGIMEM) && !memcmp(t->state + 3, s->state + 3, 61);
        if (!same2) printf("%-14s untagged: %s\n", e->d_name, err2 ? err2 : "loads differently");
        same = same && same2;
        mym_free(t);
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
