/* maxYMiser's files: the release's examples load, and save back byte for byte (MYMGTK_ORIG: the unpacked
 * MYM_V167 folder). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "format.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *dir, const char *name, size_t *len)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(*len);
    if (fread(d, 1, *len, f) != *len) *len = 0;
    fclose(f);
    return d;
}

static size_t first_diff(const uint8_t *a, size_t al, const uint8_t *b, size_t bl)
{
    size_t n = al < bl ? al : bl;
    for (size_t i = 0; i < n; i++)
        if (a[i] != b[i]) return i;
    return al == bl ? (size_t)-1 : n;
}

static long find(const uint8_t *d, size_t len, const char *tag)
{
    for (size_t i = 0; i + 8 <= len; i += 2)
        if (!memcmp(d + i, tag, 8)) return (long)i;
    return -1;
}

/* .MYS: load, save, compare */
static void mys(const char *dir, const char *name)
{
    size_t len;
    uint8_t *d = slurp(dir, name, &len);
    MymSong *s = mym_new();
    CHECK(!mym_load_mys(s, d, len), "%s loads", name);
    d[8 + 2] = 0;                                 /* (the editor clears state+2, its cursor row, on load) */
    Buf b = {0};
    mym_save_mys(s, &b);
    size_t at = first_diff(b.data, b.len, d, len);
    CHECK(at == (size_t)-1, "%s: saved %zu bytes, file %zu, first difference at %zu", name, b.len, len, at);
    if (at == (size_t)-1) printf("ok  %s saves identically (%zu bytes)\n", name, len);
    buf_free(&b);
    mym_free(s);
    free(d);
}

/* .MYV: with the sequence count the file has (EXAMPLE1/2 were saved with another song loaded: formats.md 3.4) */
static void myv(const char *dir, const char *name, int rule_holds)
{
    size_t len;
    uint8_t *d = slurp(dir, name, &len);
    MymSong *s = mym_new();
    CHECK(!mym_load_myv(s, d, len), "%s loads", name);
    int nseq = (int)((find(d, len, "MYM1DIGI") - 0x848) / 128);
    Buf b = {0};
    mym_save_myv_n(s, &b, nseq);
    size_t at = first_diff(b.data, b.len, d, len);
    CHECK(at == (size_t)-1, "%s: saved %zu bytes, file %zu, first difference at %zu", name, b.len, len, at);
    if (at == (size_t)-1) printf("ok  %s saves identically (%zu bytes, %d sequences)\n", name, len, nseq);
    buf_free(&b);
    mym_free(s);
    free(d);
    (void)rule_holds;
}

/* an SNDH saved by the editor: everything after the code block is the editor's, and comes out the same;
 * the sequence and pattern counts follow the editor's rules */
static void sndh(const char *dir, const char *name)
{
    size_t len;
    uint8_t *d = slurp(dir, name, &len);
    MymSong *s = mym_new();
    const char *err = mym_load_sndh(s, d, len);
    CHECK(!err, "%s loads: %s", name, err ? err : "");
    long inst = find(d, len, "MYM1INST");
    d[find(d, len, "MYM0TRAK") + 8 + 2] = 0;      /* (state+2 is cleared on load, as in .MYS) */
    size_t code = (size_t)inst - 0x24;            /* the code block, then trakerdatapoint, then 8 pointers */
    Buf b = {0};
    mym_save_sndh(s, d, code, 0, 0, &b);          /* (the older editors wrote no trailer) */
    size_t at = first_diff(b.data + code, b.len - code, d + code, len - code);
    CHECK(at == (size_t)-1, "%s: data after the code block differs at +%zu (saved %zu, file %zu)", name, at, b.len, len);
    /* and the header tags we write match what the editor wrote */
    size_t h = first_diff(b.data, 0xBA, d, 0xBA);
    CHECK(h == (size_t)-1, "%s: header tags differ at %zu", name, h);
    if (at == (size_t)-1 && h == (size_t)-1) printf("ok  %s saves identically (%zu bytes after its %zu-byte code block)\n", name, len - code, code);
    buf_free(&b);
    mym_free(s);
    free(d);
}

int main(void)
{
    const char *dir = getenv("MYMGTK_ORIG");
    if (!dir) {
        printf("skipped: set MYMGTK_ORIG to the unpacked MYM_V167 folder\n");
        return 0;
    }
    mys(dir, "SOURCE/EXAMPLE1.MYS");
    mys(dir, "SOURCE/EXAMPLE2.MYS");
    mys(dir, "SOURCE/EXAMPLE3.MYS");
    myv(dir, "SOURCE/EXAMPLE1.MYV", 0);
    myv(dir, "SOURCE/EXAMPLE2.MYV", 0);
    myv(dir, "SOURCE/EXAMPLE3.MYV", 1);
    const char *tunes[] = {"TUNES/CHP4CASH.SND", "TUNES/TRANS_Y.SND", "TUNES/PWMWVJAM.SND", "TUNES/SEQUENCE.SND",
                           "TUNES/FMERGENC.SND", "SOURCE/TEST_STE.SND"};
    for (size_t i = 0; i < sizeof tunes / sizeof *tunes; i++)
        sndh(dir, tunes[i]);
    /* the sequence-count rule on EXAMPLE3 (whose song and voices were saved together) */
    {
        size_t l1, l2;
        uint8_t *a = slurp(dir, "SOURCE/EXAMPLE3.MYS", &l1), *b = slurp(dir, "SOURCE/EXAMPLE3.MYV", &l2);
        MymSong *s = mym_new();
        mym_load_mys(s, a, l1);
        mym_load_myv(s, b, l2);
        Buf o = {0};
        mym_save_myv(s, &o);
        CHECK(o.len == l2 && !memcmp(o.data, b, l2), "EXAMPLE3.MYV with the editor's sequence count (%d)", mym_used_sequences(s));
        if (o.len == l2 && !memcmp(o.data, b, l2)) printf("ok  EXAMPLE3.MYV with the editor's own sequence count (%d)\n", mym_used_sequences(s));
        buf_free(&o);
        mym_free(s);
        free(a);
        free(b);
    }
    /* the hand-built multi-tune SNDH isn't an editor file */
    {
        MymSong *s = mym_new();
        char path[1024];
        snprintf(path, sizeof path, "%s/SOURCE/MULTSNDH.SND", dir);
        CHECK(mym_load_file(s, path) != NULL, "MULTSNDH.SND is refused");
        mym_free(s);
    }
    /* MYM.CNF: the fields in sub_34612's order; capture and apply round-trip the state bytes */
    {
        MymCnf c = {0};
        uint8_t raw[MYM_CNF_SIZE];
        for (int i = 0; i < MYM_CNF_SIZE; i++) raw[i] = (uint8_t)(i + 1);
        CHECK(mym_cnf_unpack(&c, raw, sizeof raw), "CNF unpacks");
        uint8_t again[MYM_CNF_SIZE];
        mym_cnf_pack(&c, again);
        CHECK(!memcmp(raw, again, sizeof raw), "CNF packs back the same 29 bytes");
        CHECK(c.scroll == 1 && c.reload == 11 && c.year[0] == 14 && c.midichan[4] == 22 && c.midiinst[4] == 27 &&
              c.midienables == 28 && c.latency == 29, "CNF fields in the editor's order");
        MymSong *s = mym_new();
        mym_cnf_apply(&c, s);
        MymCnf d = c;
        memset(d.midichan, 0, 5);
        mym_cnf_capture(&d, s);
        CHECK(!memcmp(d.midichan, c.midichan, 5) && d.latency == c.latency, "CNF capture after apply");
        mym_free(s);
        /* the file maxYMiser 1.67 saves with its defaults (Config, Save CNF) */
        static const uint8_t real[MYM_CNF_SIZE] = {0xff, 0x00, 0x07, 0x06, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00,
                                                   0xff, 0xff, 0x00, '2', '0', '2', '5', 0x00, 0x01, 0x02, 0x03,
                                                   0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00};
        MymCnf r;
        mym_cnf_unpack(&r, real, sizeof real);
        CHECK(r.scroll == 0xff && r.reload == 0xff && !memcmp(r.year, "2025", 4) && r.midichan[1] == 1 &&
              r.midichan[4] == 4 && r.midiinst[4] == 1 && !r.latency, "maxYMiser's own MYM.CNF reads as its Config shows");
        printf("ok  MYM.CNF layout (and maxYMiser's own file)\n");
    }
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails != 0;
}
