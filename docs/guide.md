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

maxYMiser's layout:

- **Top left: the panels.** The buttons beside them choose the panel:
  - **About:** the song's title and artist.
  - **Help:** the keys and effects.
  - **Normal:** the song list, length, repeat, speed, TC rate, mutes and play clock.
  - **Config:** scroll, timers, STe DMA mode, MIDI.
  - **Zap/Pack:** clear the song, squish it.
  - **Transps.:** transpose and change volumes.
  - **Adv.Edit:** instrument copy and remap, expand/shrink, paste mode and column mask.
  - **Disk Op.:** load and save SNDH, .MYS songs, .MYV voice sets, .MYI instruments.
  - **S.E.Ext.:** the sequence generator, Morph, the sample editor.

  The other buttons play, stop and record.
- **Right: the instruments.** The names in four banks, the instrument editor (the de-tune matrix: which of
  square, buzzer and timer each modulation acts on), its eight sequences and parameters, DIGIDRUMS (the 8
  samples: a button each, the current one lit, empty ones dimmed), and the SEQUENCE EDITOR.

The layout started from maxYMiser's and is being modernised where that makes it easier to use; the files, the
sound and the keys stay maxYMiser's.
- **Bottom: the channels.** YM A, B and C, and the STe DMA track when it's on. A YM row is
  `note instrument volume effect effect`; a DMA row is two channels of `note sample volume`. The line under
  each channel's name says which column is which (Nt In V Fx1 Fx2; Nt S V), in the fields' colours.

The header bar has mymgtk's own additions: undo and redo, the **MIDI** ports, **Export WAV**, and the
**Examples** (`examples/README.md`).

## Getting started

1. Open **Examples → First Steps** and press **Return**: the song plays; **Space** stops.
2. Press **Space** to record (the REC buttons light up), pick an instrument (keypad 1-8, or click it), and play the
   keys: Z to M and Q to P are two octaves, F1-F8 choose the octave. Notes sound as you type them.
3. In the instrument and volume columns type hex digits; in an effect column a letter or digit, then its value
   (Help → FX lists the effects).
4. **Normal** shows the song list: each position names a pattern for each track (BackSpace an empty one, Caps
   Lock a note-off, N the first unused pattern).
5. Save with **Disk Op. → SNDH** (or Ctrl+S): the file any SNDH player plays, and maxYMiser and mymgtk open.

The **Help** panel lists every key. maxYMiser's are taken by their place on the keyboard, so they sit where they
did on the ST, whatever your keyboard's layout. Page Up and Page Down stand in for the ST's Help and Undo keys.

## More

- `docs/sound.md`: how it plays (the emulated STe, Export WAV, edits while playing).
- `docs/midi.md`: MIDI.
- `docs/re/`: maxYMiser's file formats and behaviour, as read from its code (the reference for this program).
- mymgtk's own settings (the last folder used, the MIDI ports) are in `~/.config/mymgtk/mymgtk.ini`;
  maxYMiser's configuration is `~/.config/mymgtk/MYM.CNF`, in its own format (Config → Save CNF).
