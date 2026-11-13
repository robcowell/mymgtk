/* Builds the example songs in examples/ (examples/README.md): three tunes written for mymgtk, and gwEm's
 * three examples from his replayer's repository.
 *   tools/mkexamples OUTDIR [--pairs]        (run from the repository's top)
 * Each song is written as maxYMiser's SNDH (.SND), the file maxYMiser and mymgtk open in one go. With --pairs
 * it also writes the .MYS/.MYV pair (what tests/play_wav and tools/hatari-compare.sh play).
 *
 * The songs are made here, in code, so they can be rebuilt and read: the instruments and sequences with
 * their fields named, the patterns as rows of text ("C-4 i1 v8 X37": note, instrument, volume, effects; a
 * DMA track row is "C-4 i1 v0 | C-4 i3", its first channel, then after "|" its second). */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "format.h"
#include "model.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

/* gwEm's examples, run from the repository's top */
#define GWEM "third_party/maxYMiser_replay-1.67/SOURCE"

static MymSong *S;

/* ---------------------------------------------------------------- notes, rows */
static int note(const char *t)
{
    static const char *names = "C-C#D-D#E-F-F#G-G#A-A#B-";
    for (int k = 0; k < 12; k++)
        if (t[0] == names[2 * k] && t[1] == names[2 * k + 1] && isdigit((unsigned char)t[2]))
            return (t[2] - '0' + 1) * 12 + k;
    fprintf(stderr, "bad note %s\n", t);
    exit(1);
}

/* One row of a YM track (or of the DMA track, whose second note isn't used here):
 *   "C-4"  a note, "==="  note off, "---"  no note; then, space separated:
 *   iN     instrument N (decimal), vX  volume (attenuation) X in hex (0 = loudest), and up to two effects
 *   as maxYMiser writes them: a letter or digit then two hex digits ("X37", "P20"). */
static void cell(int pat, int track, int row, const char *text)
{
    uint8_t *r = mym_row(S, pat, row) + 0;
    char buf[64];
    snprintf(buf, sizeof buf, "%s", text);
    int nfx = 0, o = 0;     /* o: the DMA track's second channel, after a "|" */
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "|") && track == 3)
            o = DROW_NOTE2;
        else if (!strcmp(tok, "==="))
            r[o + ROW_NOTE] = MYM_NOTE_OFF;
        else if (!strcmp(tok, "---"))
            ;
        else if (strlen(tok) == 3 && (tok[1] == '-' || tok[1] == '#') && isdigit((unsigned char)tok[2]))
            r[o + ROW_NOTE] = (uint8_t)note(tok);
        else if (tok[0] == 'i')
            r[o + (track == 3 ? DROW_SAMPLE1 : ROW_INST)] = (uint8_t)atoi(tok + 1);
        else if (tok[0] == 'v') {
            int v = (int)strtol(tok + 1, NULL, 16);
            r[o + (track == 3 ? DROW_VOL1 : ROW_VOL)] = v ? (uint8_t)v : MYM_VOL_ZERO;
        } else if (strlen(tok) == 3 && track < 3 && nfx < 2) {
            r[nfx ? ROW_FX2 : ROW_FX1] = (uint8_t)tok[0];
            r[nfx ? ROW_FX2V : ROW_FX1V] = (uint8_t)strtol(tok + 1, NULL, 16);
            nfx++;
        } else {
            fprintf(stderr, "bad cell \"%s\" in \"%s\"\n", tok, text);
            exit(1);
        }
    }
}

/* Rows from a list: one entry per row, "" (or ".") for an empty row; stops at NULL. */
static int rows(int pat, int track, int from, const char *const *list)
{
    int row = from;
    for (; *list; list++, row++)
        if ((*list)[0] && strcmp(*list, "."))
            cell(pat, track, row, *list);
    return row;
}
#define ROWS(pat, track, from, ...) rows(pat, track, from, (const char *const[]){__VA_ARGS__, NULL})

static void song(int pos, int a, int b, int c, int d)
{
    S->songlist[pos][0] = (uint8_t)a;
    S->songlist[pos][1] = (uint8_t)b;
    S->songlist[pos][2] = (uint8_t)c;
    S->songlist[pos][3] = (uint8_t)d;
    if (pos + 1 > S->length || S->length == 1)
        S->length = (uint8_t)(pos + 1);
}

/* ---------------------------------------------------------------- sequences, instruments */
/* sequence n from hex words; rep = the step it loops to (-1: the last, so the last value holds) */
static void seq(int n, int rep, const char *words)
{
    int len = 0;
    char buf[512];
    snprintf(buf, sizeof buf, "%s", words);
    for (char *tok = strtok(buf, " "); tok && len < MYM_SEQSTEPS; tok = strtok(NULL, " "))
        mym_seq_setword(S, n, len++, (uint16_t)strtol(tok, NULL, 16));
    S->seq[n][126] = (uint8_t)len;
    S->seq[n][127] = (uint8_t)(rep < 0 ? len - 1 : rep);
}

typedef struct {
    const char *name;
    uint8_t porta, arp, vib, transpose, fix, fixdet;    /* the de-tune matrix: DT_SQUARE | DT_BUZZER | DT_TIMER */
    uint8_t speed, pulsewidth, buzzwave, startsync, digi, digirate, volume;
    int8_t detcoarse, detfine;
    uint8_t freqres;
    uint8_t vol, arpseq, vibseq, mix, noise, fixseq, timer, pwm;   /* sequence numbers */
} Inst;

static void inst(int n, Inst in)
{
    uint8_t *r = mym_inst(S, n);
    memset(r, 0, MYM_INSTBYTES);
    snprintf((char *)r, IN_NAMELEN + 1, "%s", in.name);
    r[IN_PORTA] = in.porta;
    r[IN_ARP] = in.arp;
    r[IN_VIB] = in.vib;
    r[IN_TRANSPOSE] = in.transpose;
    r[IN_FIXFREQ] = in.fix;
    r[IN_FIXDET] = in.fixdet;
    r[IN_SEQSPEED] = in.speed ? in.speed : 1;
    r[IN_PULSEWIDTH] = in.pulsewidth;
    r[IN_BUZZWAVE] = in.buzzwave;
    r[IN_STARTSYNC] = in.startsync;
    r[IN_DIGI] = in.digi;
    r[IN_DIGIRATE] = in.digirate ? in.digirate : 0x20;
    r[IN_VOLUME] = in.volume;
    r[IN_DETCOARSE] = (uint8_t)in.detcoarse;
    r[IN_DETFINE] = (uint8_t)in.detfine;
    r[IN_FREQRES] = in.freqres;
    const uint8_t seqs[SEQ_KINDS] = {in.vol, in.arpseq, in.vibseq, in.mix, in.noise, in.fixseq, in.timer, in.pwm};
    memcpy(r + IN_SEQ, seqs, SEQ_KINDS);
}

/* ---------------------------------------------------------------- samples (made here: signed 8-bit) */
static uint32_t rng = 1;
static double noise(void)
{
    rng = rng * 1103515245u + 12345u;
    return (double)(rng >> 8 & 0xFFFF) / 32768.0 - 1.0;
}

static void sample(int slot, const float *x, uint32_t n)
{
    mym_sample_clear(S, slot);
    int8_t *d = mym_sample(S, slot);
    for (uint32_t k = 0; k < n; k++) {
        double v = round(x[k] * 127.0);
        d[k] = (int8_t)(v > 127 ? 127 : v < -127 ? -127 : v);
    }
    mym_set_sample_len(S, slot, n);
}

/* The DMA track plays a sample at its own rate on C-4 (dma_freq.s: 16576 Hz), so they're made at that rate. */
#define SRATE 16576.0

static void make_kick(int slot)
{
    uint32_t n = (uint32_t)(0.30 * SRATE);
    float *x = malloc(n * sizeof *x);
    double ph = 0;
    for (uint32_t k = 0; k < n; k++) {
        double t = k / SRATE, f = 45 + 130 * exp(-t * 28);
        ph += 2 * M_PI * f / SRATE;
        double env = exp(-t * 9) * (t < 0.002 ? t / 0.002 : 1);
        x[k] = (float)(env * (sin(ph) + (t < 0.006 ? 0.5 * noise() : 0)) * 0.95);
    }
    sample(slot, x, n);
    free(x);
}

static void make_snare(int slot)
{
    uint32_t n = (uint32_t)(0.22 * SRATE);
    float *x = malloc(n * sizeof *x);
    double ph = 0, lp = 0;
    for (uint32_t k = 0; k < n; k++) {
        double t = k / SRATE;
        ph += 2 * M_PI * (190 - 40 * t / 0.22) / SRATE;
        double w = noise();
        lp += 0.6 * (w - lp);                       /* take the very top off the noise */
        x[k] = (float)(0.55 * exp(-t * 30) * sin(ph) + 0.75 * exp(-t * 14) * lp);
    }
    sample(slot, x, n);
    free(x);
}

static void make_hat(int slot, double len, double decay)
{
    uint32_t n = (uint32_t)(len * SRATE);
    float *x = malloc(n * sizeof *x);
    double prev = 0;
    for (uint32_t k = 0; k < n; k++) {
        double t = k / SRATE, w = noise(), hp = w - prev;   /* a high-pass: hiss */
        prev = w;
        x[k] = (float)(0.6 * exp(-t * decay) * hp);
    }
    sample(slot, x, n);
    free(x);
}

/* ---------------------------------------------------------------- the songs */
/* the drum kit both YM songs use (instruments 10-13, sequences 20-30), and a beat on a track */
static void ym_drums(void)
{
    seq(20, -1, "f f e c a 8 6 4 2 0");
    seq(21, -1, "1100 100");
    seq(22, -1, "180 300 480 600 780 900 a80 c00 d80 f00");
    seq(23, -1, "f e c b a 8 6 4 2 0");
    seq(24, -1, "1100 1000");
    seq(25, -1, "9 a b c d e f");
    seq(26, -1, "200 260 2c0");
    seq(27, -1, "c 8 4 0");
    seq(28, 0, "1000");
    seq(29, 0, "1");
    seq(30, -1, "c b a 9 8 7 6 5 4 3 2 1 0");
    inst(10, (Inst){.name = "kick", .fix = DT_SQUARE, .vol = 20, .mix = 21, .fixseq = 22});
    inst(11, (Inst){.name = "snare", .fix = DT_SQUARE, .vol = 23, .mix = 24, .noise = 25, .fixseq = 26});
    inst(12, (Inst){.name = "closed hat", .vol = 27, .mix = 28, .noise = 29});
    inst(13, (Inst){.name = "open hat", .vol = 30, .mix = 28, .noise = 29});
}

enum { BEAT_HATS, BEAT_MAIN, BEAT_FILL };
static void beat(int pat, int track, int kind)
{
    static const char *hats[16] = {"C-6 i12", "", "C-6 i12 v4", "", "C-6 i12", "", "C-6 i12 v4", "",
                                   "C-6 i12", "", "C-6 i12 v4", "", "C-6 i12", "", "C-6 i13", ""};
    static const char *main_[16] = {"C-4 i10", "", "C-6 i12", "", "C-4 i11", "", "C-6 i12", "C-6 i12 v4",
                                    "C-4 i10", "", "C-4 i10", "", "C-4 i11", "", "C-6 i13", ""};
    static const char *fill[16] = {"C-4 i10", "", "C-6 i12", "", "C-4 i11", "", "C-6 i12", "C-4 i10",
                                   "", "C-4 i11 v4", "C-4 i11 v2", "", "C-4 i11", "C-4 i11", "C-4 i11", "C-4 i11"};
    for (int bar = 0; bar < 4; bar++) {
        const char *const *src = kind == BEAT_HATS ? hats : (kind == BEAT_FILL && bar == 3) ? fill : main_;
        for (int k = 0; k < 16; k++)
            if (src[k][0])
                cell(pat, track, bar * 16 + k, src[k]);
    }
}

/* "First Steps": square waves and noise only. A lead with a delayed vibrato and a portamento, chords as
 * 3-step arpeggios (the X effect), a square bass, and drums made from noise and a falling square (the kit
 * the other YM song shares). */
static void first_steps(void)
{
    snprintf(S->title, sizeof S->title, "First Steps");
    S->state[ST_SPEED] = 6;

    seq(1, -1, "f f e e d d d c c c c b");                      /* lead volume */
    seq(2, 6, "0 0 0 0 0 0 0 1 2 2 1 0 -1 -2 -2 -1");            /* delayed vibrato (loops from step 6) */
    seq(3, 0, "100");                                             /* mixer: square */
    seq(4, -1, "f d c b a 9 9 8 8 7 7 6 6 5 5 4 4 3 3 2 2 1 0");  /* pluck */
    seq(5, -1, "f f e d c c b b b a a a 9");                      /* bass */

    inst(1, (Inst){.name = "lead", .vib = DT_SQUARE, .porta = DT_SQUARE, .vol = 1, .vibseq = 2, .mix = 3});
    inst(2, (Inst){.name = "chord pluck", .arp = DT_SQUARE, .vol = 4, .mix = 3});
    inst(3, (Inst){.name = "square bass", .vol = 5, .mix = 3});
    ym_drums();

    /* Am F C G: four bars of 16 rows */
    const char *roots[4] = {"A-2", "F-2", "C-3", "G-2"};
    const char *chord[4] = {"X37", "X47", "X47", "X47"};
    const char *rootc[4] = {"A-3", "F-3", "C-4", "G-3"};

    /* pattern 0: chords, a pluck on each beat; pattern 1: chords quieter (under the lead) */
    for (int p = 0; p < 2; p++)
        for (int bar = 0; bar < 4; bar++)
            for (int beat = 0; beat < 4; beat++) {
                char c[32];
                snprintf(c, sizeof c, "%s i2 v%x %s", rootc[bar], p ? 4 : 1, chord[bar]);
                cell(p, 0, bar * 16 + beat * 4, c);
            }

    /* pattern 2: bass; pattern 3: bass with octave jumps */
    for (int p = 2; p < 4; p++)
        for (int bar = 0; bar < 4; bar++) {
            int r = note(roots[bar]);
            static const int step[2][8] = {{0, 0, 0, 12, 0, 0, 12, 0}, {0, 12, 0, 12, 0, 7, 12, 7}};
            static const int at[8] = {0, 3, 6, 8, 10, 11, 12, 14};
            for (int k = 0; k < 8; k++) {
                if (p == 2 && (k == 1 || k == 5))
                    continue;
                char c[32], nn[4];
                mym_note_text(r + step[p - 2][k], nn);
                snprintf(c, sizeof c, "%s i3", nn);
                cell(p, 1, bar * 16 + at[k], c);
            }
        }

    /* pattern 4: hats only; pattern 5: the beat; pattern 6: the beat, with a fill at the end */
    beat(4, 2, BEAT_HATS);
    beat(5, 2, BEAT_MAIN);
    beat(6, 2, BEAT_FILL);

    /* patterns 7 and 8: the tune */
    ROWS(7, 0, 0,
         "E-4 i1", ".", ".", ".", "A-4", ".", ".", ".", "C-5", ".", "B-4", ".", "A-4", ".", ".", ".",
         "C-5", ".", ".", ".", "A-4", ".", ".", ".", "F-4", ".", ".", ".", "A-4", ".", "C-5", ".",
         "E-5", ".", ".", ".", "D-5", ".", "C-5", ".", "D-5", ".", ".", ".", "E-5", ".", ".", ".",
         "D-5", ".", ".", ".", "B-4", ".", ".", ".", "G-4", ".", ".", ".", "===", ".", ".", ".");
    ROWS(8, 0, 0,
         "A-4 i1", ".", "C-5", ".", "E-5", ".", ".", ".", "D-5", ".", "C-5", ".", "B-4", ".", "C-5", ".",
         "A-4", ".", ".", ".", ".", ".", ".", ".", "F-4", ".", "A-4", ".", "C-5", ".", "F-5", ".",
         "E-5", ".", ".", ".", "G-5", ".", ".", ".", "E-5", ".", "D-5", ".", "C-5", ".", ".", ".",
         "B-4", ".", ".", ".", "D-5", ".", ".", ".", "G-5 P30", ".", ".", ".", ".", ".", "===", ".");

    song(0, 0, 2, 4, 0xFF);
    song(1, 0, 3, 5, 0xFF);
    song(2, 7, 2, 5, 0xFF);
    song(3, 8, 3, 6, 0xFF);
    song(4, 7, 3, 5, 0xFF);
    song(5, 8, 3, 6, 0xFF);
    song(6, 1, 3, 6, 0xFF);
    S->repeat = 1;
}

/* "Timer Effects": what the ST's MFP timers add to the YM. A SID lead (the timer switches the channel's
 * volume at the note's frequency, a little detuned), a sync-buzzer bass (the timer restarts the buzzer),
 * plain buzzer (envelope) bass, and chords on a pulse-width modulated square. */
static void timer_effects(void)
{
    snprintf(S->title, sizeof S->title, "Timer Effects");
    S->state[ST_SPEED] = 6;
    ym_drums();

    seq(1, -1, "f f f e e e d d d d c");                         /* SID lead volume */
    seq(2, 0, "105");                                             /* mixer: square + SID */
    seq(3, 0, "0 f");                                             /* SID: on, off */
    seq(4, 8, "0 0 0 0 0 0 0 0 1 2 1 0 -1 -2 -1");                /* delayed vibrato */
    seq(5, -1, "f f e e d d c c b");                              /* bass volume */
    seq(6, 0, "1b");                                              /* mixer: buzzer + sync-buzzer */
    seq(7, 0, "8");                                               /* sync-buzzer: saw */
    seq(8, 0, "10");                                              /* mixer: buzzer (the instrument's wave) */
    seq(9, -1, "f e d c b a 9 8 8 7 7 6 6 5 5 4 4 3");            /* chord volume */
    seq(10, 0, "109");                                            /* mixer: square + PWM */
    seq(11, 0, "0 4 8 c 10 14 18 1c 20 24 28 2c 30 2c 28 24 20 1c 18 14 10 c 8 4");   /* PWM sweep */

    inst(1, (Inst){.name = "SID lead", .vib = DT_SQUARE | DT_TIMER, .porta = DT_SQUARE | DT_TIMER,
                   .fixdet = DT_TIMER, .detfine = 3, .vol = 1, .mix = 2, .timer = 3, .vibseq = 4});
    inst(2, (Inst){.name = "sync buzz bass", .buzzwave = 8, .vol = 5, .mix = 6, .timer = 7,
                   .fixdet = DT_BUZZER, .detcoarse = 19});
    inst(3, (Inst){.name = "buzz bass", .buzzwave = 0xA, .vol = 5, .mix = 8});
    inst(4, (Inst){.name = "PWM chords", .arp = DT_SQUARE | DT_TIMER, .pulsewidth = 0x40, .vol = 9, .mix = 10,
                   .pwm = 11});

    /* Dm Bb C A */
    const char *roots[4] = {"D-2", "A#1", "C-2", "A-1"};
    const char *rootc[4] = {"D-4", "A#3", "C-4", "A-3"};
    const char *chord[4] = {"X37", "X47", "X47", "X47"};

    /* 0: sync-buzz bass, 1: buzz bass */
    for (int p = 0; p < 2; p++)
        for (int bar = 0; bar < 4; bar++) {
            int r = note(roots[bar]);
            static const int at[8] = {0, 2, 4, 6, 8, 10, 12, 14};
            static const int up[8] = {0, 0, 12, 0, 0, 12, 0, 12};
            for (int k = 0; k < 8; k++) {
                char c[32], nn[4];
                mym_note_text(r + up[k] + (p ? 12 : 0), nn);
                snprintf(c, sizeof c, "%s i%d", nn, p ? 3 : 2);
                cell(p, 1, bar * 16 + at[k], c);
            }
        }
    /* 2-4: drums */
    beat(2, 2, BEAT_HATS);
    beat(3, 2, BEAT_MAIN);
    beat(4, 2, BEAT_FILL);
    /* 5, 6: the SID tune */
    ROWS(5, 0, 0,
         "D-4 i1", ".", ".", ".", ".", ".", "F-4", ".", "A-4", ".", ".", ".", "D-5", ".", ".", ".",
         "C-5", ".", ".", ".", "A#4", ".", ".", ".", "F-4", ".", ".", ".", ".", ".", ".", ".",
         "E-4", ".", ".", ".", "G-4", ".", ".", ".", "C-5", ".", ".", ".", "A#4", ".", "A-4", ".",
         "A-4", ".", ".", ".", ".", ".", ".", ".", "C#5 P40", ".", ".", ".", "E-5", ".", ".", ".");
    ROWS(6, 0, 0,
         "F-5 i1", ".", ".", ".", "E-5", ".", "D-5", ".", "A-4", ".", ".", ".", "D-5", ".", "F-5", ".",
         "D-5", ".", ".", ".", ".", ".", ".", ".", "A#4", ".", "D-5", ".", "F-5", ".", ".", ".",
         "G-5", ".", ".", ".", "F-5", ".", "E-5", ".", "C-5", ".", ".", ".", "E-5", ".", "G-5", ".",
         "E-5", ".", ".", ".", ".", ".", ".", ".", "A-5 P20", ".", ".", ".", ".", ".", "===", ".");
    /* 7: PWM chords, the pulse sweeping */
    for (int bar = 0; bar < 4; bar++)
        for (int k = 0; k < 16; k += 2) {
            char c[32];
            snprintf(c, sizeof c, "%s i4 v%x %s", rootc[bar], (k & 2) ? 3 : 1, chord[bar]);
            cell(7, 0, bar * 16 + k, c);
        }

    song(0, 0xFF, 0, 2, 0xFF);
    song(1, 5, 0, 3, 0xFF);
    song(2, 6, 0, 3, 0xFF);
    song(3, 7, 1, 3, 0xFF);
    song(4, 7, 1, 4, 0xFF);
    song(5, 5, 0, 3, 0xFF);
    song(6, 6, 0, 4, 0xFF);
    S->repeat = 1;
}

/* "STe Drums": an STe tune. Drum samples (made above) on the DMA track's two channels, kick and snare on
 * one, hats on the other; the YM is free for a lead, chords and a square-and-buzzer bass. The LMC1992 (the
 * U effect) opens the treble during the intro. */
static void ste_drums(void)
{
    snprintf(S->title, sizeof S->title, "STe Drums");
    S->state[ST_SPEED] = 5;
    S->state[ST_DMAMODE] = 2;                  /* two DMA channels */
    S->state[ST_DMAVOL] = 2;                   /* DMA volumes 0-2 (a higher volume would silence the note) */
    make_kick(0);
    make_snare(1);
    make_hat(2, 0.06, 70);
    make_hat(3, 0.25, 14);

    seq(1, -1, "f f e e e d d d d c c c c b");                    /* lead volume */
    seq(2, 6, "0 0 0 0 0 0 1 2 2 1 0 -1 -2 -2 -1");               /* delayed vibrato */
    seq(3, 0, "100");                                             /* mixer: square */
    seq(4, -1, "e c b a 9 8 8 7 7 6 6 5 5 4");                    /* chords */
    seq(5, -1, "f f e e d d c");                                  /* bass volume */
    seq(6, 0, "110");                                             /* mixer: square + buzzer */

    /* (instrument volumes are attenuations: the YM made quieter under the samples) */
    inst(1, (Inst){.name = "lead", .vib = DT_SQUARE, .porta = DT_SQUARE, .volume = 2, .vol = 1, .vibseq = 2,
                   .mix = 3});
    inst(2, (Inst){.name = "chords", .arp = DT_SQUARE, .vol = 4, .mix = 3});
    inst(3, (Inst){.name = "buzz+squ bass", .buzzwave = 0xA, .volume = 3, .vol = 5, .mix = 6});

    /* Em C G D */
    const char *roots[4] = {"E-2", "C-2", "G-2", "D-2"};
    const char *rootc[4] = {"E-4", "C-4", "G-3", "D-4"};
    const char *chord[4] = {"X37", "X47", "X47", "X47"};

    /* 0: bass */
    for (int bar = 0; bar < 4; bar++) {
        int r = note(roots[bar]) + 12;
        static const int at[6] = {0, 3, 6, 8, 11, 14};
        static const int up[6] = {0, 0, 12, 0, 0, 12};
        for (int k = 0; k < 6; k++) {
            char c[32], nn[4];
            mym_note_text(r + up[k], nn);
            snprintf(c, sizeof c, "%s i3", nn);
            cell(0, 2, bar * 16 + at[k], c);
        }
    }
    /* 1: chords on the off-beats; 2: the same with the treble opening bar by bar (U: 10-1C treble) */
    for (int p = 1; p < 3; p++)
        for (int bar = 0; bar < 4; bar++)
            for (int k = 2; k < 16; k += 4) {
                char c[40];
                snprintf(c, sizeof c, "%s i2 v5 %s", rootc[bar], chord[bar]);
                cell(p, 1, bar * 16 + k, c);
            }
    cell(2, 1, 0, "U12");
    cell(2, 1, 16, "U13");
    cell(2, 1, 32, "U14");
    cell(2, 1, 48, "U15");
    cell(1, 1, 0, "U16");
    /* 3, 4: the tune */
    ROWS(3, 0, 0,
         "B-4 i1", ".", ".", ".", "G-4", ".", "E-4", ".", "F#4", ".", "G-4", ".", "B-4", ".", ".", ".",
         "C-5", ".", ".", ".", "B-4", ".", "A-4", ".", "G-4", ".", ".", ".", "E-4", ".", ".", ".",
         "D-5", ".", ".", ".", "B-4", ".", ".", ".", "G-4", ".", "B-4", ".", "D-5", ".", "E-5", ".",
         "F#5", ".", ".", ".", ".", ".", "E-5", ".", "D-5", ".", ".", ".", "A-4", ".", ".", ".");
    ROWS(4, 0, 0,
         "E-5 i1", ".", ".", ".", "D-5", ".", "B-4", ".", "G-4", ".", ".", ".", "B-4", ".", "E-5", ".",
         "G-5", ".", ".", ".", "E-5", ".", ".", ".", "C-5", ".", ".", ".", "E-5", ".", "G-5", ".",
         "F#5", ".", ".", ".", "D-5", ".", "B-4", ".", "D-5", ".", ".", ".", "G-5", ".", ".", ".",
         "F#5", ".", ".", ".", ".", ".", ".", ".", "D-5 P30", ".", ".", ".", ".", ".", "===", ".");
    /* 5: the beat on the DMA track (a sample plays at its own rate on C-4); 6: hats only; 7: with a fill */
    for (int p = 5; p < 8; p++)
        for (int bar = 0; bar < 4; bar++)
            for (int k = 0; k < 16; k++) {
                const char *drum = "---", *hat = NULL;
                if (p != 6) {
                    if (k == 0 || k == 8 || k == 10) drum = "C-4 i1";
                    if (k == 4 || k == 12) drum = "C-4 i2";
                    if (p == 7 && bar == 3 && k >= 13) drum = k == 13 ? "C-4 i2" : k == 14 ? "A#3 i2" : "G-3 i2";
                }
                if (k % 2 == 0) hat = k == 14 ? "C-4 i4 v1" : (k % 4) ? "C-4 i3 v2" : "C-4 i3 v1";
                char c[48];
                snprintf(c, sizeof c, "%s | %s", drum, hat ? hat : "");
                if (strcmp(drum, "---") || hat)
                    cell(p, 3, bar * 16 + k, c);
            }

    song(0, 0xFF, 2, 0, 6);
    song(1, 3, 1, 0, 5);
    song(2, 4, 1, 0, 7);
    song(3, 0xFF, 1, 0, 5);
    song(4, 3, 1, 0, 5);
    song(5, 4, 1, 0, 7);
    S->repeat = 1;
}

/* ---------------------------------------------------------------- output */
static unsigned song_seconds(void)
{
    /* every pattern here runs 64 rows at one speed */
    return (unsigned)lround(S->length * 64.0 * S->state[ST_SPEED] / S->state[ST_TCHZ]);
}

static void write(const char *dir, const char *name, bool pairs, unsigned seconds)
{
    if (seconds)            /* (one of ours: the editor shows the first song position) */
        memcpy(S->state + ST_CURPATT, S->songlist[0], 4);
    char path[1024];
    Buf b = {0};
    mym_save_sndh(S, replay_sndh167, replay_sndh167_len, true, seconds, &b);
    snprintf(path, sizeof path, "%s/%s.SND", dir, name);
    if (!mym_write_file(path, &b)) { perror(path); exit(1); }
    buf_free(&b);
    if (pairs) {
        mym_save_mys(S, &b);
        snprintf(path, sizeof path, "%s/%s.MYS", dir, name);
        if (!mym_write_file(path, &b)) { perror(path); exit(1); }
        buf_free(&b);
        mym_save_myv(S, &b);
        snprintf(path, sizeof path, "%s/%s.MYV", dir, name);
        if (!mym_write_file(path, &b)) { perror(path); exit(1); }
        buf_free(&b);
    }
    printf("%s: %s, %u s\n", name, S->title, seconds);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: mkexamples OUTDIR [--pairs]\n"); return 2; }
    bool pairs = argc > 2 && !strcmp(argv[2], "--pairs");
    struct { const char *file; void (*make)(void); } songs[] = {
        {"1FIRST", first_steps},
        {"2TIMERFX", timer_effects},
        {"3STEDRUM", ste_drums},
    };
    for (size_t i = 0; i < sizeof songs / sizeof *songs; i++) {
        S = mym_new();
        rng = 1;
        S->state[ST_DMAMODE] = 0;           /* (a new song has two DMA channels; these are YM songs) */
        S->state[ST_DMAVOL] = 0;
        songs[i].make();
        snprintf(S->artist, sizeof S->artist, "mymgtk examples");
        snprintf(S->year, sizeof S->year, "2026");
        write(argv[1], songs[i].file, pairs, song_seconds());
        mym_free(S);
    }
    /* gwEm's three examples from his replayer's repository (public domain), as SNDH files: the data as it is,
     * with a title and his name in the tags (no TIME: they loop) */
    for (int i = 1; i <= 3; i++) {
        char p[256], name[16];
        S = mym_new();
        const char *ext[2] = {"MYV", "MYS"};
        for (int k = 0; k < 2; k++) {
            snprintf(p, sizeof p, "%s/EXAMPLE%d.%s", GWEM, i, ext[k]);
            FILE *f = fopen(p, "rb");
            if (!f) { perror(p); return 1; }
            static uint8_t data[1 << 20];
            size_t n = fread(data, 1, sizeof data, f);
            fclose(f);
            const char *err = k ? mym_load_mys(S, data, n) : mym_load_myv(S, data, n);
            if (err) { fprintf(stderr, "%s: %s\n", p, err); return 1; }
        }
        snprintf(S->title, sizeof S->title, "Example %d", i);
        snprintf(S->artist, sizeof S->artist, "gwEm");
        snprintf(name, sizeof name, "GWEM_EX%d", i);
        write(argv[1], name, pairs, 0);
        mym_free(S);
    }
    return 0;
}
