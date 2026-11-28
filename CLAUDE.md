# CLAUDE.md

mymgtk (working name) is a GTK4/libadwaita editor for gwEm's maxYMiser music (Atari ST YM2149/STe DMA), with
feature parity with maxYMiser FM v1.67, a clean modern UI and 100% file compatibility. Modelled on SIDMonkey /
the GTK GoatTracker in `~/goattracker`. The plan, decisions and milestones are `docs/plan.md`; the byte-level
formats are `docs/re/formats.md` (claims tagged [R] replayer source, [E] editor disassembly, [V] checked).

## Rules

- Missing libraries or tools: stop and ask Rob to install them, with the exact command. Don't vendor or work
  around them.
- The original maxYMiser is the reference for behaviour and files. Recover behaviour from the disassembly
  (`tools/dis.py` on the UPX-unpacked `MYM_2MB.PRG`), the manual and the editor's help (`docs/re/editor-help.txt`),
  and say which a claim comes from.
- Files must load and save byte-identically to maxYMiser's own: keep `docs/re/formats.md` and the tests in step
  with any change to `src/format.c`.
- The UI started from maxYMiser's layout, but it isn't bound to it: modernise it wherever that makes mymgtk easier
  to use (Rob, 2026-11-13). Files and sound stay exactly maxYMiser's; the keys stay maxYMiser's unless there's a
  good reason (say what changed and why in the docs).
- gwEm's replayer is public domain (`third_party/maxYMiser_replay-1.67`); `tools/build-replay.sh` assembles it
  into `data/replay/` (committed). The editor isn't: never copy its code or data. Its help text may be quoted (Rob, 2026-11-13: `docs/re/editor-help.txt`).
- `src/model.*`, `src/format.*` and `src/engine/` have no GTK; only the UI files include it.
- Sound must match the ST: the YM2149 and DMA/LMC1992 code is a port of Hatari 2.4.1 (GPL-2.0-or-later,
  `third_party/hatari/`; mymgtk is GPL-3.0-or-later). Keep it a port: change it only to follow Hatari, and
  check with `tools/hatari-compare.sh` (docs/sound.md has the last results).
- Musashi (the 68000) is used from its clone (`MUSASHI=`, default `~/code/Musashi`), configured by
  `src/engine/m68kconf_mym.h` and built into `build/musashi/`; not vendored.

## ymonkey

`ymonkey` (docs/ymonkey.md) is a second, beginner's front end on the same engine, like SidMonkey beside
GoatTracker. Its engine side has no GTK and is tested: `arrange.[ch]` (the song list as lanes of clips),
`roll.[ch]` (patterns as notes; unedited rows write back byte for byte), `recipe.[ch]` (instruments from presets
and a designer, the recipe in the reserved record bytes 22-31/42-47 with a checksum: formats.md 3.1.1),
`starter.[ch]` (new songs), `render.[ch]` (offline render, shared with mymgtk's Export WAV). Its UI is `ym*.c`
(`ym.h`); it saves ordinary maxYMiser SNDHs and never changes the formats.

## Build and test

```sh
make                         # ./mymgtk [file]   (MYMGTK_PANEL=<name> opens a panel); ./ymonkey [file]
tools/build-replay.sh        # reassemble data/replay/ from third_party/ (needs vasm)
make test MYMGTK_ORIG=<unpacked MYM_V167 folder> MYMGTK_ICE=<files maxYMiser ICE-packed>
tests/load_corpus <folder>   # how many SNDHs of a folder load (cc -Isrc tests/load_corpus.c src/model.o src/format.o)
make tests/play_wav tests/tomys
tests/play_wav REPLAY.BIN SONG.MYV SONG.MYS SECONDS OUT.WAV [TC]   # MYM_TRACE=<file> logs YM writes, MYM_RATE=<Hz>
make examples               # rebuild examples/ from tools/mkexamples.c (make test checks they match)
tools/hatari-compare-sndh.sh TUNE.SND [DIR]   # an SNDH in its own replayer (Hatari, at its TC rate) against mymgtk's import: YM writes per call, sound
tools/hatari-compare.sh SONG [DIR]   # the engine against Hatari (needs vasm, hatari, TOS, ffmpeg, PYTHON with numpy)
```

GUI checks without touching Rob's desktop (and `SDL_AUDIODRIVER=dummy` so nothing plays): `Xephyr :7 -screen 1400x900 &`, then run with `DISPLAY=:7
GDK_BACKEND=x11 GDK_DEBUG=no-portals HOME=<scratch>`; drive with `xdotool` (call `windowfocus` first);
`MYMGTK_SCREENSHOT=<png>` (and `MYMGTK_SCREENSHOT_AFTER=<ms>`) saves the window and quits.

## Architecture

- `model.[ch]`: the song and voices as raw bytes in the editor's own layout (state, song list, unpacked
  patterns of 8-byte rows, 64-byte instruments, 128-byte sequences, samples) with accessors.
- `format.[ch]`: loading .MYS, .MYV and maxYMiser SNDH files (the editor's rules: CONV names maxYMiser, the
  data found by its MYM?INST / MYM0TRAK / MYM?DIGI markers, sample pointers followed as the replayer does).
- `sndhflag.[ch]`: Export SNDH for Demos (mymgtk's own, formats.md 6.6): the normal SNDH plus an SNDH `FLAG` tag
  (timers from state $24 and `Y` effects, `e` DMA, `l` `U`, `y`) written into the title's (or artist's) zero
  padding, so nothing moves. Only that explicit export writes it; saving never does.
- `edit.[ch]`: transpose, volume, remap, copy, expand/shrink, zap, sample gain and sign (no GTK).
- `ice.[ch]`: Pack-Ice depacking, and packing as the editor packs (a line-by-line port of `sub_35b5c`;
  byte-identical with maxYMiser's own output: keep it so). `replay_data.c` (generated): the 1.67 SNDH code block.
- `ui.h`, `main.c` (the window in maxYMiser's layout, undo by snapshots, loading), `panels.c` (the panel area
  and its buttons: About, Help, Normal = the song editor, Config, Zap/Pack, Transps., Adv.Edit, Disk Op.,
  S.E.Ext.), `patternview.c` (the channels: custom-drawn, FT2 keys), `songview.c` (the 2-D song list),
  `instpanel.c` (the instrument selector and editor, DIGIDRUMS, the sequence editor), `widgets.c` (hex fields).
- `engine/` (docs/sound.md): `st.c` the machine (Musashi + RAM + the chips on the bus, timer C calling the
  replayer at the TC rate, GEMDOS in C), `mfp.c`, `ym2149.c`, `dmasound.c` (the last two from Hatari),
  `clocks.h` (the STe's clocks), `player.c` (play, stop, jam, sync settings, position, play clock; locked).
  `audio.c`: SDL2 output. Facts: the binary replayer (`MYM_REPL`, BUILD_BIN=1) runs instruments only while
  playing (stopped = an empty pattern playing); it waits on the microwire's rotating mask; saving clears the
  mutes byte (state $25), so the player copies the live settings bytes after loading.
