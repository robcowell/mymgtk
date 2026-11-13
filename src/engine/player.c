#include "player.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "format.h"
#include "st.h"

extern const unsigned char replay_bin167[];
extern const unsigned int replay_bin167_len;

/* tracker state bytes (formats.md 2.1) */
enum { S_SONGPOS = 0x00, S_ROW = 0x01, S_CURPATT = 0x04, S_PLAYING = 0x19, S_PATTPLAY = 0x1B, S_NEXTPOS = 0x26,
       S_NEXTPATT = 0x34 };
/* what the editor changes while the replayer runs */
static const int LIVE[] = {ST_SPEED, ST_MUTES, ST_JAM, ST_EDITVOL, ST_OCTAVE, ST_SCROLL, 0x1A,
                          0x1F, 0x20, 0x21, 0x22, 0x23, 0x28, 0x29, 0x2A, 0x2B, 0x32, 0x33, 0x39};   /* (+ MIDI) */

/* the binary replayer's channel buffers (sndh.s instrumentstart: YM A, B, C 128 bytes each, then the DMA
 * track's), at this offset in MYM_REPL-1.67.bin (vasm's listing of stubrepl.s) */
#define INSTRUMENTSTART 0xE630u
#define SONG_HEAD 0x44A                 /* tag, state, song list, length, repeat (formats.md 2) */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t rate;
static bool loaded, idle;
static uint64_t clock_start;   /* the play clock: emulated time since PLAY */
static double clock_held;      /* idle: "stopped", playing an empty pattern so jammed notes sound */

static uint8_t *state(void) { return st_ram() + st_song_addr() + 8; }
static uint8_t *channel(int t) { return st_ram() + ST_REPLAY_ADDR + INSTRUMENTSTART + 128u * (unsigned)(t < 3 ? t : 3); }

/* ---------------------------------------------------------------- MIDI out (docs/re/midi.md 5, 7) */
static void (*midi_out)(const uint8_t *, int);
static uint16_t clock_frac;
static bool resuming;                   /* the next play is a MIDI continue: FB, not FA */
static uint8_t last_note[2];

static void send(uint8_t a, uint8_t b, uint8_t c, int n)
{
    uint8_t m[3] = {a, b, c};
    if (midi_out) midi_out(m, n);
}

/* before each replayer call from timer C: the MIDI clock, 6 a row (6/speed a tick, the fraction carried) */
static void pre_tick(void *ud)
{
    (void)ud;
    uint8_t *st = state();
    if (!midi_out || idle || !st[S_PLAYING] || (st[0x1F] & 1)) return;    /* (external: clocks are echoed) */
    int speed = st[ST_SPEED] ? st[ST_SPEED] : 1;
    int n = 6 / speed;
    uint32_t f = (uint32_t)clock_frac + (uint32_t)((6 % speed) * 65536 / speed);
    clock_frac = (uint16_t)f;
    if (f > 0xFFFF) n++;
    while (n--) send(0xF8, 0, 0, 1);
}

/* The binary replayer parses the DMA track only when STe DMA sound is set up, which mode 4 ("mid") never does
 * (sndh.s .testparse4: the editor's build goes on to parse it for MIDI). So in mode 4 the row is parsed here,
 * as parsetrackste does it, each time track A moves on a row (its row counter, state +2C, changes). */
static int dma_rowmark = -1;

static void parse_dma_row(uint8_t *st, uint8_t *d)
{
    int row = (st[0x2C] - 1) & 63, p = st[ST_CURPATT + 3];
    if (p >= MYM_REAL_PATTERNS) {
        if (p == MYM_PAT_NOTEOFF && row == 0) {
            d[0] = 1; d[1] = 0; d[8] = 0;
            d[3] = 1; d[4] = 0; d[9] = 0;
        }
        return;
    }
    const uint8_t *r = st_ram() + st_song_addr() + SONG_HEAD + ((size_t)p * MYM_ROWS + (size_t)row) * MYM_ROWBYTES;
    for (int c = 0; c < 2; c++) {
        if (st[ST_MUTES] & (8 << c)) continue;
        const uint8_t *b = r + 3 * c;
        uint8_t *x = d + 3 * c;
        if (b[1] && b[1] <= 8) { x[1] = b[1]; x[2] = 0; }      /* a sample: and the volume back to 0 */
        if (b[0] == MYM_NOTE_OFF) { x[0] = 1; x[1] = 0; d[8 + c] = 0; }
        else if (b[0]) { x[0] = b[0]; d[8 + c] = 0; }           /* (not clipped in this mode) */
        if (b[2]) x[2] = b[2] & 15;
    }
}

/* after it: DMA mode "mid", each STe channel's notes out on its MIDI channel (midinoteout, 7.2) */
static void post_tick(void *ud)
{
    (void)ud;
    uint8_t *st = state();
    if (st[ST_DMAMODE] != 4) return;
    uint8_t *d = channel(3);
    if (st[0x2C] != dma_rowmark) {
        dma_rowmark = st[0x2C];
        if (st[S_PLAYING] && !idle) parse_dma_row(st, d);
    }
    if (!midi_out) return;
    static const uint8_t VEL[8] = {127, 111, 95, 79, 63, 47, 31, 15};
    for (int c = 0; c < 2; c++) {
        if (d[8 + c]) continue;                  /* nothing new on this channel */
        d[8 + c] = 0xFF;
        uint8_t ch = (st[c ? 0x33 : 0x2B] & 15) | 0x90;
        int n = d[3 * c], smp = d[3 * c + 1];
        if (smp) send(ch, last_note[c], 0, 3);   /* with a sample: the old note off first */
        int m = n;
        if (n >= 12) {
            m = (n + (int8_t)d[22 + c]) & 0x7F;
            int v = (d[3 * c + 2] & 15) + d[24 + c];
            send(ch, (uint8_t)m, v < 8 ? VEL[v] : 0, 3);
        }
        if (!smp) send(ch, last_note[c], 0, 3);  /* without one: legato, the old note off after */
        last_note[c] = (uint8_t)m;
    }
}

/* on stop: the last note on each channel off (midiallnoteoff, 7.3) */
static void all_notes_off(void)
{
    uint8_t *st = state();
    if (st[ST_DMAMODE] != 4) return;
    for (int c = 0; c < 2; c++) send((st[c ? 0x33 : 0x2B] & 15) | 0x90, last_note[c], 0, 3);
    channel(3)[8] = channel(3)[9] = 0xFF;
}

void player_set_midi_out(void (*out)(const uint8_t *, int))
{
    pthread_mutex_lock(&lock);
    midi_out = out;
    pthread_mutex_unlock(&lock);
}

void player_open(uint32_t r)
{
    pthread_mutex_lock(&lock);
    rate = r;
    st_open(r);
    loaded = false;
    pthread_mutex_unlock(&lock);
}

/* The song goes in as the editor keeps it in its own memory: every real pattern unpacked (64 rows, the RLE bytes
 * 0, which the replayer's pattern table takes as it takes a packed stream) and all 256 sequences, so an edit is a
 * copy to the same place while it plays (player_update). */
#define VOICE_INST 0x28                 /* instruments in the .MYV (formats.md 3) */
#define VOICE_SEQ 0x848
static uint8_t loaded_init[3];          /* the state bytes the replayer only reads at INIT */
static uint32_t loaded_samples[MYM_SAMPLES];

static void song_image(const MymSong *s, Buf *mys)
{
    Buf packed = {0};
    mym_save_mys(s, &packed);
    mys->len = 0;
    mys->cap = SONG_HEAD + (size_t)MYM_REAL_PATTERNS * MYM_ROWS * MYM_ROWBYTES;
    mys->data = malloc(mys->cap);
    memcpy(mys->data, packed.data, SONG_HEAD);
    memcpy(mys->data + SONG_HEAD, s->patterns, mys->cap - SONG_HEAD);
    for (size_t r = SONG_HEAD + 7; r < mys->cap; r += MYM_ROWBYTES)
        mys->data[r] = 0;
    mys->len = mys->cap;
    buf_free(&packed);
}

static void note_init_state(const MymSong *s)
{
    loaded_init[0] = s->state[ST_DMAMODE];
    loaded_init[1] = s->state[ST_DMAVOL];
    loaded_init[2] = s->state[ST_TIMERS];
    for (int i = 0; i < MYM_SAMPLES; i++) loaded_samples[i] = mym_sample_len(s, i);
}

/* a fresh machine with the song; the replayer initialised (pattern: pattern play at songpos) */
static const char *boot(const MymSong *s, int songpos, bool pattern)
{
    Buf mys = {0}, myv = {0};
    song_image(s, &mys);
    mym_save_myv_n(s, &myv, MYM_SEQUENCES);
    st_open(rate);
    const char *err = st_load(replay_bin167, replay_bin167_len, myv.data, myv.len, mys.data, mys.len);
    buf_free(&mys);
    buf_free(&myv);
    if (err)
        return err;
    note_init_state(s);
    st_set_tick_hooks(pre_tick, post_tick, NULL);
    st_external_clock(s->state[0x1F] & 1);
    uint8_t *st = state();
    for (size_t i = 0; i < sizeof LIVE / sizeof LIVE[0]; i++)      /* (saving clears the mutes) */
        st[LIVE[i]] = s->state[LIVE[i]];
    st[S_PATTPLAY] = pattern;
    if (pattern)                            /* the patterns shown (Shift+Left/Right can change them) */
        memcpy(st + S_CURPATT, s->state + ST_CURPATT, 4);
    st_set_rate(s->state[ST_TCHZ]);
    if (!st_call(REPLAY_INIT, 0, 0, 0))
        return st_crash();
    if (!pattern && songpos > 0) {          /* (the binary replayer always starts at 0: as the editor, from here) */
        st[S_SONGPOS] = (uint8_t)songpos;
        st[S_NEXTPOS] = (uint8_t)(songpos + 1);
        memcpy(st + S_CURPATT, s->songlist[songpos], 4);
        memcpy(st + S_NEXTPATT, s->songlist[songpos], 4);
    }
    st_ticking(true);
    loaded = true;
    return NULL;
}

/* stopped, as the editor is: the binary replayer only runs its instruments while playing, so it plays the
 * empty pattern on every track (notes jammed meanwhile sound as in maxYMiser) */
static const char *go_idle(const MymSong *s)
{
    static MymSong *quiet;
    if (!quiet) quiet = mym_new();
    mym_copy(quiet, s);
    memset(quiet->state + ST_CURPATT, MYM_PAT_EMPTY, 4);
    const char *err = boot(quiet, 0, true);
    idle = !err;
    return err;
}

const char *player_load(const MymSong *s)
{
    pthread_mutex_lock(&lock);
    const char *err = go_idle(s);
    pthread_mutex_unlock(&lock);
    return err;
}

const char *player_play(const MymSong *s, int songpos, bool pattern) { return player_play_at(s, songpos, pattern, 0); }

const char *player_play_at(const MymSong *s, int songpos, bool pattern, int row)
{
    if (songpos < 0 || songpos >= MYM_SONGLEN)
        songpos = 0;
    pthread_mutex_lock(&lock);
    const char *err = boot(s, songpos, pattern);
    if (!err)
        send(resuming ? 0xFB : 0xFA, 0, 0, 1);   /* (MIDI start on every play: sendmidistart) */
    resuming = false;
    if (!err && row > 0) {                  /* (unpacked patterns: a track's row index is the row) */
        uint8_t *st = state();
        st[S_ROW] = (uint8_t)row;
        for (int t = 0; t < 4; t++) st[0x2C + t] = (uint8_t)row;
    }
    idle = false;
    clock_start = st_cycles();
    clock_held = 0;
    pthread_mutex_unlock(&lock);
    return err;
}

void player_stop(void)
{
    pthread_mutex_lock(&lock);
    if (loaded && !idle) {
        uint8_t *st = state();
        clock_held = (double)(st_cycles() - clock_start) / CPU_CLOCK;
        send(0xFC, 0, 0, 1);                 /* (MIDI stop: sendmidistop) */
        all_notes_off();
        st_call(REPLAY_EXIT, 0, 0, 0);       /* timers back, instruments cleared */
        memset(st + S_CURPATT, MYM_PAT_EMPTY, 4);
        st[S_PATTPLAY] = 1;
        st_call(REPLAY_INIT, 0, 0, 0);       /* and the empty pattern, for jamming */
        idle = true;
    }
    pthread_mutex_unlock(&lock);
}

void player_note(int note, int inst, int track)
{
    pthread_mutex_lock(&lock);
    if (loaded)
        st_call(REPLAY_NOTE, (uint32_t)note, (uint32_t)inst, (uint32_t)track);
    pthread_mutex_unlock(&lock);
}

void player_sync(const MymSong *s)
{
    pthread_mutex_lock(&lock);
    if (loaded) {
        uint8_t *st = state();
        for (size_t i = 0; i < sizeof LIVE / sizeof LIVE[0]; i++)
            st[LIVE[i]] = s->state[LIVE[i]];
        st_set_rate(s->state[ST_TCHZ]);
        st_external_clock(s->state[0x1F] & 1);
    }
    pthread_mutex_unlock(&lock);
}

/* MIDI in (midi.md 1-4): a clock received runs one replayer call (while playing on the external clock) */
void player_resume_next(void) { resuming = true; }

bool player_clock_in(void)
{
    pthread_mutex_lock(&lock);
    bool run = loaded && !idle && state()[S_PLAYING];
    if (run) st_clock_tick(1);
    pthread_mutex_unlock(&lock);
    return run;
}

int player_channel_byte(int t, int off)
{
    pthread_mutex_lock(&lock);
    int v = loaded ? channel(t)[off] : -1;
    pthread_mutex_unlock(&lock);
    return v;
}

void player_set_channel_byte(int t, int off, uint8_t v)
{
    pthread_mutex_lock(&lock);
    if (loaded) channel(t)[off] = v;
    pthread_mutex_unlock(&lock);
}

void player_microwire(uint16_t cmd)
{
    pthread_mutex_lock(&lock);
    if (loaded) st_microwire(cmd);
    pthread_mutex_unlock(&lock);
}

bool player_update(const MymSong *s)
{
    pthread_mutex_lock(&lock);
    bool same = true;
    for (int i = 0; i < MYM_SAMPLES; i++) same = same && loaded_samples[i] == mym_sample_len(s, i);
    bool live = loaded && same &&
                loaded_init[0] == s->state[ST_DMAMODE] && loaded_init[1] == s->state[ST_DMAVOL] &&
                loaded_init[2] == s->state[ST_TIMERS];
    if (live) {
        uint8_t *song = st_ram() + st_song_addr(), *voice = st_ram() + st_voice_addr();
        memcpy(song + 0x48, s->songlist, sizeof s->songlist);
        song[0x448] = s->length;
        song[0x449] = s->repeat;
        for (int p = 0; p < MYM_REAL_PATTERNS; p++)
            for (int r = 0; r < MYM_ROWS; r++) {
                uint8_t *d = song + SONG_HEAD + ((size_t)p * MYM_ROWS + r) * MYM_ROWBYTES;
                memcpy(d, s->patterns[p][r], MYM_ROWBYTES - 1);
                d[MYM_ROWBYTES - 1] = 0;
            }
        memcpy(voice + VOICE_INST, s->inst, sizeof s->inst);
        memcpy(voice + VOICE_SEQ, s->seq, sizeof s->seq);
        /* samples of the same lengths: their bytes, where the replayer's pointers find them */
        for (int i = 0; i < MYM_SAMPLES; i++)
            if (mym_sample_len(s, i)) {
                uint32_t at = st_voice_addr() + 4 * (uint32_t)i;
                const uint8_t *ram = st_ram();
                uint32_t off = (uint32_t)(ram[at] << 24 | ram[at + 1] << 16 | ram[at + 2] << 8 | ram[at + 3]);
                memcpy(st_ram() + at + off, mym_sample_c(s, i), mym_sample_len(s, i));
            }
        for (size_t i = 0; i < sizeof LIVE / sizeof LIVE[0]; i++)
            state()[LIVE[i]] = s->state[LIVE[i]];
        st_set_rate(s->state[ST_TCHZ]);
    }
    pthread_mutex_unlock(&lock);
    return live;
}

bool player_position(int *songpos, int *row)
{
    pthread_mutex_lock(&lock);
    bool playing = false;
    if (loaded) {
        uint8_t *st = state();
        if (songpos) *songpos = st[S_SONGPOS];
        if (row) *row = st[S_ROW];
        playing = st[S_PLAYING] != 0 && !idle;
    }
    pthread_mutex_unlock(&lock);
    return playing;
}

bool player_loaded(void) { return loaded; }

uint32_t player_rate(void) { return rate; }

void player_poke(int off, uint8_t v)
{
    pthread_mutex_lock(&lock);
    if (loaded && !idle && off >= 0 && off < 64)
        state()[off] = v;
    pthread_mutex_unlock(&lock);
}

int player_peek(int off)
{
    pthread_mutex_lock(&lock);
    int v = loaded && off >= 0 && off < 64 ? state()[off] : -1;
    pthread_mutex_unlock(&lock);
    return v;
}

void player_render(float *out, int frames)
{
    pthread_mutex_lock(&lock);
    if (loaded)
        st_render(out, frames);
    else
        memset(out, 0, sizeof(float) * 2 * (size_t)frames);
    pthread_mutex_unlock(&lock);
}

const char *player_error(void) { return st_crash(); }

double player_clock(void)
{
    pthread_mutex_lock(&lock);
    double t = loaded && !idle ? (double)(st_cycles() - clock_start) / CPU_CLOCK : clock_held;
    pthread_mutex_unlock(&lock);
    return t;
}
