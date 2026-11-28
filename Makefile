CC ?= gcc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE
GTK_CFLAGS := $(shell pkg-config --cflags gtk4 libadwaita-1)
GTK_LIBS := $(shell pkg-config --libs gtk4 libadwaita-1)

ENGINE := src/model.o src/format.o src/ice.o src/edit.o src/arrange.o src/roll.o src/recipe.o src/starter.o src/sndhflag.o
# needs the player (SOUND): offline rendering
RENDER := src/render.o
ALSA_CFLAGS := $(shell pkg-config --cflags alsa)
ALSA_LIBS := $(shell pkg-config --libs alsa)
UI := src/main.o src/export.o src/midiui.o src/mididev.o src/patternview.o src/songview.o src/instpanel.o src/panels.o src/widgets.o src/audio.o
DATA := src/replay_data.o src/replay_bin.o
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS := $(shell pkg-config --libs sdl2)
# the sound chips (M3); no GTK
CHIPS := src/engine/ym2149.o src/engine/mfp.o src/engine/dmasound.o

# Musashi, the 68000 (github.com/kstenerud/Musashi, not vendored): MUSASHI=<its clone>. Built here with our
# configuration (src/engine/m68kconf_mym.h: a plain 68000, interrupt acknowledge and TRAP handled by st.c).
MUSASHI ?= $(HOME)/code/Musashi
MBUILD := build/musashi
MUSASHI_CFLAGS := -I$(MUSASHI) -I$(MBUILD) -Isrc/engine -DMUSASHI_CNF='"m68kconf_mym.h"'
MUSASHI_OBJS := $(MBUILD)/m68kcpu.o $(MBUILD)/m68kops.o $(MBUILD)/m68kdasm.o $(MBUILD)/softfloat.o
SOUND := src/engine/st.o src/engine/player.o $(CHIPS) $(MUSASHI_OBJS)

all: mymgtk ymonkey

mymgtk: $(ENGINE) $(UI) $(DATA) $(SOUND) $(RENDER) src/midi.o
	$(CC) -o $@ $^ $(GTK_LIBS) $(SDL_LIBS) $(ALSA_LIBS) -lpthread -lm

# ymonkey (docs/ymonkey.md): a beginner's front end on the same engine
YMUI := src/ymui.o src/ymarrange.o src/ymroll.o src/ymsound.o src/ymstart.o src/ymexport.o
ymonkey: $(ENGINE) $(YMUI) src/widgets.o src/audio.o $(DATA) $(SOUND) $(RENDER) src/midi.o
	$(CC) -o $@ $^ $(GTK_LIBS) $(SDL_LIBS) $(ALSA_LIBS) -lpthread -lm

$(YMUI): %.o: %.c src/ym.h src/model.h src/format.h src/arrange.h src/roll.h src/recipe.h src/starter.h src/widgets.h src/audio.h src/engine/player.h src/midi.h src/render.h
	$(CC) $(CFLAGS) $(GTK_CFLAGS) $(SDL_CFLAGS) $(ALSA_CFLAGS) -Isrc -c -o $@ $<

# the engine has no GTK
$(ENGINE): %.o: %.c src/model.h src/format.h src/ice.h src/edit.h src/arrange.h src/roll.h src/recipe.h src/starter.h src/sndhflag.h
	$(CC) $(CFLAGS) -c -o $@ $<

# gwEm's replayer, assembled from third_party/ by tools/build-replay.sh (the .bin files are committed)
src/replay_data.c: data/replay/sndh-1.67.bin tools/bin2c.py
	python3 tools/bin2c.py $< replay_sndh167 > $@

src/replay_bin.c: data/replay/MYM_REPL-1.67.bin tools/bin2c.py
	python3 tools/bin2c.py $< replay_bin167 > $@

$(DATA): %.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(UI): %.o: %.c src/ui.h src/model.h src/format.h src/widgets.h src/edit.h src/audio.h src/engine/player.h src/midi.h src/palette.h
	$(CC) $(CFLAGS) $(GTK_CFLAGS) $(SDL_CFLAGS) $(ALSA_CFLAGS) -Isrc -c -o $@ $<

src/render.o: src/render.c src/render.h src/engine/player.h src/model.h
	$(CC) $(CFLAGS) -Isrc -c -o $@ $<

src/engine/player.o: src/engine/player.c src/engine/player.h src/engine/st.h src/format.h src/model.h
	$(CC) $(CFLAGS) -Isrc -c -o $@ $<

tests/test_format: tests/test_format.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

src/midi.o: src/midi.c src/midi.h
	$(CC) $(CFLAGS) $(ALSA_CFLAGS) -c -o $@ $<

tests/test_midi: tests/test_midi.c src/midi.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ $(ALSA_LIBS)

tests/test_edit: tests/test_edit.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/test_ice: tests/test_ice.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

$(CHIPS): %.o: %.c src/engine/ym2149.h src/engine/mfp.h src/engine/dmasound.h src/engine/clocks.h
	$(CC) $(CFLAGS) -c -o $@ $<

$(MUSASHI)/m68k_in.c:
	@echo "Musashi isn't at $(MUSASHI): git clone https://github.com/kstenerud/Musashi $(MUSASHI) (or make MUSASHI=<dir>)"; false

$(MBUILD)/m68kops.c $(MBUILD)/m68kops.h &: $(MUSASHI)/m68k_in.c $(MUSASHI)/m68kmake.c
	mkdir -p $(MBUILD)
	$(CC) -O2 -o $(MBUILD)/m68kmake $(MUSASHI)/m68kmake.c
	$(MBUILD)/m68kmake $(MBUILD) $(MUSASHI)/m68k_in.c

$(MBUILD)/m68kcpu.o $(MBUILD)/m68kdasm.o: $(MBUILD)/%.o: $(MUSASHI)/%.c $(MBUILD)/m68kops.h src/engine/m68kconf_mym.h
	$(CC) -O2 -w $(MUSASHI_CFLAGS) -c -o $@ $<

$(MBUILD)/m68kops.o: $(MBUILD)/m68kops.c src/engine/m68kconf_mym.h
	$(CC) -O2 -w $(MUSASHI_CFLAGS) -c -o $@ $<

$(MBUILD)/softfloat.o: $(MUSASHI)/softfloat/softfloat.c
	$(CC) -O2 -w -I$(MUSASHI) -c -o $@ $<

src/engine/st.o: src/engine/st.c src/engine/st.h src/engine/m68kconf_mym.h $(MBUILD)/m68kops.h
	$(CC) $(CFLAGS) $(MUSASHI_CFLAGS) -c -o $@ $<

tests/tomys: tests/tomys.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/resave: tests/resave.c $(ENGINE) src/replay_data.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/play_wav: tests/play_wav.c src/engine/st.o $(CHIPS) $(MUSASHI_OBJS)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/test_player: tests/test_player.c $(SOUND) $(ENGINE) src/replay_bin.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lpthread -lm

tests/test_arrange: tests/test_arrange.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/test_render: tests/test_render.c $(RENDER) $(SOUND) $(ENGINE) src/replay_bin.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lpthread -lm

tests/test_recipe: tests/test_recipe.c $(SOUND) $(ENGINE) src/replay_bin.o src/replay_data.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lpthread -lm

tests/test_starter: tests/test_starter.c $(SOUND) $(ENGINE) src/replay_bin.o src/replay_data.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lpthread -lm

tests/test_reserved: tests/test_reserved.c $(SOUND) $(ENGINE) src/replay_bin.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lpthread -lm

CHIP_TESTS := tests/test_ym tests/test_mfp tests/test_dma
$(CHIP_TESTS): tests/%: tests/%.c $(CHIPS)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

# MYMGTK_ORIG: the unpacked MYM_V167 folder; MYMGTK_ICE: files maxYMiser packed (repacked byte for byte)
test: mymgtk tests/test_midi tests/test_format tests/test_edit tests/test_ice $(CHIP_TESTS) tests/test_player tests/test_reserved tests/test_arrange tests/test_render tests/test_recipe tests/test_starter tests/test_examples tests/test_sndhflag tools/mkexamples
	rm -rf build/examples; mkdir -p build/examples; tools/mkexamples build/examples >/dev/null
	diff -r build/examples examples/ --exclude=README.md   # the committed examples are what mkexamples makes
	tests/test_examples examples
	tests/test_sndhflag examples
	tests/test_player
	tests/test_reserved examples/*.SND
	tests/test_arrange examples/*.SND $(MYMGTK_ORIG)
	tests/test_render
	tests/test_recipe
	tests/test_starter
	tests/test_ym
	tests/test_mfp
	tests/test_dma
	tests/test_format
	tests/test_edit
	tests/test_midi
	tests/test_ice $(MYMGTK_ICE) tests/data

clean:
	rm -rf build; rm -f mymgtk ymonkey src/*.o src/engine/*.o src/replay_data.c src/replay_bin.c tests/test_format tests/test_ice tests/load_corpus tests/test_player tests/test_reserved tests/test_arrange tests/test_render tests/test_recipe tests/test_starter tests/play_wav tests/tomys tests/resave tools/mkexamples tests/test_examples tests/test_sndhflag tests/test_edit tests/test_midi $(CHIP_TESTS)

.PHONY: all clean test

# the example songs (original tunes made in code: tools/mkexamples.c, examples/README.md)
tools/mkexamples: tools/mkexamples.c $(ENGINE) src/replay_data.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

examples: tools/mkexamples
	tools/mkexamples examples

tests/test_examples: tests/test_examples.c $(ENGINE) src/replay_data.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/test_sndhflag: tests/test_sndhflag.c $(ENGINE) src/replay_data.o
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

.PHONY: examples

# install (PREFIX, DESTDIR): the programs (mymgtk and ymonkey), the examples (found in $XDG_DATA_DIRS/mymgtk/examples), the desktop entries,
# icons and AppStream metainfo
PREFIX ?= /usr/local
install: mymgtk ymonkey
	install -Dm755 mymgtk $(DESTDIR)$(PREFIX)/bin/mymgtk
	install -Dm755 ymonkey $(DESTDIR)$(PREFIX)/bin/ymonkey
	install -d $(DESTDIR)$(PREFIX)/share/mymgtk/examples
	install -m644 examples/*.SND examples/README.md $(DESTDIR)$(PREFIX)/share/mymgtk/examples/
	install -Dm644 packaging/io.github.robcowell.mymgtk.desktop $(DESTDIR)$(PREFIX)/share/applications/io.github.robcowell.mymgtk.desktop
	install -Dm644 packaging/io.github.robcowell.mymgtk.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/io.github.robcowell.mymgtk.svg
	install -Dm644 packaging/io.github.robcowell.mymgtk.metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/io.github.robcowell.mymgtk.metainfo.xml
	install -Dm644 packaging/io.github.robcowell.ymonkey.desktop $(DESTDIR)$(PREFIX)/share/applications/io.github.robcowell.ymonkey.desktop
	install -Dm644 packaging/io.github.robcowell.ymonkey.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/io.github.robcowell.ymonkey.svg
	install -Dm644 packaging/io.github.robcowell.ymonkey.metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/io.github.robcowell.ymonkey.metainfo.xml

.PHONY: install
