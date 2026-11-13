# mymgtk: a modern editor for maxYMiser music

A GTK4/libadwaita editor for Linux with feature parity with gwEm's maxYMiser FM v1.67 (Atari ST/STe/Falcon),
a clean modern UI, and 100% file compatibility: it loads and saves maxYMiser's SNDH, .MYS, .MYV and .MYI files,
and sounds exactly like maxYMiser. It is modelled on SIDMonkey/the GTK GoatTracker (`~/goattracker`): an
engine without GTK, front-end files that only draw and edit the engine's data. "mymgtk" is a working name.

maxYMiser's editor has no published source. Its behaviour is recovered by disassembly (Capstone, as for
SuperFly64), from the manual and from the editor's own help. Its replayer's source is public
(github.com/gwEm303/maxYMiser_replay, tag 1.67), which documents the song and voice formats and is what we run
for sound.

## What's established (2026-11-12)

- **The editor**: `MYM_2MB.PRG` etc. are UPX 3.95 packed; `upx -d` gives 290KB of 68000 (no symbols).
  `tools/dis.py` disassembles it by recursive descent (25k instructions reached; the first 100KB is graphics
  and fonts; the UI is one 5000-instruction jump-table dispatcher, `sub_2e96a`). `docs/re/editor-areas.txt` maps
  routines by hardware touched.
- **Files**: one loader (`sub_34ed4`, depacks ICE) and one write call (`sub_351ee`) used by five writers:
  SNDH `sub_342cc`, .MYV `sub_34478`, .MYS `sub_34528`, .MYI `sub_34588`, MYM.CNF `sub_34612`; loaders
  `sub_346fc` (SNDH), `sub_349a6` (.MYV), `sub_34ae6` (.MYS), `sub_34bcc` (.MYI). ICE packing on close
  (`sub_35b5c`). The byte-level spec is `docs/re/formats.md`; `tools/mymfmt.py` rebuilds .MYS, .MYV and the
  SNDH pattern streams byte-identically from the examples.
- **Everything is a copy of the editor's memory**: song data = 64-byte state + 256×4 song list + length +
  repeat + RLE-packed patterns; voices = 32×64-byte instruments + digiparams + 128-byte sequences + 8 signed
  8-bit samples. The editor plays with the same replayer it saves into SNDH files (its play routines lie inside
  the `$edac`-byte SNDH code block), with the song in that layout after it.
- **The replayer**: the binary build of gwEm's source assembles byte-identical to `MYM_REPL.BIN` with vasm.
  The SNDH build is the same source; an SNDH's code block is a dump of the live replayer (its variables differ
  between saves), so SNDH saves embed the 1.67 code block as the editor does.
- **SNDH**: a wrapper format; only maxYMiser's own are editable. The editor finds `CONV` "maxYMiser by Gareth
  Morris (c) 20" in the first 200 bytes, `COMM`/`TITL` by search, and the data by the markers
  `MY M0|M1 INST`, `MYM0TRAK`, `MY M0|M1 DIGI`, so re-tagged files load.
- **Corpus**: sndh.atari.org's 2026 archive has 775 single-tune maxYMiser SNDHs (re-tagged by the archive), 37
  hand-built SNDHs carrying the replayer (not editor files), and the release has 6 untouched editor files and
  3 .MYS/.MYV pairs; the instrument library has 36 MYM0 .MYI files.
- **Features** (manual + editor help, `docs/re/editor-help.txt`): FT2-style pattern editor (3 YM tracks of
  note/instrument/volume/2 effects, plus the STe DMA track of 2×note/sample/volume), 2-D song list with preset
  patterns (empty, note off, jam loop), 32 instruments in 4 banks (de-tune matrix, 8 sequence kinds, params),
  sequence editor with generator/morph, 8 samples with a small sample editor (amplify, retune, YMise,
  sign/unsign, trim), 35 effects, transpose/remap/expand/shrink/paste modes, squish/zap, jam mode, MIDI in/out
  and controllers, Sync24, TC rate, channel mutes and solos.

## Decisions (Rob)

- Its own app, like SIDMonkey (not inside STudio; STudio can open it on a demo's tune later).
- Sound: gwEm's real replayer (assembled from his source) on an embedded cycle-counted 68000 with YM2149,
  MFP timer and STe DMA emulation, so it sounds exactly like the ST, timer effects included.
- **The UI started from maxYMiser's layout** (Rob, 2026-11-13: a starting point, not a rule; modernise it where
  that helps usability; files and sound stay exact): the panel area (About, Help,
  Normal, Config, Zap/Pack, Transps., Adv.Edit, Disk Op., S.E.Ext.) and the 2x7 button grid at the top left,
  the instrument selector (names + bank buttons 01-08 09-10 11-18 19-20), INST EDIT, the sequence numbers,
  parameters, DIGIDRUMS and the SEQUENCE EDITOR down the right, the channels at the bottom left. Reference
  screenshots of the original (in Hatari) are in the session's scratchpad, `mymorig/shots/`.
- **gwEm's replayer repo is public domain** (Rob, 2026-11-12): its source is in `third_party/`, and
  `tools/build-replay.sh` assembles both replayers; the SNDH code block comes out byte-identical to the one in
  the 1.67 editor (with the editor's MIDI/crossbar routines as labels before it), so nothing is taken from
  the editor binary.

## Architecture

- `src/model.[ch]`: the song and voices as raw byte arrays in the editor's layout, with accessors. No GTK.
- `src/format.[ch]` (M2): SNDH, .MYS, .MYV, .MYI, MYM.CNF; ICE depack and pack.
- `src/engine/` (M3): 68000 core, YM2149, MFP, DMA, the replayer image (built from gwEm's source with vasm,
  or taken from the user's maxYMiser), audio out.
- `src/ui/`: GTK only. Custom-drawn pattern and song grids, libadwaita panels for instruments, sequences,
  samples, settings.

## Milestones

1. **UI on the model** (now): window, pattern editor with FT2 keys, song list, instrument panel and sequence
   editor, editing the in-memory model; undo by snapshot comparison as in GoatTracker.
2. **Files**: load all four formats (and ICE), save byte-identical; tests over the release files and the
   corpus; generate more golden files by driving the real maxYMiser in Hatari (load archive tunes, save).
3. **Sound**: the emulated replayer; play song/pattern, jam notes (`manualplaynote`), mutes, seek; render to
   WAV; compare with Hatari playing the same SNDH.
4. **Editing parity**: every key command and menu function from the help and manual (transpose, advanced edit,
   squish/zap, sequence generator/morph, sample editor, jam mode).
5. **MIDI**: input, controllers, clock and note output (ALSA).
6. **Polish**: help, docs, desktop entry, Flatpak; STudio integration.

## Open questions

- The name: mymgtk for now (Rob, 2026-11-13); not "maxYMiser" (the app isn't gwEm's).
- The editor itself (not the replayer) may not be modified or redistributed: only notes about it are in the
  repo; its help text may be quoted (Rob, 2026-11-13).

## Progress

- **M1** (UI on the model): done, rebuilt to maxYMiser's layout.
- **M2** (files), so far: loading SNDH (the editor's rules: CONV, the MYM?INST/MYM0TRAK/MYM?DIGI markers),
  .MYS, .MYV (MYM1 and the old MYM0 layout, 4-bit samples), .MYI (MYM0-3), ICE-packed files; saving SNDH (the
  1.67 code block from source, header tags, "Ey up Grazey!!"), .MYS, .MYV, .MYI (MYM3), with the editor's
  pattern and sequence counts and each sample's trailing byte. Every release file saves back byte-identical
  (after the code block); of the 812 archive SNDHs, 655 load and all 186 MYM1 ones save back identical up to
  how the archive left their ends. The real maxYMiser loads an SNDH mymgtk saved.
- ICE packing on save: a port of the editor's packer, byte-identical with a file maxYMiser 1.67 packed
  (docs/re/formats.md 10); round-trips all 814 corpus files. Year as maxYMiser keeps it (a Config setting).
- MYM.CNF: maxYMiser's own format (checked on a file it saved), kept in ~/.config/mymgtk; Save CNF, Reload,
  the editor's defaults.
- **M2's last item, done 2026-11-13:** maxYMiser's first versions' SNDHs (no tags) import through their replayer's
  pointers (formats.md 6.4.1): all 121 of the archive's load (776 of its maxYMiser tunes in all; the other 35 are
  hand-built SNDHs carrying the replayer, not editor files); checked against the originals in Hatari
  (`tools/hatari-compare-sndh.sh`).
- **M3** (sound): done. gwEm's binary replayer on Musashi's 68000 in an emulated STe (`src/engine/`,
  `docs/sound.md`): the MFP's timers, the YM2149 and DMA/LMC1992 ported from Hatari 2.4.1 (Rob chose Hatari's
  measured table; mymgtk is GPL-3.0-or-later). Play song / pattern (from a position), stop, jam notes as typed,
  mutes, settings live, the pattern following, Normal's play clock saved as the SNDH TIME (as the editor:
  `sub_342cc` writes the clock's three digits). Checked against Hatari (`tools/hatari-compare.sh`): YM writes
  identical, timer periods equal, sound within 0.3 dB. SDL2 output.
- **M4** (editing parity), 2026-11-13: specs from the disassembly in `docs/re/keys.md`, `squish-seqgen.md`,
  `samples.md`. Done: the pattern editor's keys (physical positions = ST scancodes), the block (several tracks,
  marked downwards), track/pattern/block clipboards with paste modes and the column mask (bit 7 = note: mymgtk had
  it reversed), transposes (last instrument seen, wrap by 108), Delete/Insert/Backspace variants, drum entry,
  Add, jam mode keys (next position / pattern), mutes, Shift+N / Ctrl+N, keypad instruments, Ctrl panel keys, the
  sequence editor's keys and N; Zap's devastate (and new songs) with maxYMiser's defaults; squish; the
  sequence generator and Morph; samples as 32 KiB buffers with Start, and amplify (x sqrt 2, not 1.5 dB),
  tuning, YMise; edits reaching the replayer while it plays. Guarded where maxYMiser crashes or hangs (Morph on
  neighbours or across $80, a ramp of length 1, squish with song length 0, sequences pinned by a PWM field).
  Kept from mymgtk: Ctrl+Z undo (maxYMiser: Zap/Pack), the Zap confirmation.
- **M4** finished 2026-11-13: the song editor's own keys (its key loop sub_21b2c: the cursor stays in the song,
  two digits per cell without moving on, Shift+arrows step a cell's pattern, Insert/Delete keep the repeat in
  step, Alt+Down/Up mark positions and Alt+F3/F4/F5 cut (to $FF), copy and paste them (up to the song's end)),
  Ctrl+L/P/U/V to their fields, Ctrl + keypad / * for the ST's ( ) banks, and Export WAV (header bar: once
  through to the loop, from the emulated ST).
- **M5** (MIDI), 2026-11-13: spec from the disassembly in `docs/re/midi.md`; `src/midi.c` (ALSA sequencer, raw
  bytes), `midiui.c` (the MIDI menu), `mididev.c` (input as maxYMiser), and in the engine tick hooks around each
  replayer call (`st_set_tick_hooks`: found in the instruction hook, no cycles added), the clock out, an external
  clock's ticks, microwire commands, and the DMA "mid" notes. The binary replayer doesn't parse the DMA track in
  mode 4 (only the editor's build does), so player.c parses it there as parsetrackste does. Checked: unit tests
  (clock rates, legato rules), and the app driven over ALSA (notes recorded, 96 clocks = 16 rows).
  Deviation: Sync24 can't be done. Kept from maxYMiser: "--" tracks still take their turn in the round robin.
- **M6** (polish), 2026-11-13: `docs/guide.md`; `make install` (program, examples in share/mymgtk, desktop entry,
  icon, metainfo); the Flatpak (`packaging/flatpak`, `tools/build-flatpak.sh`: GNOME 51, Musashi pinned, sound
  and the ALSA sequencer; checked running); STudio's music settings open a maxYMiser SNDH in mymgtk.
  The name stays mymgtk for now (Rob, 2026-11-13).
- **Examples** (2026-11-13): `examples/` (the Examples menu): three original songs (CC0) built by
  `tools/mkexamples.c` (First Steps: square/noise/arpeggios; Timer Effects: SID, sync-buzzer, PWM, buzzer;
  STe Drums: synthesised samples on two DMA channels, LMC treble) and gwEm's EXAMPLE1-3 as SNDH. Checked against
  Hatari (YM writes identical; sound correlation 0.89 and 0.94; 1.00 on a DMA timing test). `make test` checks
  they're what mkexamples makes and save back byte-identical. Found: a DMA note whose volume is above the song's
  DMA volume levels (state $38) is silent.
- **M3 leftovers** (live edits, WAV export, playing from the cursor row): done in M4.
- **ymonkey** (2026-11-13, Rob's plan `~/.claude/plans/harmonic-roaming-pike.md`): a beginner's front end on the
  engine, after SidMonkey. Rob chose: the mymgtk repo, binary `ymonkey`; recipes in the instruments' reserved
  bytes; plain ST with an optional STe drums lane. Y0: the reserved bytes are safe (`tests/test_reserved`,
  formats.md 3.1.1; bytes 56-63 aren't used, as a .MYI drops them). Y1: `arrange`, `roll`, `render` (Export WAV
  uses it). Y2: the window and arrangement. Y3: the piano roll, keyboard and MIDI, step entry. Y4: `recipe`, 22
  presets, the designer, Under the Hood, shared-noise/buzzer warnings. Y5: welcome screen, Start with a Beat
  (`starter.c`), Learn the YM, export. Y6: install, desktop entry, Flatpak (`io.github.robcowell.ymonkey`). The
  user guide is `docs/ymonkey.md`. Still to do: load and save a ymonkey SNDH in the real maxYMiser (in Hatari).
