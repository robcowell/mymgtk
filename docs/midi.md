# MIDI

mymgtk does what maxYMiser does with MIDI (the spec, from maxYMiser's code: `docs/re/midi.md`), through the ALSA
sequencer. It is an ALSA client, "mymgtk", with a port "mymgtk in" and a port "mymgtk out"; the **MIDI** menu in
the header bar connects them to your keyboards, synths and other programs (remembered by name, and connected
again when mymgtk starts), or connect them yourself with `aconnect` or a patchbay.

The settings are maxYMiser's, on the **Config** tab (saved with the song, and in MYM.CNF); maxYMiser's names
are in brackets:

| setting | |
|---|---|
| MIDI IN: Instrument, MIDI channel (Inst, Chan) | for each track (A, B, C, DMA 1, DMA 2): the MIDI channel (0-F = 1-16) and what its notes play: an instrument 01-20 (a sample 01-08 on the DMA tracks), `DD` a drum kit (each key from C-4 up plays C-4 with its own instrument), `00` off. Up/Down go ... 20, DD, 00, 01 ... |
| Respond to MIDI controllers (Ctrlrs) | |
| MIDI SYNC: Clock (Internal / MIDI clock / Sync24) | what drives playback |
| Latency (ticks) | ticks run at once when a MIDI start or continue arrives |

**Defaults → Use them for songs loaded too** (maxYMiser's Reload) puts the saved configuration back over each
song you load, MIDI settings included.

## In

- **Notes** play on the tracks set to their channel. Tracks sharing a channel take the notes in turn (A, B, C, DMA
  1, DMA 2: a plain round robin, as maxYMiser). Velocity isn't used; a note off cuts the track playing that note
  (drum kit tracks ignore note offs). In record mode notes are written at the cursor (the row playing, with
  Scroll on), and the cursor moves on by Add after each.
- **Program change** 0-31 sets the instrument of the channel's tracks to 01-20; 32 and up the drum kit.
- **Controllers** (with Respond to MIDI controllers on), on any channel: 16-20 mutes, 21 speed, 22 song position, 25 pattern position,
  28-31 noise transpose, 32-37 transpose, 38-43 volumes, 44-47 next patterns (jam), 48-51 the STe's LMC1992
  (volume, pan, bass, treble). On a track's channel (its instrument): 60-67 its sequences, 109-117 volume,
  sequence speed, digi sample and rate, buzzer wave, start sync, coarse and fine tune, pulse width.
- **MIDI clock**: each clock runs one replayer tick (a row is Speed clocks: 6 for 16th notes at 24 a beat), and
  is passed on. Start plays the song from the song position, Continue from where it stopped, Stop stops; song
  position pointer moves to its row (64 a pattern).
- **MMC** stop and play (device 7F) work in any clock mode.

## Out

- **Clock**: 6 a row while playing on the internal clock (spread over the row's ticks), start (FA) on every play,
  stop (FC) on every stop. No song position pointer is sent.
- **Notes**: with Config's STe DMA set to "MIDI out", the DMA track's two channels play MIDI notes on their
  channels instead of samples. A row with a sample number sends the old note's off before the new note; rows
  without one (after a note-off row) overlap, for legato on mono synths. The volume column sets the velocity
  (0 = 127, each step 16 less). On stop, the last note of each channel is turned off.

Not here: Sync24 (the ST's joystick and printer ports); in Sync24 mode playback waits for clocks that can't come.
