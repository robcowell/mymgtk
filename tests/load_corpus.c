/* How many files of a folder load, and why the others don't. tests/load_corpus <folder> */
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include "format.h"

int main(int argc, char **argv)
{
    DIR *d = opendir(argc > 1 ? argv[1] : ".");
    if (!d) return 1;
    struct dirent *de;
    int ok = 0, total = 0;
    struct { const char *why; int n; } reasons[32] = {0};
    int nr = 0;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.' || !strstr(de->d_name, ".sndh")) continue;
        char path[2048];
        snprintf(path, sizeof path, "%s/%s", argv[1], de->d_name);
        MymSong *s = mym_new();
        const char *err = mym_load_file(s, path);
        total++;
        if (!err) ok++;
        else {
            int i;
            for (i = 0; i < nr && strcmp(reasons[i].why, err); i++) ;
            if (i == nr && nr < 32) reasons[nr++].why = err;
            if (i < 32) reasons[i].n++;
        }
        mym_free(s);
    }
    closedir(d);
    printf("%d of %d loaded\n", ok, total);
    for (int i = 0; i < nr; i++) printf("  %4d  %s\n", reasons[i].n, reasons[i].why);
    return 0;
}
