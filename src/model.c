#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void default_inst(uint8_t *in)
{
    memset(in, 0, MYM_INSTBYTES);
    in[IN_SEQSPEED] = 1;       /* the editor's empty slots: speed 1, digi rate $20 (19.2kHz) */
    in[IN_DIGIRATE] = 0x20;
}

/* maxYMiser's new song (its start-up and Zap/Pack's song button: sub_2bc36 zeroes, sub_2bcbc sets these;
 * docs/re/squish-seqgen.md 1.1). The title and artist go; the year stays (it's the editor's, not the song's). */
void mym_clear_song(MymSong *s)
{
    memcpy(s->tag, "MYM0TRAK", 8);
    memset(s->state, 0, sizeof s->state);
    memset(s->songlist, 0, sizeof s->songlist);
    memset(s->patterns, 0, sizeof s->patterns);
    s->length = 1;
    s->repeat = 0;
    static const struct { uint8_t at, v; } DEF[] = {
        {ST_ADD, 1}, {ST_COLMASK, 0xFF}, {ST_SCROLL, 0xFF}, {ST_SPEED, 6}, {ST_TCHZ, 50}, {ST_CURINST, 1},
        {ST_DESTINST, 1}, {0x13, 7}, {0x14, 6}, {0x17, 7}, {ST_CURSEQ, 1}, {ST_DESTSEQ, 1},
        {0x20, 1}, {0x21, 1}, {0x22, 1}, {0x23, 1}, {ST_TIMERS, 7}, {0x28, 0}, {0x29, 1}, {0x2A, 2}, {0x2B, 3},
        {ST_DMAMODE, 2}, {0x32, 1}, {0x33, 4}, {ST_DMAVOL, 7},
    };
    for (size_t i = 0; i < sizeof DEF / sizeof DEF[0]; i++)
        s->state[DEF[i].at] = DEF[i].v;
    s->title[0] = s->artist[0] = 0;
}

void mym_clear_voices(MymSong *s)
{
    memcpy(s->insttag, "MYM1INST", 8);
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        default_inst(s->inst[i]);
    memset(s->digiparams, 0, sizeof s->digiparams);
    memset(s->seq, 0, sizeof s->seq);
    for (int i = 0; i < MYM_SEQUENCES; i++)
        s->seq[i][126] = 1;                     /* an unused sequence: length 1, repeat 0 */
    memcpy(s->digitag, "MYM1DIGI", 8);
    memset(s->digimem, 0, MYM_DIGIMEM);
    memset(s->samplestart, 0, sizeof s->samplestart);
}

void mym_sample_clear(MymSong *s, int i)
{
    i &= 7;
    memset(s->digiparams[i], 0, 4);
    s->samplestart[i] = 0;
    memset(mym_sample_buf(s, i), 0, MYM_SAMPLE_BUF);
}

MymSong *mym_new(void)
{
    MymSong *s = calloc(1, sizeof *s);
    s->digimem = calloc(1, MYM_DIGIMEM);
    mym_clear_song(s);
    mym_clear_voices(s);
    return s;
}

void mym_free(MymSong *s)
{
    if (!s)
        return;
    free(s->digimem);
    free(s);
}

void mym_copy(MymSong *to, const MymSong *from)
{
    int8_t *mem = to->digimem;
    memcpy(to, from, sizeof *to);
    to->digimem = mem;
    memcpy(mem, from->digimem, MYM_DIGIMEM);
}

uint16_t mym_seq_word(const MymSong *s, int seq, int step)
{
    const uint8_t *p = s->seq[seq & 0xFF] + 2 * step;
    return (uint16_t)(p[0] << 8 | p[1]);
}

void mym_seq_setword(MymSong *s, int seq, int step, uint16_t v)
{
    uint8_t *p = s->seq[seq & 0xFF] + 2 * step;
    p[0] = v >> 8;
    p[1] = v & 0xFF;
}

int mym_seq_length(const MymSong *s, int seq) { return s->seq[seq & 0xFF][126]; }
int mym_seq_repeat(const MymSong *s, int seq) { return s->seq[seq & 0xFF][127]; }

static const char *NOTES[12] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};

void mym_note_text(int note, char out[4])
{
    if (note == MYM_NOTE_EMPTY)
        strcpy(out, "---");
    else if (note == MYM_NOTE_OFF)
        strcpy(out, "===");
    else if (note < MYM_NOTE_C0)
        snprintf(out, 4, "?%02X", note & 0xFF);
    else
        snprintf(out, 4, "%s%d", NOTES[note % 12], (note / 12 - 1) % 10);
}

char mym_fx_char(uint8_t type)
{
    return mym_fx_valid(type) ? (char)type : '.';
}

bool mym_fx_valid(int c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z');
}

/* the editor's own help (docs/re/editor-help.txt), a line each */
const char *mym_fx_help(uint8_t t)
{
    switch (t) {
    case '1': return "1xx  portamento flags (de-tune matrix: 4 square, 2 buzzer, 1 timer)";
    case '2': return "2xx  arpeggio flags";
    case '3': return "3xx  vibrato flags";
    case '4': return "4xx  transpose flags";
    case '5': return "5xx  fixed frequency flags";
    case '6': return "6xx  fixed de-tune flags";
    case '7': return "7xx  PWM slide by xx ($80 resets it)";
    case '8': return "8xx  PWM sequence xx";
    case '9': return "9xx  pulse width xx";
    case 'A': return "Axx  arpeggio sequence xx";
    case 'B': return "Bxx  pattern break";
    case 'C': return "Cxx  start sync on/off";
    case 'D': return "Dxx  de-tune coarse (semitones)";
    case 'E': return "Exx  de-tune fine (period)";
    case 'F': return "Fxx  fixed frequency sequence xx";
    case 'G': return "Gxx  digi sample xx";
    case 'H': return "Hxx  pitch slide";
    case 'I': return "Ixx  timer sequence xx";
    case 'L': return "Lxx  volume sequence xx";
    case 'M': return "Mxx  mixer sequence xx";
    case 'N': return "Nxx  noise sequence xx";
    case 'O': return "Oxx  noise transpose";
    case 'P': return "Pxx  portamento rate";
    case 'Q': return "Qxx  sequence speed";
    case 'R': return "Rxx  digi rate";
    case 'S': return "Sxx  song speed";
    case 'T': return "Txx  transpose (semitones)";
    case 'U': return "Uxx  STe microwire: 00-0C bass, 10-1C treble, 80-A0 volume, C0-E0 pan";
    case 'V': return "Vxx  vibrato sequence xx";
    case 'W': return "Wxx  buzzer waveform";
    case 'X': return "Xxy  extra 2/3-step arpeggio (+x, +y semitones; y=F: 2 steps)";
    case 'Y': return "Yxx  dynamic timer allocation (7 all, 4 A, 2 B, 1 D)";
    case 'Z': return "Zxx  demo sync code";
    default: return NULL;
    }
}

bool mym_pattern_empty(const MymSong *s, int pattern)
{
    const uint8_t *p = &s->patterns[pattern & 0xFF][0][0];
    for (int i = 0; i < MYM_ROWS * MYM_ROWBYTES; i++)
        if (p[i])
            return false;
    return true;
}

/* formats.md 1.4: the highest pattern below $F0 used in the song list or shown in the tracks */
int mym_pattern_used_max(const MymSong *s)
{
    bool used[256] = {0};
    int tracks = s->state[ST_DMAMODE] ? 4 : 3;
    int n = ((s->length - 1) & 0xFF) + 1;
    for (int e = 0; e < n; e++)
        for (int t = 0; t < tracks; t++)
            if (s->songlist[e][t] < MYM_REAL_PATTERNS)
                used[s->songlist[e][t]] = true;
    for (int t = 0; t < tracks; t++)
        used[s->state[ST_CURPATT + t]] = true;
    for (int i = MYM_REAL_PATTERNS - 1; i >= 0; i--)
        if (used[i])
            return i;
    return 0;
}

/* the 'N' key: the next pattern nothing uses and that's empty */
int mym_first_free_pattern(const MymSong *s, int from)
{
    bool used[256] = {0};
    for (int e = 0; e < MYM_SONGLEN; e++)
        for (int t = 0; t < MYM_TRACKS; t++)
            used[s->songlist[e][t]] = true;
    for (int t = 0; t < MYM_TRACKS; t++)
        used[s->state[ST_CURPATT + t]] = true;
    for (int k = 1; k <= MYM_REAL_PATTERNS; k++) {
        int p = (from + k) % MYM_REAL_PATTERNS;
        if (!used[p] && mym_pattern_empty(s, p))
            return p;
    }
    return -1;
}

const char *mym_track_name(int track)
{
    static const char *n[] = {"YM A", "YM B", "YM C", "STe DMA"};
    return n[track & 3];
}
