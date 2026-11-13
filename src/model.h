/* The song and voices of a maxYMiser tune, held as maxYMiser holds them (docs/re/formats.md): raw bytes in the
 * editor's own memory layout, so saving is copying and the replayer can use them as they are. Accessors give
 * the fields names. No GTK here. */
#ifndef MYM_MODEL_H
#define MYM_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MYM_TRACKS 4            /* YM channels A, B, C and the STe DMA track */
#define MYM_YM_TRACKS 3
#define MYM_ROWS 64
#define MYM_ROWBYTES 8
#define MYM_PATTERNS 256        /* $00..$EF real; $F0..$FF presets in the song list */
#define MYM_REAL_PATTERNS 0xF0
#define MYM_SONGLEN 256
#define MYM_INSTRUMENTS 32
#define MYM_INSTBYTES 64
#define MYM_SEQUENCES 256
#define MYM_SEQBYTES 128
#define MYM_SEQSTEPS 63
#define MYM_SAMPLES 8
#define MYM_SAMPLE_MAX 0x7FFF
#define MYM_SAMPLE_BUF 0x8000   /* each sample's buffer in the editor's memory (docs/re/samples.md 1) */
/* the eight buffers and what follows them: room for a Start (up to $FFFF) plus a length past the last one */
#define MYM_DIGIMEM (MYM_SAMPLES * MYM_SAMPLE_BUF + 0x18000)

/* song list presets */
#define MYM_PAT_EMPTY 0xFF
#define MYM_PAT_NOTEOFF 0xFE
#define MYM_PAT_LOOP 0xFD

/* row bytes, YM tracks */
enum { ROW_NOTE, ROW_INST, ROW_VOL, ROW_FX1, ROW_FX1V, ROW_FX2, ROW_FX2V, ROW_RLE };
/* row bytes, DMA track */
enum { DROW_NOTE1, DROW_SAMPLE1, DROW_VOL1, DROW_NOTE2, DROW_SAMPLE2, DROW_VOL2 };

#define MYM_NOTE_EMPTY 0
#define MYM_NOTE_OFF 1
#define MYM_NOTE_C0 12          /* note n: octave n/12 - 1, semitone n%12 */
#define MYM_NOTE_MAX 127
#define MYM_VOL_ZERO 0x10       /* attenuation 0 (shown as 0); 0 = no change */

/* tracker state (64 bytes, formats.md 2.1) */
enum {
    ST_SONGPOS = 0x00, ST_PATTPOS = 0x01, ST_EDITROW = 0x02, ST_CURPATT = 0x04, ST_ADD = 0x08,
    ST_PASTEMODE = 0x09, ST_COLMASK = 0x0A, ST_SCROLL = 0x0B, ST_OCTAVE = 0x0C, ST_SPEED = 0x0D, ST_TCHZ = 0x0E,
    ST_CURINST = 0x0F, ST_DESTINST = 0x10, ST_INSTBANK = 0x11, ST_CURSEQ = 0x1C, ST_DESTSEQ = 0x1D,
    ST_TIMERS = 0x24, ST_MUTES = 0x25, ST_JAM = 0x27, ST_DMAMODE = 0x31, ST_DMAVOL = 0x38, ST_EDITVOL = 0x3A,
};

/* instrument record (64 bytes, formats.md 3.1) */
enum {
    IN_NAME = 0, IN_PORTA = 16, IN_ARP = 17, IN_VIB = 18, IN_TRANSPOSE = 19, IN_FIXFREQ = 20, IN_FIXDET = 21,
    IN_SEQSPEED = 32, IN_PULSEWIDTH = 33, IN_BUZZWAVE = 34, IN_STARTSYNC = 35, IN_DIGI = 36, IN_DIGIRATE = 37,
    IN_VOLUME = 38, IN_DETCOARSE = 39, IN_DETFINE = 40, IN_FREQRES = 41, IN_SEQ = 48,
};
#define IN_NAMELEN 15
/* the de-tune matrix bits (flag bytes IN_PORTA..IN_FIXDET) */
#define DT_SQUARE 4
#define DT_BUZZER 2
#define DT_TIMER 1

/* the eight sequence fields of an instrument (IN_SEQ + k) */
enum { SEQ_VOL, SEQ_ARP, SEQ_VIB, SEQ_MIX, SEQ_NOISE, SEQ_FIX, SEQ_TIMER, SEQ_PWM, SEQ_KINDS };

typedef struct {
    uint8_t tag[8];                             /* "MYM0TRAK" */
    uint8_t state[64];
    uint8_t songlist[MYM_SONGLEN][MYM_TRACKS];
    uint8_t length, repeat;
    uint8_t patterns[MYM_PATTERNS][MYM_ROWS][MYM_ROWBYTES];   /* unpacked (byte 7 always 0 in memory) */
    uint8_t insttag[8];                         /* "MYM1INST" */
    uint8_t inst[MYM_INSTRUMENTS][MYM_INSTBYTES];
    uint8_t digiparams[MYM_SAMPLES][4];         /* word length, 0, 0 */
    uint8_t seq[MYM_SEQUENCES][MYM_SEQBYTES];   /* 63 words, length, repeat */
    /* The samples as maxYMiser keeps them (docs/re/samples.md): eight 32 KiB buffers back to back, after the
     * "MYM1DIGI" tag. Sample i is the length-word (digiparams) bytes from buffer i + its Start; the bytes past
     * its end are whatever earlier lengths left there (the byte right after it is saved with it), and an edit
     * that grows a sample started late can run into the next buffer, as on the ST. */
    char digitag[8];
    int8_t *digimem;                            /* MYM_DIGIMEM bytes (mym_new allocates them, mym_free frees) */
    uint32_t samplestart[MYM_SAMPLES];          /* Start (S.E.Ext.): 0..$FFFF */
    /* SNDH tags */
    char title[27], artist[27], year[5];
} MymSong;

MymSong *mym_new(void);
void mym_copy(MymSong *to, const MymSong *from);   /* everything, the samples' memory too (to: from mym_new) */
void mym_free(MymSong *s);
void mym_clear_song(MymSong *s);     /* patterns, song list and state */
void mym_clear_instrument(MymSong *s, int n);   /* 1-32: as an empty slot (name, sequences, settings) */
void mym_clear_voices(MymSong *s);   /* instruments, sequences, samples (all buffers cleared) */

/* sample i (0..7): its bytes, length (the digiparams word, 0..$7FFF) and buffer */
static inline int8_t *mym_sample_buf(MymSong *s, int i) { return s->digimem + (size_t)(i & 7) * MYM_SAMPLE_BUF; }
static inline int8_t *mym_sample(MymSong *s, int i) { return mym_sample_buf(s, i) + s->samplestart[i & 7]; }
static inline const int8_t *mym_sample_c(const MymSong *s, int i)
{
    return s->digimem + (size_t)(i & 7) * MYM_SAMPLE_BUF + s->samplestart[i & 7];
}
static inline uint32_t mym_sample_len(const MymSong *s, int i)
{
    return (uint32_t)(s->digiparams[i & 7][0] << 8 | s->digiparams[i & 7][1]);
}
static inline void mym_set_sample_len(MymSong *s, int i, uint32_t n)
{
    s->digiparams[i & 7][0] = (uint8_t)(n >> 8);
    s->digiparams[i & 7][1] = (uint8_t)n;
}
void mym_sample_clear(MymSong *s, int i);      /* DigiDrums Clr: length 0, Start 0, the buffer zeroed */

static inline uint8_t *mym_row(MymSong *s, int pattern, int row) { return s->patterns[pattern & 0xFF][row & 63]; }
static inline uint8_t *mym_inst(MymSong *s, int n) { return s->inst[(n - 1) & 31]; }   /* n = 1..32 */

uint16_t mym_seq_word(const MymSong *s, int seq, int step);
void mym_seq_setword(MymSong *s, int seq, int step, uint16_t v);
int mym_seq_length(const MymSong *s, int seq);
int mym_seq_repeat(const MymSong *s, int seq);

/* text forms of the cells, as the editor shows them */
void mym_note_text(int note, char out[4]);     /* "C-4", "C#4", "===" (off), "---" (empty) */
char mym_fx_char(uint8_t type);                /* '.' for none */
bool mym_fx_valid(int c);                      /* 0-9, A-Z */
const char *mym_fx_help(uint8_t type);         /* one line, or NULL */
int mym_pattern_used_max(const MymSong *s);    /* formats.md 1.4 (last_used_pattern) */
bool mym_pattern_empty(const MymSong *s, int pattern);
const char *mym_track_name(int track);

#endif
