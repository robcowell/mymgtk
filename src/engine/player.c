#include "player.h"

#include <pthread.h>
#include <string.h>

#include "format.h"
#include "st.h"

extern const unsigned char replay_bin167[];
extern const unsigned int replay_bin167_len;

/* tracker state bytes (formats.md 2.1) */
enum { S_SONGPOS = 0x00, S_ROW = 0x01, S_CURPATT = 0x04, S_PLAYING = 0x19, S_PATTPLAY = 0x1B, S_NEXTPOS = 0x26,
       S_NEXTPATT = 0x34 };
/* what the editor changes while the replayer runs */
static const int LIVE[] = {ST_SPEED, ST_MUTES, ST_JAM, ST_EDITVOL, ST_OCTAVE};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t rate;
static bool loaded, idle;
static uint64_t clock_start;   /* the play clock: emulated time since PLAY */
static double clock_held;      /* idle: "stopped", playing an empty pattern so jammed notes sound */

static uint8_t *state(void) { return st_ram() + st_song_addr() + 8; }

void player_open(uint32_t r)
{
    pthread_mutex_lock(&lock);
    rate = r;
    st_open(r);
    loaded = false;
    pthread_mutex_unlock(&lock);
}

/* a fresh machine with the song; the replayer initialised (pattern: pattern play at songpos) */
static const char *boot(const MymSong *s, int songpos, bool pattern)
{
    Buf mys = {0}, myv = {0};
    mym_save_mys(s, &mys);
    mym_save_myv(s, &myv);
    st_open(rate);
    const char *err = st_load(replay_bin167, replay_bin167_len, myv.data, myv.len, mys.data, mys.len);
    buf_free(&mys);
    buf_free(&myv);
    if (err)
        return err;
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
    memcpy(quiet, s, sizeof *quiet);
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

const char *player_play(const MymSong *s, int songpos, bool pattern)
{
    if (songpos < 0 || songpos >= MYM_SONGLEN)
        songpos = 0;
    pthread_mutex_lock(&lock);
    const char *err = boot(s, songpos, pattern);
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
    }
    pthread_mutex_unlock(&lock);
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
