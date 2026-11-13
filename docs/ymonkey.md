# ymonkey

ymonkey is for people new to Atari ST music. Songs are clips on three voice lanes, notes go in a piano roll, and
instruments come from a library of ST sounds with plain controls, so there's no hex and no tables to learn
first. It's a second front end on mymgtk's engine, in the same way SidMonkey sits beside GoatTracker
(`~/goattracker`). It edits the song data directly, so every song it saves is an ordinary maxYMiser SNDH. That
file opens in maxYMiser on an ST, in mymgtk, and from STudio. A good path is to start in ymonkey and open the
song in mymgtk when you want more control.

| | ymonkey | mymgtk |
|---|---|---|
| For | newcomers, quick sketches | everything maxYMiser does |
| Notes | piano roll | pattern editor (FastTracker 2 keys) |
| Instruments | presets and a designer | every field and sequence |
| Effects | glide, chords, volume | all 35 |
| STe DMA | one channel of sampled drums | both channels, all modes |

## Building

`make` builds both programs; `./ymonkey [song.snd]` runs it. `make install` installs both, and
`tools/build-flatpak.sh ymonkey --install` makes its Flatpak.

## The window

- **The arrangement** (top). There's a lane for each voice: A, B and C, plus "Drums (STe)" when the **STe drums**
  switch is on. Each song position is a column, laid out in time, so a position that plays faster is narrower.
  A clip is the pattern a voice plays at that position.
  - Click a clip to see its notes. Drag it to move it; Ctrl+drag makes a linked copy.
  - Double-click a clip to play from it. Double-click an empty spot (or press Enter there) to start a clip.
  - Right-click a clip for: Play from Here, Loop This Position, Repeat Next (linked), Copy Next (a new pattern), Make Unique, Transpose,
    Silence, Remove.
  - Right-click a position number for: insert, repeat or copy the position, move it, delete it, and "Repeat
    the Song from Here" (the triangle on the ruler).
  - Click a lane's name to mute it.
  - **STe drums** follows the song: it's on when the song plays its fourth (DMA) column, which a song saved
    for a plain ST doesn't. Turning it on for such a song starts the lane empty: maxYMiser fills an unused
    column with pattern 0, a voice's pattern, which would otherwise play as drums.
  - Above the lanes: the **Speed** (ticks a row, with the BPM at four rows a beat), the **Rate** (how often the
    player runs: 50 Hz is usual), and zoom (or Ctrl+scroll).
  - A linked clip shows ⧉ and how many times its pattern plays. Editing its notes changes every copy.
- **The piano roll** (below). It shows the selected clip's notes.
  - Click to add a note (drag to set its length).
  - Drag a note to move it, or drag its right edge to resize it.
  - Right-click or Delete removes a note. With a note selected, the arrows move it (Shift+Up/Down: an
    octave) and Ctrl+Left/Right resizes it.
  - The toolbar sets the instrument and length of new notes, and the selected note's **Effect** (a glide from
    the note before, or a chord: the voice flicks between the chord's notes) and **Volume**.
  - The drums lane shows a row per sample (1 kick, 2 snare, 3 closed hat, 4 open hat) instead of pitches.
- **Playing notes.** Click the keys on the left, or use the computer keyboard: two rows, as in trackers (Z is
  C, Q the C above, Page Up/Down change the octave). A MIDI controller works too (menu → MIDI Input). With
  **Step Entry** on, a note you play is written at the blue cursor, which moves on by the note length (click
  the ruler to move it).
- **Instruments** (right). The song's instruments are listed here; click ▶ to hear one.
  - **+** opens the library. Click a sound to hear it as a new instrument, as many times as you like; each try
    can be undone.
  - Below the list is the selected instrument's **designer**: the kind of sound (tone or a drum), what sounds
    (square, noise, buzzer), the volume envelope (attack, decay, sustain, loudness), a chord, vibrato, and a
    timer effect (SID, sync-buzzer, pulse width). A tone has more:
    - **Noise click:** a tick or more of noise as each note starts (a chiff, a pluck).
    - **Tremolo:** the volume wobbling once it settles, fast or slow.
    - **Octave:** up or down two octaves.
    - **Start of the note:** a blip up an octave or a fifth, a zip down from an octave, or a scoop up.
    - **Chord order:** up, down, or up and down.
    - **Vibrato speed** and the pulse width's **sweep speed**.
  - **Under the Hood** shows what the instrument is in maxYMiser's terms: its fields and sequences.
  - Under the name, **Plays:** says what the instrument plays: square, noise, buzzer, its timer effect (SID,
    sync-buzzer, PWM, digidrum, FM) and what moves its pitch. It's read from the instrument itself, so it works
    for any instrument; mymgtk's instrument panel shows the same line.
  - An instrument made or changed in mymgtk or maxYMiser shows as **Custom**, with that line in the list. ymonkey plays it as it is; you
    can rename it, or replace it with a preset.
- **The bottom bar** shows how much of what a song can hold this one uses, and the play time. **Shared parts**
  appears when more than one voice plays instruments that use the noise or the buzzer. The YM has only one of
  each, so those voices change each other's sound.

Space plays the song and stops; Shift+Space (or the ⟲ button by ▶) loops the selected position, every lane's clip
there, until you stop it (maxYMiser's pattern play). Escape stops, Ctrl+Z / Ctrl+Shift+Z undo and redo, and F1 opens **Learn the YM**: eight
short topics on the chip and on how a song is put together.

## Files

- **Save** writes an SNDH (`.snd`).
- **Export**:
  - **Audio** writes a WAV: a number of times through the song with a fade-out, normalised.
  - **SNDH Music File** sets its play time (players show it and stop there).
  - **maxYMiser Song and Voices** writes the `.MYS` + `.MYV` pair.
- **Open in mymgtk** saves the song and opens it in mymgtk. Save it there, then open it in ymonkey again to see
  the changes.

The welcome screen offers **Start with a Beat**, "My First Tune": chords, bass, drums and a lead over four
positions of Am F C G, made from presets (`src/starter.c`). It also offers an empty song (an empty clip in each
voice and a Square Lead), Open, and the examples.

## How it works

ymonkey's engine side has no GTK, and `make test` tests it:

- **`src/arrange.[ch]`** treats the song list as lanes:
  - A position plays 64 rows, unless a YM track breaks it early with `B`.
  - Normal play skips a `$FD` entry (formats.md 2.2).
  - Times come from the speed, the TC rate and `S` effects (the emulator starts a few ticks before the first
    row; the gaps between positions match it exactly).
  - The song list has no transpose, so transposing rewrites the notes, making the clip unique first.
- **`src/roll.[ch]`** turns a pattern into notes with lengths. A note sounds until the next note or a note off.
  - Rows that aren't part of a note are kept and written back as they were, so every pattern of the examples
    round-trips byte for byte.
  - Glide is `P` (rates 04, 10, 40). A chord is `X`: 47 major, 37 minor, 27 sus2, 57 sus4, 36 dim, 48 aug,
    F7 power, FC octave.
- **`src/recipe.[ch]`** builds an instrument and its sequences from a recipe:
  - **Mixer words:** `0100` square, `1000` noise, `0010` buzzer, timer type 5 SID, B sync-buzzer, 9 PWM, D
    digidrum.
  - **Sequences:** identical ones are shared, the instrument's own are reused, and ones it no longer needs that
    nothing else uses are freed.
  - **Where the recipe goes:** the instrument's reserved bytes 22-31 and 42-47 (formats.md 3.1.1). That's
    `'Y'`, a version, the preset, 9 parameter bytes, and a checksum of what it built.
  - **Why that's safe:** the replayer never reads those bytes (`tests/test_reserved`: the same YM writes with
    them scrambled), a .MYI keeps them, and an instrument changed elsewhere fails the checksum.
  - **The drums:** the same shapes as mymgtk's example kit (a falling fixed-frequency square, noise). Digidrums
    and the STe kit are synthesised samples.
- **`src/starter.[ch]`** makes the new songs. **`src/render.[ch]`** renders offline; mymgtk's Export WAV uses
  it too.

The parameter bytes (record 25-31, 42-43):

| byte | bits |
|---|---|
| 0 | kind (0 tone, 1 kick, 2 snare, 3 hi-hat, 4 tom, 5 noise sweep, 6 sampled drum) · timer effect << 4 (0 none, 1 SID, 2 sync-buzzer, 3 PWM) · buzzer shape << 6 (8, A, C, E) |
| 1 | square · noise << 1 · buzzer << 2 · (chord speed - 1) << 3 · PWM sweep speed << 5 |
| 2 | attack · decay << 4 |
| 3 | sustain · attenuation << 4 |
| 4 | chord (0 none, 1 + the roll's chord type) · vibrato depth << 4 |
| 5 | vibrato delay · timer amount << 4 |
| 6 | noise pitch (0-31) · start of the note << 5 (0 plain, 1 octave blip, 2 fifth blip, 3 zip down, 4 scoop up) |
| 7 | drums: pitch drop (sampled drum: 0 kick, 1 snare) · sample slot << 4; a tone: noise click ticks · tremolo << 2 · tremolo slow << 4 |
| 8 | octave (3 bits, signed) · vibrato speed << 3 (0 normal, 1 fast, 2 slow, 3 slower) · chord order << 5 (0 up, 1 down, 2 up and down) |

Every one of these is 0 for the plain sound, so a recipe saved before they existed reads the same. The octave and
the start of the note go in the arpeggio sequence (the start's steps, then the chord or the note, from which it
repeats). On a sync-buzzer the arpeggio and vibrato also move the envelope, so it keeps its pitch to the timer.

The UI files are `src/ym*.c`:

| File | What it has |
|---|---|
| `ymui.c` | the window, undo (whole-song snapshots), files, MIDI (an ALSA client "ymonkey") |
| `ymarrange.c` | the arrangement |
| `ymroll.c` | the piano roll |
| `ymsound.c` | the instruments |
| `ymstart.c` | the welcome screen and Learn the YM |
| `ymexport.c` | export |

`MYMGTK_SCREENSHOT=<png>` (and `MYMGTK_SCREENSHOT_AFTER=<ms>`) works as in mymgtk.
