/* tests/tomys <in> <out.MYS> <out.MYV>: any file maxYMiser loads, saved as a .MYS/.MYV pair; prints the TC rate */
#include <stdio.h>

#include "format.h"

int main(int argc, char **argv)
{
    if (argc != 4) { fprintf(stderr, "usage: tomys IN OUT.MYS OUT.MYV\n"); return 2; }
    static MymSong s;
    const char *err = mym_load_file(&s, argv[1]);
    if (err) { fprintf(stderr, "%s: %s\n", argv[1], err); return 1; }
    Buf a = {0}, b = {0};
    mym_save_mys(&s, &a);
    mym_save_myv(&s, &b);
    if (!mym_write_file(argv[2], &a) || !mym_write_file(argv[3], &b)) return 1;
    printf("%d\n", s.state[ST_TCHZ]);
    return 0;
}
