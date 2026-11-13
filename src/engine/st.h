/* The ST(e) that gwEm's replayer runs on: Musashi's 68000 with RAM, the YM2149, the MFP and the STe DMA sound
 * on its bus, a 200 Hz timer C tick that calls the replayer at the song's rate as maxYMiser does, and the few
 * GEMDOS calls the replayer makes (Malloc, Mxalloc, Mfree, Sversion). There is no TOS: a little 68000 code
 * written into low memory idles, takes calls through a mailbox and runs the timer C handler.
 *
 * One machine per process (Musashi is a single CPU). Not thread-safe: the caller locks. */
#ifndef MYM_ST_H
#define MYM_ST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "dmasound.h"
#include "mfp.h"
#include "ym2149.h"

#define ST_RAM_SIZE 0x400000u      /* 4 MB */
#define ST_REPLAY_ADDR 0x10000u

/* the binary replayer's entry points (sndh.s with BUILD_BIN=1) */
enum { REPLAY_INIT = 0, REPLAY_EXIT = 4, REPLAY_PLAY = 8, REPLAY_VOLUME = 12, REPLAY_NOTE = 16, REPLAY_NEXTPOS = 20 };

void st_open(uint32_t output_rate);
/* the replayer binary, a .MYV and a .MYS (as maxYMiser saves them) into RAM; the replayer isn't started */
const char *st_load(const uint8_t *replay, size_t rlen, const uint8_t *myv, size_t vlen, const uint8_t *mys, size_t slen);
/* call a replayer entry (REPLAY_*) with d0-d2, running the machine until it returns; false if it crashed */
bool st_call(int entry, uint32_t d0, uint32_t d1, uint32_t d2);
void st_set_rate(int hz);              /* the replayer is called at this rate (the song's TC Hz, <= 200) */
void st_ticking(bool on);              /* call the replayer from timer C */
/* run the machine until frames stereo frames are ready, into out (L, R interleaved) */
void st_render(float *out, int frames);
void st_mute(int channel, bool muted);
/* MIDI: functions called just before and just after each replayer call from timer C (clock out, note out) */
void st_set_tick_hooks(void (*pre)(void *), void (*post)(void *), void *ud);
void st_external_clock(bool on);       /* playing: the replayer runs on clocks received, not timer C */
void st_clock_tick(int n);             /* n clocks received: n replayer calls, one after another */
void st_microwire(uint16_t cmd);       /* an LMC1992 command onto the microwire (queued while it's busy) */ /* 0-2 the YM channels, 3 the DMA */
void st_trace(FILE *f);              /* log each YM register write: "cycle reg value pc" */
uint8_t *st_ram(void);
uint32_t st_song_addr(void);           /* where the .MYS is (its 64-byte state at +8) */
uint32_t st_voice_addr(void);
uint64_t st_cycles(void);
const char *st_crash(void);            /* why the 68000 stopped ("" if it hasn't) */
Ym2149 *st_ym(void);
DmaSound *st_dma(void);
Mfp *st_mfp(void);

#endif
