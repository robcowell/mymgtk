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
  and the **Examples**.
- **Top left: the panels**, a tab each:
  - **Song:** the song list, length and repeat, speed, TC rate, mutes and the play clock.
  - **Config:** scroll, timers, STe DMA, MIDI.
  - **Transpose:** transpose and volume changes.
  - **Adv. Edit:** instrument copy and remap, expand/shrink, paste mode and column mask.
  - **Seq/Sample:** the sequence generator, Morph, the sample editor.
  - **Zap/Pack:** clear the song or the instruments; squish.
  - **Disk:** load and save SNDH, .MYS songs, .MYV voice sets, .MYI instruments.
  - **Help** (every key) and **About** (title and artist).
- **Right: the instruments.** All 32 in one list, in maxYMiser's banks of eight (the keypad's 1-8 pick in the
  current bank); click a name (or its number) to pick it, double-click it to rename it. Under it the instrument editor (the de-tune matrix: which of
  square, buzzer and timer each modulation acts on), its eight sequence numbers (dimmed when none; hover for a
  look at the sequence, click to show it in the SEQUENCE EDITOR, double-click to edit it there, N for the first unused), its parameters,
  DIGIDRUMS (a button for each of the 8 samples: the current one lit, empty ones dimmed; double-click one to load a sample into it) and the SEQUENCE
  EDITOR.
- **Bottom: the channels.** YM A, B and C, and the STe DMA track when it's on. A YM row is
  `note instrument volume effect effect`; a DMA row is two channels of `note sample volume`. The line under
  each channel's name says which column is which (Nt In V Fx1 Fx2; Nt S V), in the fields' colours, and the
  channel and field the cursor is in are lit. Click a channel's name to mute it (its header turns red) and again
  to hear it; right-click it to solo it (the other channels muted), and again to hear them all; the DMA track's mutes both its channels (Shift+R and Shift+T mute them one at a time). Under the channels, a line says what the field under the cursor
  holds, in words. Double-click an instrument number in a pattern to pick that instrument (a DMA sample
  number: that DIGIDRUMS sample). **Ctrl+= / Ctrl+- / Ctrl+0** (or Ctrl+scroll) make their text bigger, smaller or as it was.

## Getting started

1. Open **Examples → First Steps** and press **Return**: the song plays; **Space** stops.
2. Press **Space** to record (the REC buttons light up), pick an instrument (keypad 1-8, or click it), and play the
   keys: Z to M and Q to P are two octaves, F1-F8 choose the octave. Notes sound as you type them.
3. In the instrument and volume columns type hex digits; in an effect column a letter or digit, then its value
   (Help → FX lists the effects).
4. **Song** shows the song list: each position names a pattern for each track (BackSpace an empty one, Caps
   Lock a note-off, N the first unused pattern). Double-click a pattern number to edit that pattern in the channels.
5. Save with **Disk Op. → SNDH** (or Ctrl+S): the file any SNDH player plays, and maxYMiser and mymgtk open.

The **Help** panel lists every key. maxYMiser's are taken by their place on the keyboard, so they sit where they
did on the ST, whatever your keyboard's layout. Page Up and Page Down stand in for the ST's Help and Undo keys.

## More

- `docs/sound.md`: how it plays (the emulated STe, Export WAV, edits while playing).
- `docs/midi.md`: MIDI.
- `docs/re/`: maxYMiser's file formats and behaviour, as read from its code (the reference for this program).
- mymgtk's own settings (the last folder used, the MIDI ports) are in `~/.config/mymgtk/mymgtk.ini`;
  maxYMiser's configuration is `~/.config/mymgtk/MYM.CNF`, in its own format (Config → Save CNF).
