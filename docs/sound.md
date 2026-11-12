# Sound

mymgtk plays maxYMiser music the way maxYMiser does: gwEm's own replayer (the public-domain 1.67 source in
`third_party/`, assembled to `data/replay/MYM_REPL-1.67.bin`) runs on an emulated STe, with the song in its memory.
There is no TOS and nothing taken from the editor.

## Playing

| | |
|---|---|
| Return, PLAY SNG | play the song from the song position (Ctrl+Return: from the top) |
| the key left of 1, PLAY PTN | loop the patterns shown at the song position |
| Right Shift | record, and play the patterns (Ctrl: from the top) |
| Space, STOP | stop (when stopped, Space switches recording on and off) |
| note keys | the note sounds as you type it, with the current instrument (on the DMA track, the DIGIDRUMS sample) |
| mutes (Normal) | a muted track starts no new notes (the replayer's own channel mutes) |

With Config's Scroll on, the pattern follows playback; the row playing is marked. Normal's Time is the play
clock (from PLAY, held at STOP, M:SS up to 9:59 as on the ST). To give an SNDH its length, play the song to its
end, stop, tick Disk Op.'s Time and save: as in maxYMiser, the clock is what's written.

Settings changed while playing (speed, mutes, jam mode, edit volume, the TC rate) reach the replayer at once.
Edits to patterns, instruments and the song list take effect the next time you press play (the replayer
plays the song as it was when it started).

## The emulated machine (`src/engine/`, no GTK)

- `st.c`: Musashi's 68000 (github.com/kstenerud/Musashi, built from its clone; `MUSASHI=` in the Makefile) at
  the STe's 8.021247 MHz, every instruction rounded up to the ST's 4-cycle bus slots. A few 68000 instructions
  in low memory idle and take calls through a mailbox; the 200 Hz timer C tick calls the replayer at the song's
  TC rate exactly as gwEm's `PLAY_TC.S` does (a count of 200 less the rate each tick). GEMDOS Malloc, Mxalloc,
  Mfree and Sversion are answered in C; the cookie jar says STe.
- `mfp.c`: the MFP's timers A, B and D on their 2.4576 MHz crystal, with its interrupt registers: the timer
  effects (SID, sync-buzzer, FM, PWM, digidrums) run as on the ST.
- `ym2149.c`, `dmasound.c`: the YM2149 and the STe's DMA sound, microwire and LMC1992, ported from Hatari 2.4.1
  (`third_party/hatari/`): the YM's counters at 250 kHz, the volume table measured on a real ST, Hatari's
  filters and resampling, the DMA's FIFO and frames, the microwire's 16 µs shift, the LMC1992's volume and
  tone filter, and the mixing.
- `player.c`: the editor's calls (load, play, stop, jam, settings, position, clock), locked for the audio
  thread. Stopped, the replayer plays an empty pattern, so jammed notes sound (the binary replayer runs its
  instruments only while playing).
- `src/audio.c`: SDL2 output (48 kHz float stereo).

## Checked against Hatari

`tools/hatari-compare.sh SONG` plays a song in Hatari 2.4.1 (an STe with TOS 1.62, gwEm's `PLAY_BIN.S` at the
song's rate) and in the engine, and compares every YM register write and the sound. On 2026-11-12:

| song | YM writes | timer periods (cycles) | spectrogram correlation, level |
|---|---|---|---|
| gwEm's EXAMPLE3 | all 13493 identical, in order | (none) | 0.985, +0.1 dB |
| Proto, Metabuzz (sync-buzzer) | 11247 identical in order, then the same per register | 11428-11444 both | 0.818, 0.0 dB |
| Frequent, Sid Jensen (DMA, SID) | 16216 identical in order | 12196-12212 both | 0.982, -0.3 dB |
| Proto, Camel Trot (DMA) | all 44295 identical, in order | (none) | 0.645, -0.3 dB |

Where the order of writes parts, a timer effect's interrupt and the 200 Hz tick land in a different order,
which depends on when the replay started (Hatari's boot) and isn't a difference in the sound. The spectrogram
compares phase-blind: the noise generator's pattern and the tone counters' phases after boot are not the same
in the two, and noisy songs (Camel Trot's drums) score lower for it.
