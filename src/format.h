/* maxYMiser's files (docs/re/formats.md): loading everything maxYMiser 1.67 reads, saving exactly what it
 * writes. Nothing here uses GTK. */
#ifndef MYM_FORMAT_H
#define MYM_FORMAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "model.h"

typedef struct {
    uint8_t *data;
    size_t len, cap;
} Buf;

void buf_free(Buf *b);

/* ---------------------------------------------------------------- loading
 * Each returns NULL on success, or why it couldn't (a sentence). A file that loads with something missing
 * (e.g. a truncated sample) sets mym_load_warning(). ICE-packed files are depacked first. */
const char *mym_load_mys(MymSong *s, const uint8_t *data, size_t len);
const char *mym_load_myv(MymSong *s, const uint8_t *data, size_t len);
const char *mym_load_sndh(MymSong *s, const uint8_t *data, size_t len);
const char *mym_load_file(MymSong *s, const char *path);     /* by contents: SNDH, .MYS or .MYV */
const char *mym_load_warning(void);                          /* "" if none */

/* ---------------------------------------------------------------- saving (formats.md 7) */
int mym_used_sequences(const MymSong *s);       /* S: formats.md 3.4 (depends on the song in memory) */
void mym_save_mys(const MymSong *s, Buf *out);
void mym_save_myv(const MymSong *s, Buf *out);
void mym_save_myv_n(const MymSong *s, Buf *out, int nseq);   /* with an explicit sequence count */
/* an SNDH: code is the replayer's code block (its header tags are patched from the song), trailer the 1.67
 * "Ey up Grazey!!" (older editors didn't write it) */
void mym_save_sndh(const MymSong *s, const uint8_t *code, size_t codelen, bool trailer, unsigned seconds, Buf *out);
void mym_save_sndh_n(const MymSong *s, const uint8_t *code, size_t codelen, bool trailer, unsigned seconds,
                     int nseq, Buf *out);
void mym_pack_patterns(const MymSong *s, Buf *out);          /* formats.md 1.3, 1.4 */

/* ---------------------------------------------------------------- instruments (.MYI, formats.md 5) */
void mym_save_myi(const MymSong *s, int inst, Buf *out);     /* MYM3.MYI */
/* into instrument slot inst: its sequences go in free sequence slots, its sample in a free sample slot */
const char *mym_load_myi(MymSong *s, int inst, const uint8_t *data, size_t len);

/* ---------------------------------------------------------------- MYM.CNF (sub_34612 / sub_34d38: 29 bytes) */
typedef struct {
    uint8_t scroll;             /* state +0B */
    uint8_t colours[7];         /* state +12..+18: the ST editor's colours and mouse pointer (kept, unused) */
    uint8_t showcpu[2];         /* 0, or $0777 (the CPU bar's colour) */
    uint8_t reload;             /* apply the configuration again after loading a song */
    uint8_t speaker;            /* TT/Falcon internal speaker (kept, unused) */
    uint8_t vbfreq;             /* the ST's screen refresh (kept, unused) */
    char year[4];               /* written into saved SNDHs */
    uint8_t midichan[5];        /* state +28..+2B, +33 */
    uint8_t midiinst[5];        /* state +20..+23, +32 */
    uint8_t midienables;        /* state +1F */
    uint8_t latency;            /* state +39 */
} MymCnf;

#define MYM_CNF_SIZE 29
void mym_cnf_capture(MymCnf *c, const MymSong *s);   /* the state bytes it holds, from a song */
void mym_cnf_apply(const MymCnf *c, MymSong *s);
void mym_cnf_pack(const MymCnf *c, uint8_t out[MYM_CNF_SIZE]);
bool mym_cnf_unpack(MymCnf *c, const uint8_t *in, size_t len);

bool mym_write_file(const char *path, const Buf *b);

#endif
