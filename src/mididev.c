/* maxYMiser's MIDI input (docs/re/midi.md), on the main loop: notes played (and recorded) on the tracks set to a
 * channel, program changes, the controllers, an external clock with start / continue / stop and song position,
 * MMC. What goes out (the clock, start/stop, the DMA "mid" notes) is the player's (engine/player.c). */
#include <string.h>

#include "edit.h"
#include "engine/player.h"
#include "midi.h"
#include "ui.h"

/* the five tracks' MIDI settings: A, B, C, DMA 1, DMA 2 (state bytes) */
static const int CHAN[5] = {0x28, 0x29, 0x2A, 0x2B, 0x33}, INST[5] = {0x20, 0x21, 0x22, 0x23, 0x32};
#define INST_OFF 0x00                  /* "--" */
#define INST_DRUMS 0xDD                /* "DD" */

/* the channel -> tracks table (sub_36f50): every track, in order, whatever its instrument; each channel's
 * round robin starts again when the channels change */
static uint8_t rotation[16], built[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static int tracks_on(const MymSong *s, int ch, int out[5])
{
    int n = 0;
    for (int t = 0; t < 5; t++)
        if ((s->state[CHAN[t]] & 15) == ch) out[n++] = t;
    return n;
}

static void check_table(const MymSong *s)
{
    uint8_t now[5];
    for (int t = 0; t < 5; t++) now[t] = s->state[CHAN[t]];
    if (memcmp(now, built, 5)) {
        memcpy(built, now, 5);
        memset(rotation, 0, sizeof rotation);
    }
}

static void resync(Editor *e)
{
    if (e->sound) player_sync(e->song);
}

/* ---------------------------------------------------------------- notes (1) */
static void note_on(Editor *e, int ch, int note)
{
    MymSong *s = e->song;
    int list[5], n = tracks_on(s, ch, list);
    if (note < 12 || !n) return;
    int t = list[rotation[ch] % n];                    /* a plain round robin over the channel's tracks */
    rotation[ch] = (uint8_t)((rotation[ch] + 1) % n);
    int i = s->state[INST[t]];                         /* ("--" still takes its turn, with instrument 0) */
    if (i == INST_DRUMS) { i = ((note - 60) & 31) + 1; note = 60; }
    ed_jam(e, note, t < 3 ? t : 3, t == 4, t >= 3 && i > 8 ? 0 : i);
    if (!e->edit || (t >= 3 && !s->state[ST_DMAMODE])) return;
    int p = s->state[ST_CURPATT + (t < 3 ? t : 3)];
    if (p >= MYM_REAL_PATTERNS) return;
    uint8_t *r = mym_row(s, p, e->row) + (t == 4 ? 3 : 0);
    ed_checkpoint(e);
    r[0] = (uint8_t)note;                              /* recorded where the cursor is (the row playing) */
    r[1] = (uint8_t)i;
    if (s->state[ST_EDITVOL]) r[2] = s->state[ST_EDITVOL];
    ed_changed(e);
    if (!(e->playing && s->state[ST_SCROLL]))
        e->row = (e->row + s->state[ST_ADD]) & 63;     /* (every note: a chord moves on by add each time) */
    pattern_view_redraw(e);
}

/* note off: a hard cut on each of the channel's tracks playing that note (not "--" or "DD" ones) */
static void note_off(Editor *e, int ch, int note)
{
    MymSong *s = e->song;
    if (note < 12 || !e->sound) return;
    for (int t = 0; t < 5; t++) {
        int i = s->state[INST[t]];
        if ((s->state[CHAN[t]] & 15) != ch || i == INST_OFF || i == INST_DRUMS) continue;
        if (t < 3) {
            if (player_channel_byte(t, 127) == note)
                player_note(MYM_NOTE_OFF, 0, t);
        } else {
            int b = t == 4 ? 3 : 0, stored = note;
            if (s->state[ST_DMAMODE] != 4) while (stored >= 68) stored -= 12;
            if (player_channel_byte(3, b) == stored) {
                player_set_channel_byte(3, b, 0);
                player_set_channel_byte(3, b + 1, 0);
                player_set_channel_byte(3, 8 + (t - 3), 0);
            }
        }
    }
}

/* ---------------------------------------------------------------- program change (2) */
static void program(Editor *e, int ch, int v)
{
    MymSong *s = e->song;
    uint8_t x = v < 32 ? (uint8_t)(v + 1) : INST_DRUMS;
    for (int t = 0; t < 5; t++)
        if ((s->state[CHAN[t]] & 15) == ch && s->state[INST[t]] != INST_OFF) s->state[INST[t]] = x;
    resync(e);
    ed_refresh_panels(e);
}

/* ---------------------------------------------------------------- controllers (3) */
static void songpos(Editor *e, int p)
{
    MymSong *s = e->song;
    int len = s->length ? s->length : 256;
    if (p > len - 1) p = len - 1;
    if (e->playing && s->state[ST_JAM]) {
        player_poke(ST_SONGPOS, (uint8_t)p);
        player_poke(0x26, (uint8_t)(s->state[0x1B] ? p + 1 : p));
        if (s->state[0x1B])
            for (int t = 0; t < 4; t++) player_poke(0x34 + t, s->songlist[p][t]);
        e->songpos = p;
        s->state[ST_SONGPOS] = (uint8_t)p;
        song_view_redraw(e);
        return;
    }
    ed_set_songpos(e, p);
    memcpy(s->state + 0x34, s->songlist[p], 4);
    if (e->playing) {
        player_poke(ST_SONGPOS, (uint8_t)p);
        player_poke(0x26, (uint8_t)(p + 1));
        for (int t = 0; t < 4; t++) {
            player_poke(ST_CURPATT + t, s->songlist[p][t]);
            player_poke(0x34 + t, s->songlist[p][t]);
        }
    }
}

static void instrument_cc(Editor *e, int ch, int cc, int v)
{
    MymSong *s = e->song;
    int list[5];
    if (!tracks_on(s, ch, list)) return;
    int t = list[0];                                   /* the channel's first track, a YM one */
    int k = s->state[INST[t]];
    if (t >= 3 || k == INST_DRUMS || k == INST_OFF) return;
    uint8_t *r = mym_inst(s, k);
    if (cc >= 60 && cc <= 67) r[IN_SEQ + cc - 60] = (uint8_t)(v >> 1);
    else switch (cc) {
    case 109: r[IN_VOLUME] = (uint8_t)(15 - (v >> 3)); break;
    case 110: r[IN_SEQSPEED] = (uint8_t)((v >> 2) + 1); break;
    case 111: r[IN_DIGI] = (uint8_t)(v / 15); break;
    case 112: r[IN_DIGIRATE] = (uint8_t)(0x97 - v); break;
    case 113: r[IN_BUZZWAVE] = (uint8_t)(v >> 3); break;
    case 114: r[IN_STARTSYNC] = (uint8_t)(v >> 6); break;
    case 115: r[IN_DETCOARSE] = (uint8_t)(v - 64); break;
    case 116: r[IN_DETFINE] = (uint8_t)(v - 64); break;
    case 117: r[IN_PULSEWIDTH] = (uint8_t)(v * 2); break;
    default: return;
    }
    ed_changed(e);                                     /* (the song's instrument: kept) */
    inst_panel_refresh(e);
    for (int y = 0; y < 3; y++) player_set_channel_byte(y, 122, 0);   /* their next note reloads it */
}

static void controller(Editor *e, int ch, int cc, int v)
{
    MymSong *s = e->song;
    if (!(s->state[0x1F] & 4)) return;                 /* (Config: controllers off) */
    if (cc >= 60) { instrument_cc(e, ch, cc, v); return; }
    int dma_on = s->state[ST_DMAMODE] >= 1 && s->state[ST_DMAMODE] <= 3;
    if (cc >= 16 && cc <= 20) {                        /* mutes */
        int bit = 1 << (cc - 16);
        uint8_t was = s->state[ST_MUTES];
        if (v < 32) s->state[ST_MUTES] |= (uint8_t)bit; else s->state[ST_MUTES] &= (uint8_t)~bit;
        if (s->state[ST_MUTES] != was) {
            if (e->sound) player_note(MYM_NOTE_OFF, 0, cc - 16);
            resync(e);
            ed_refresh_controls(e);
        }
        return;
    }
    int sv = (v - 64) >> 1;                            /* (arithmetic: -32..+31) */
    switch (cc) {
    case 21: s->state[ST_SPEED] = (uint8_t)((v >> 3) + 2); resync(e); ed_refresh_controls(e); break;
    case 22: songpos(e, v); break;
    case 25:
        if (s->state[ST_SCROLL] && e->playing) break;
        e->row = v >> 1;
        pattern_view_redraw(e);
        break;
    case 28: case 29: case 30: case 31:                /* noise transpose: all, or A / B / C */
        for (int t = 0; t < 3; t++)
            if (cc == 28 || cc - 29 == t) player_set_channel_byte(t, 92, (uint8_t)-sv);
        break;
    case 32: case 33: case 34: case 35:                /* transpose */
        for (int t = 0; t < 3; t++)
            if (cc == 32 || cc - 33 == t) player_set_channel_byte(t, 93, (uint8_t)sv);
        break;
    case 36: case 37: player_set_channel_byte(3, 22 + (cc - 36), (uint8_t)sv); break;
    case 38: case 39: case 40: case 41:                /* track volumes (attenuations) */
        for (int t = 0; t < 3; t++)
            if (cc == 38 || cc - 39 == t) player_set_channel_byte(t, 94, (uint8_t)(15 - (v >> 3)));
        if (cc == 38) {
            player_set_channel_byte(3, 24, (uint8_t)(8 - v / 15));
            player_set_channel_byte(3, 25, (uint8_t)(8 - v / 15));
        }
        break;
    case 42: case 43: player_set_channel_byte(3, 24 + (cc - 42), (uint8_t)(8 - v / 15)); break;
    case 44: case 45: case 46: case 47: {              /* next patterns (jam) */
        uint8_t p = v == 126 ? MYM_PAT_NOTEOFF : v == 127 ? MYM_PAT_EMPTY : (uint8_t)v;
        s->state[0x34 + cc - 44] = p;
        if (e->playing) player_poke(0x34 + cc - 44, p);
        break;
    }
    case 48: if (dma_on) player_microwire((uint16_t)(0x4C0 | (v * 41 / 128))); break;   /* LMC1992 */
    case 49:
        if (!dma_on) break;
        if (v < 64) { player_microwire((uint16_t)(0x500 | (v * 21 / 64))); player_microwire(0x554); }
        else { player_microwire((uint16_t)(0x540 | ((127 - v) * 21 / 64))); player_microwire(0x514); }
        break;
    case 50: if (dma_on) player_microwire((uint16_t)(0x440 | v / 10)); break;
    case 51: if (dma_on) player_microwire((uint16_t)(0x480 | v / 10)); break;
    default: break;                                    /* (23, 24, 26: disabled; 27: the ST's mouse pointer) */
    }
}

/* ---------------------------------------------------------------- clock, start / stop, position (4, 6) */
static void latency(Editor *e)
{
    static const uint8_t f8 = 0xF8;
    for (int i = 0; i < e->song->state[0x39]; i++)
        if (player_clock_in()) midi_send(&f8, 1);
}

static void start(Editor *e, gboolean from_top)
{
    if (e->playing) return;
    ed_set_edit(e, FALSE);
    if (from_top) ed_set_songpos(e, 0);
    ed_play(e, FALSE, FALSE);                          /* (sends FA) */
    latency(e);
}

static void stop(Editor *e)
{
    if (e->playing) ed_stop(e);                        /* (sends FC) */
    ed_set_edit(e, FALSE);
}

static void song_position(Editor *e, int spp)
{
    MymSong *s = e->song;
    int len = s->length ? s->length : 256, pos = spp >> 6, row = spp & 63;
    if (pos >= len) { pos = len - 1; row = 63; }
    ed_set_songpos(e, pos);
    memcpy(s->state + 0x34, s->songlist[pos], 4);
    e->row = row;
    e->play_row = row;
    if (e->playing) {
        player_poke(ST_SONGPOS, (uint8_t)pos);
        player_poke(0x26, (uint8_t)(pos + 1));
        for (int t = 0; t < 4; t++) {
            player_poke(ST_CURPATT + t, s->songlist[pos][t]);
            player_poke(0x34 + t, s->songlist[pos][t]);
            player_poke(0x2C + t, (uint8_t)row);
        }
        player_poke(0x01, (uint8_t)row);
        player_poke(0x30, 0);
    }
    pattern_view_redraw(e);
}

void ed_midi_in(Editor *e, const uint8_t *m, int n)
{
    MymSong *s = e->song;
    if (n < 1) return;
    uint8_t b = m[0];
    gboolean midi_clock = (s->state[0x1F] & 3) == 1;    /* external, MIDI (not Sync24) */
    check_table(s);
    if (b == 0xFF) { stop(e); return; }                /* (reset: always) */
    if (b == 0xF0) {                                   /* MMC: F0 7F 7F 06 cmd F7, in any clock mode */
        if (n == 6 && m[1] == 0x7F && m[2] == 0x7F && m[3] == 0x06) {
            if (m[4] == 0x01) stop(e);
            else if (m[4] == 0x02) start(e, TRUE);
        }
        return;
    }
    if (b >= 0xF8) {
        if (!midi_clock) return;
        static const uint8_t f8 = 0xF8;
        switch (b) {
        case 0xF8: if (player_clock_in()) midi_send(&f8, 1); break;     /* one tick, and passed on */
        case 0xFA: start(e, FALSE); break;
        case 0xFC: if (e->playing) stop(e); break;
        case 0xFB:                                     /* continue: where it was */
            if (e->sound) {
                player_resume_next();
                ed_play_at(e, FALSE, FALSE, e->play_row);
                latency(e);
            }
            break;
        }
        return;
    }
    if (b == 0xF2 && n >= 3) { if (midi_clock) song_position(e, m[1] | m[2] << 7); return; }
    int ch = b & 15;
    switch (b & 0xF0) {
    case 0x90: if (n >= 3) { if (m[2]) note_on(e, ch, m[1]); else note_off(e, ch, m[1]); } break;
    case 0x80: if (n >= 3) note_off(e, ch, m[1]); break;
    case 0xC0: if (n >= 2) program(e, ch, m[1]); break;
    case 0xB0: if (n >= 3) controller(e, ch, m[1], m[2]); break;
    default: break;                                    /* (pressure, pitch bend: not used) */
    }
}
