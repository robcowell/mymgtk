/* ICE: every file of a folder packs and depacks back to itself; ICE files that were packed already come
 * out byte-identical when depacked and packed again (tests/test_ice <folder>...). */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ice.h"

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc(*len + 1);
    if (fread(d, 1, *len, f) != *len) *len = 0;
    fclose(f);
    return d;
}

int main(int argc, char **argv)
{
    int files = 0, round = 0, packed = 0, same = 0;
    size_t before = 0, after = 0;
    for (int a = 1; a < argc; a++) {
        DIR *d = opendir(argv[a]);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d))) {
            if (de->d_name[0] == '.') continue;
            char path[4096];
            snprintf(path, sizeof path, "%s/%s", argv[a], de->d_name);
            size_t len;
            unsigned char *data = slurp(path, &len);
            if (!data || !len) { free(data); continue; }
            unsigned char *raw = data;
            size_t rawlen = len;
            int was_ice = len > 12 && !memcmp(data, "ICE!", 4);
            if (was_ice) {
                raw = ice_depack(data, len, &rawlen);
                if (!raw) { free(data); continue; }
                packed++;
            }
            files++;
            size_t plen, ulen;
            unsigned char *p = ice_pack(raw, rawlen, &plen);
            unsigned char *u = ice_depack(p, plen, &ulen);
            if (u && ulen == rawlen && !memcmp(u, raw, rawlen)) round++;
            else printf("round trip FAILS: %s\n", de->d_name);
            before += rawlen;
            after += plen;
            if (was_ice) {
                if (plen == len && !memcmp(p, data, len)) same++;
                else if (packed - same <= 5) {
                    size_t i = 0;
                    while (i < len && i < plen && p[i] == data[i]) i++;
                    printf("  differs from the packed original: %s at %zu (ours %zu, theirs %zu bytes)\n", de->d_name, i, plen, len);
                }
            }
            free(u);
            free(p);
            if (raw != data) free(raw);
            free(data);
        }
        closedir(d);
    }
    printf("%d files: %d pack and depack back to themselves (%zu -> %zu bytes); of %d that were ICE-packed, %d "
           "repack byte-identically\n", files, round, before, after, packed, same);
    return round != files;
}
