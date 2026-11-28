# Using mymgtk

mymgtk edits music for gwEm's maxYMiser: the Atari ST's YM2149 sound chip (three square-wave channels with
noise and the envelope "buzzer", and the MFP timers' effects: SID voices, sync buzzer, PWM, digidrums) and the
STe's DMA sample sound. It looks and works like maxYMiser FM 1.67, saves the same files byte for byte, and plays
them with gwEm's own replayer on an emulated STe. If you know maxYMiser, you know mymgtk; its manual applies.

## Building and installing

```sh
git clone https://github.com/kstenerud/Musashi ~/code/Musashi   # the 68000 (or make MUSASHI=<its folder>)
make                                                              # needs GTK 4, libadwaita, SDL2, ALSA
./mymgtk [song.snd]
sudo make install                                                 # or PREFIX=~/.local make install
tools/build-flatpak.sh --install                                  # or a Flatpak (GNOME 51 SDK)
```

## The screen

It started from maxYMiser's screen and has been modernised where that helps:

- **The header bar:** undo and redo; the transport (**Song** plays the song, **Pattern** loops the patterns
  shown, **Stop**, **Record**: the keys write notes, the button turns red); the **MIDI** ports, **Export WAV**
  (its menu: **Export SNDH for Demos…**, below) and the **Examples**.
- **Top left: the panels**, a tab each. Their controls are named in words rather than maxYMiser's
  abbreviations; hover over one for more:
  - **Song:** the song list, its length and where it repeats from, speed, replay rate, normal or jam mode, the
    play time, and the mutes.
  - **Config:** whether the pattern follows playback, which channels may use timer effects, STe DMA sound, MIDI
    in and sync, the year in saved files, and saving all that as the defaults.
  - **Transpose:** pick where (track, pattern, song or block) and which notes (all, or the current instrument's),
    then semitone or octave up or down, louder or quieter.
  - **Adv. Edit:** copy an instrument, or replace one with another in the notes; expand or shrink a pattern's
    rows; how a paste meets what's there (overwrite, overlay, underlay) and which columns cut and paste touch.
  - **Seq/Sample:** the sequence generator and Morph; the DIGIDRUMS sample's volume, pitch, conversions,
    and (mymgtk's own) trimming the silence from its ends or reversing it.
  - **Zap/Pack:** clear the song or the instruments; tidy up (maxYMiser's Squish: duplicates merged, gaps
    closed).
  - **Disk:** load and save SNDH tunes, voice sets (.myv), song data (.mys) and instruments (.myi).
  - **Help** (every key) and **About** (title and artist).
- **Right: the instruments.** All 32 in one list, in maxYMiser's banks of eight (the keypad's 1-8 pick in the
  current bank); click a name (or its number) to pick it, double-click it to rename it, right-click it to copy,
  paste or clear the instrument (its settings and sequence numbers; the sequences themselves stay where they are). Under it the instrument editor (the de-tune matrix: which of
  square, buzzer and timer each modulation acts on), its eight sequence numbers (dimmed when none; hover for a
  look at the sequence, click to show it in the SEQUENCE EDITOR, double-click to edit it there, right-click to copy, paste or clear the sequence (pasting on
  none takes the first unused sequence), N for the first unused), a **Plays:** line decoding what it plays (the
  square, noise and buzzer its mixer sequence turns on, its timer effect — SID, sync-buzzer, PWM, digidrum, FM —
  and its arpeggio, vibrato or fixed pitch), its parameters,
  DIGIDRUMS (a button for each of the 8 samples: the current one lit, empty ones dimmed; double-click one to load a sample into it, right-click
  one, or anywhere in DIGIDRUMS, to copy, paste, clear, trim the silence from the ends of, or reverse its sample) and the SEQUENCE
  EDITOR (right-click a step to insert a step there, a copy of it, or delete it: as Insert and Delete).
- **Bottom: the channels.** YM A, B and C, and the STe DMA track when it's on. A YM row is
  `note instrument volume effect effect`; a DMA row is two channels of `note sample volume`. The line under
  each channel's name says which column is which (Nt In V Fx1 Fx2; Nt S V), in the fields' colours, and the
  channel and field the cursor is in are lit. Click a channel's name to mute it (its header turns red) and again
  to hear it; right-click it to solo it (the other channels muted), and again to hear them all; the DMA track's mutes both its channels (Shift+R and Shift+T mute them one at a time). Under the channels, a line says what the field under the cursor
  holds, in words. Right-click a cell (a channel's note, instrument, volume and effects on one row; on the DMA track one
  channel's note, sample and volume) to copy, paste or clear it; inside the marked block (Alt+Down) the menu
  cuts, copies, pastes or clears the block instead, and anywhere "Paste block here" pastes the block copied. Double-click an instrument number in a pattern to pick that instrument (a DMA sample
  number: that DIGIDRUMS sample). **Ctrl+= / Ctrl+- / Ctrl+0** (or Ctrl+scroll) make their text bigger, smaller or as it was.

## Getting started

1. Open **Examples → First Steps** and press **Return**: the song plays; **Space** stops.
2. Press **Space** to record (the REC buttons light up), pick an instrument (keypad 1-8, or click it), and play the
   keys: Z to M and Q to P are two octaves, F1-F8 choose the octave. Notes sound as you type them.
3. In the instrument and volume columns type hex digits; in an effect column a letter or digit, then its value
   (Help → FX lists the effects).
4. **Song** shows the song list: each position names a pattern for each track (BackSpace an empty one, Caps
   Lock a note-off, N the first unused pattern). Double-click a pattern number to edit that pattern in the channels. Right-click one to copy, paste or clear
   the pattern (everywhere the song uses it; pasting on a preset takes the first unused pattern). Right-click a position's
   number (or any cell) to insert a position there, a copy of it or an empty one, or to delete it (Insert and
   Delete do the same).
5. Save with **Disk → Save → SNDH tune** (or Ctrl+S): the file any SNDH player plays, and maxYMiser and mymgtk open.

The **Help** panel lists every key. maxYMiser's are taken by their place on the keyboard, so they sit where they
did on the ST, whatever your keyboard's layout. Page Up and Page Down stand in for the ST's Help and Undo keys.

## Export SNDH for Demos

**Export SNDH for Demos…** (the arrow beside Export WAV) saves the song as the SNDH that Disk Op. saves (with
its Time box, never ICE-packed), plus an SNDH `FLAG` tag that tells demo tools, such as STudio's Demo
Construction Kit, which MFP timers the tune drives (Timers A, B, D: the timer effects allowed in Config, and any
`Y` effect in the song), and whether it uses STe DMA sound and the LMC1992 (`U`). Without one a demo tool must
assume a maxYMiser tune uses Timers A, B and D. maxYMiser itself writes no FLAG tag, so this is an export; Disk
Op.'s save is unchanged, and the song's file stays the one you opened. The tag goes in the header's spare bytes
after the title or the artist, so one of them must be 15 characters or fewer. Details: `docs/re/formats.md` 6.6.
From the command line: `make tests/resave; tests/resave --demo SONG.SND OUT.SND` (or `SONG.MYS SONG.MYV OUT.SND`).

## More

- `docs/sound.md`: how it plays (the emulated STe, Export WAV, edits while playing).
- `docs/midi.md`: MIDI.
- `docs/re/`: maxYMiser's file formats and behaviour, as read from its code (the reference for this program).
- mymgtk's own settings (the last folder used, the MIDI ports) are in `~/.config/mymgtk/mymgtk.ini`;
  maxYMiser's configuration is `~/.config/mymgtk/MYM.CNF`, in its own format (Config → Save as defaults).
