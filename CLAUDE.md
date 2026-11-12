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
- gwEm's files aren't committed (the editor may not be modified or redistributed; the replayer repo has no
  licence): they're fetched into `orig/` (git-ignored). Clear any embedding with gwEm before a public release.
- `src/model.*`, `src/format.*` (and later the engine) have no GTK; only the UI files include it.

## Build and test

```sh
make                         # ./mymgtk [file]
make test MYMGTK_ORIG=<unpacked MYM_V167 folder>    # loads the release's songs
tests/load_corpus <folder>   # how many SNDHs of a folder load (cc -Isrc tests/load_corpus.c src/model.o src/format.o)
```

GUI checks without touching Rob's desktop: `Xephyr :7 -screen 1400x900 &`, then run with `DISPLAY=:7
GDK_BACKEND=x11 GDK_DEBUG=no-portals HOME=<scratch>`; drive with `xdotool` (call `windowfocus` first);
`MYMGTK_SCREENSHOT=<png>` (and `MYMGTK_SCREENSHOT_AFTER=<ms>`) saves the window and quits.

## Architecture

- `model.[ch]`: the song and voices as raw bytes in the editor's own layout (state, song list, unpacked
  patterns of 8-byte rows, 64-byte instruments, 128-byte sequences, samples) with accessors.
- `format.[ch]`: loading .MYS, .MYV and maxYMiser SNDH files (the editor's rules: CONV names maxYMiser, the
  data found by its MYM?INST / MYM0TRAK / MYM?DIGI markers, sample pointers followed as the replayer does).
- `ui.h`, `main.c` (window, undo by snapshots, files), `patternview.c` (the pattern editor: custom-drawn, FT2
  keys), `songview.c` (the 2-D song list and its presets), `instpanel.c` (banks, de-tune matrix, sequences,
  parameters; the sequence editor).
