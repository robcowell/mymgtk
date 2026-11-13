/* Playback for the editor: the song in the emulated ST, played by gwEm's binary replayer (st.h). Like
 * maxYMiser, the song's tracker state lives in the replayer's memory: playing, stopping and jamming are the
 * replayer's own calls, and the editor's settings (mutes, speed, jam mode, edit volume) are copied into that
 * state as they change. Every call locks; player_render is for the audio thread. No GTK. */
#ifndef MYM_PLAYER_H
#define MYM_PLAYER_H

#include <stdbool.h>
#include <stdint.h>

#include "model.h"

void player_open(uint32_t output_rate);
/* the song into the machine, the replayer initialised and stopped (ready to jam: it plays an empty pattern) */
const char *player_load(const MymSong *s);
/* (re)load s and play from a song position; pattern: loop the patterns shown (the state's current patterns) */
const char *player_play(const MymSong *s, int songpos, bool pattern);
/* the same, the patterns starting at a row (the play position, as maxYMiser's Shift+# sets it) */
const char *player_play_at(const MymSong *s, int songpos, bool pattern, int row);
void player_stop(void);
/* a byte of the playing replayer's tracker state (jam mode's next position and patterns, a jump) */
void player_poke(int off, uint8_t v);
int player_peek(int off);
void player_note(int note, int inst, int track);       /* manual play (the replayer's manualplaynote) */
void player_sync(const MymSong *s);                    /* the live settings into the replayer's state */
/* an edited song into the running replayer: song list, patterns, instruments, sequences, samples and the live
 * settings, as maxYMiser edits its own memory while it plays. false if it can't be (a sample's length, the DMA
 * mode or volume levels, or the timers changed: the replayer sets those up at INIT): load or play it again. */
bool player_update(const MymSong *s);
bool player_position(int *songpos, int *row);          /* true while playing */
bool player_loaded(void);
uint32_t player_rate(void);                            /* the output rate */
void player_render(float *out, int frames);            /* stereo, interleaved */
const char *player_error(void);
/* the play clock (Normal's Time): seconds of emulated time since PLAY, held at STOP; Disk Op. saves it as the
 * SNDH's TIME when Time is ticked, as maxYMiser does */
double player_clock(void);

/* MIDI (docs/re/midi.md): bytes out (the clock while playing, start/stop, the DMA "mid" mode's notes) go to out,
 * called from the audio thread with the player locked */
void player_set_midi_out(void (*out)(const uint8_t *, int));
bool player_clock_in(void);
void player_resume_next(void);                    /* the next play sends MIDI continue (FB), not start */                       /* a clock received: one replayer call, if playing */
/* the replayer's channel buffers (t 0-2 YM A-C, 3 the DMA track): transposes, volumes, the note playing */
int player_channel_byte(int t, int off);
void player_set_channel_byte(int t, int off, uint8_t v);
void player_microwire(uint16_t cmd);              /* an LMC1992 command (STe volume, pan, bass, treble) */

#endif
