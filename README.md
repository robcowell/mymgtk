# mymgtk

A modern Linux editor for maxYMiser music (Atari ST YM2149 and STe DMA), with the features of gwEm's maxYMiser
FM v1.67, loading and saving its files exactly. **How to use it: `docs/guide.md`.** The plan and what's done:
`docs/plan.md`.

Its screen started from maxYMiser's layout (the panels at the top left, the instruments down the right, the
channels below) and is modernised where that helps: the panels are tabs, the transport is in the header bar, all
32 instruments are in one list, a line describes the field under the cursor, and the channels zoom. It has the pattern editor (three YM tracks, and the STe DMA track when it's on;
FastTracker 2 keys), the song editor with its preset patterns, the instrument banks and editor (de-tune matrix,
sequences, parameters, digidrums), the sequence editor, transpose, remap, expand/shrink, zap, undo; loading and
saving maxYMiser's SNDH, .MYS, .MYV and .MYI files exactly as maxYMiser does (ICE-packed files load), and
importing the SNDHs of maxYMiser's first versions (2004-2006), which maxYMiser 1.67 can't load.

- **Sound** (`docs/sound.md`): gwEm's replayer runs on an emulated STe (Musashi's 68000, the MFP's timers, the
  YM2149 and the DMA sound as Hatari has them), so songs, timer effects and digidrums sound as on the ST. Play
  the song or a pattern, jam notes as you type, mute tracks, follow playback; checked against Hatari with
  `tools/hatari-compare.sh`.

- **Editing as maxYMiser** (M4): its keys, by their place on the keyboard (Help lists them; `docs/re/keys.md`):
  notes and drum entry, Add, the Delete/Insert/Backspace variants, track/pattern/block cut, copy and paste with
  the paste modes and column mask, transposes, jam mode, mutes, unused patterns, the keypad's instruments and
  the Control panel keys. Zap/Pack's squish; the sequence generator and Morph; the sequence editor's keys; the
  sample editor (amplify, tune by octave/semitone/eighth, YMise, Start), with samples kept as maxYMiser keeps
  them. Edits reach the replayer while it plays. Export WAV renders the song once through.
- **MIDI** (M5, `docs/midi.md`): as maxYMiser through ALSA: notes in (per-track channels, drum kits,
  recording), program change, controllers, MIDI clock in and out, start/stop/continue, song position, MMC, and the
  DMA track's notes out. The MIDI menu connects the ports.
- **Example songs** (`examples/README.md`, the Examples menu): three tunes written for mymgtk showing square,
  noise and arpeggios, the timer effects (SID, sync-buzzer, PWM), and STe DMA drums; and gwEm's own three
  examples. They're made in code by `tools/mkexamples.c` (`make examples`).

- **ymonkey** (`docs/ymonkey.md`): a second program on the same engine, for people new to ST music, as SidMonkey
  is beside GoatTracker. Songs are clips on voice lanes, notes go in a piano roll, and instruments come from a
  library of presets (leads, basses, chords, drums, the SID and sync-buzzer timer effects) with a designer, so
  there's no hex to learn first. It saves ordinary maxYMiser SNDHs, which open in mymgtk (its menu's "Open in
  mymgtk") when you want more control.

gwEm's replayer (public domain) is in `third_party/`; saved SNDH files carry it, assembled from that source.
The YM2149 and STe sound emulation is ported from Hatari (GPL-2.0-or-later, `third_party/hatari/`); mymgtk is
licensed GPL-3.0-or-later (`LICENSE`).

Building needs GTK 4, libadwaita, SDL2, ALSA and a clone of Musashi
(`git clone https://github.com/kstenerud/Musashi ~/code/Musashi`, or `make MUSASHI=<dir>`). `make install`
installs both programs with the examples, desktop entries and icons; `tools/build-flatpak.sh [mymgtk|ymonkey]
--install` makes a Flatpak.
STudio, a separate Atari ST project, opens a demo's maxYMiser tune in mymgtk.

maxYMiser is © gwEm (Gareth Morris); this is an independent editor for its files. Music made with maxYMiser's
sound should credit maxYMiser, as its licence asks.
