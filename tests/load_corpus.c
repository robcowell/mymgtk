/* How many files of a folder load, and why the others don't. tests/load_corpus <folder> */
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include <stdlib.h>

#include "format.h"

/* an MYM1 SNDH that loads: saving it with its own code block gives the same bytes after the code block
 * (state+2, the cursor row, is cleared on load) */
static int roundtrip(const char *path, MymSong *s, int *checked)
{
    FILE *f = fopen(path, "rb");
    fseek(f, 0, SEEK_END);
    size_t len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc(len);
    if (fread(d, 1, len, f) != len) len = 0;
    fclose(f);
    long inst = -1, trak = -1;
    for (size_t i = 0; i + 8 <= len; i += 2) {
        if (inst < 0 && !memcmp(d + i, "MYM1INST", 8)) inst = (long)i;
        if (trak < 0 && !memcmp(d + i, "MYM0TRAK", 8)) trak = (long)i;
    }
    int ok = 1;
    if (inst >= 0 && trak >= 0 && memmem(d, len, "MYM1DIGI", 8)) {
        (*checked)++;
        d[trak + 10] = 0;
        size_t code = (size_t)inst - 0x24;
        Buf b = {0};
        mym_save_sndh(s, d, code, 0, 0, &b);
        int trailer = len >= 14 && !memcmp(d + len - 14, "Ey up Grazey!!", 14);
        size_t want = len - (trailer ? 14 : 0);
        /* (the archive pads some files to an even length, or cuts or extends their ends after the last
         * sample: only a difference before either one ends counts) */
        size_t n = b.len < want ? b.len : want, i = code;
        while (i < n && b.data[i] == d[i]) i++;
        ok = i == n;
        if (!ok)
            printf("  round trip differs: %s at +%zu (saved %zu, file %zu)\n", strrchr(path, '/') + 1, i - code, b.len, want);
        else if (b.len != want)
            (*checked) += 1000;                   /* (counted apart: only the end differs) */
        buf_free(&b);
    }
    free(d);
    return ok;
}

int main(int argc, char **argv)
{
    DIR *d = opendir(argc > 1 ? argv[1] : ".");
    if (!d) return 1;
    struct dirent *de;
    int ok = 0, total = 0, checked = 0, same = 0;
    struct { const char *why; int n; } reasons[32] = {0};
    int nr = 0;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.' || !strstr(de->d_name, ".sndh")) continue;
        char path[2048];
        snprintf(path, sizeof path, "%s/%s", argv[1], de->d_name);
        MymSong *s = mym_new();
        const char *err = mym_load_file(s, path);
        total++;
        if (!err) { ok++; same += roundtrip(path, s, &checked); }
        else {
            int i;
            for (i = 0; i < nr && strcmp(reasons[i].why, err); i++) ;
            if (i == nr && nr < 32) reasons[nr++].why = err;
            if (i < 32 && reasons[i].n++ < 3) printf("  e.g. %s: %s\n", de->d_name, err);
        }
        mym_free(s);
    }
    closedir(d);
    printf("%d of %d loaded; of the %d MYM1 SNDHs among them, %d save back identically after the code block, "
           "%d the same but for how the archive left the file's end\n", ok, total, checked % 1000,
           same - (ok - checked % 1000) - checked / 1000, checked / 1000);
    for (int i = 0; i < nr; i++) printf("  %4d  %s\n", reasons[i].n, reasons[i].why);
    return 0;
}
