CC ?= gcc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE
GTK_CFLAGS := $(shell pkg-config --cflags gtk4 libadwaita-1)
GTK_LIBS := $(shell pkg-config --libs gtk4 libadwaita-1)

ENGINE := src/model.o src/format.o src/ice.o src/edit.o
UI := src/main.o src/patternview.o src/songview.o src/instpanel.o src/panels.o src/widgets.o
DATA := src/replay_data.o

all: mymgtk

mymgtk: $(ENGINE) $(UI) $(DATA)
	$(CC) -o $@ $^ $(GTK_LIBS) -lm

# the engine has no GTK
$(ENGINE): %.o: %.c src/model.h src/format.h src/ice.h src/edit.h
	$(CC) $(CFLAGS) -c -o $@ $<

# gwEm's replayer, assembled from third_party/ by tools/build-replay.sh (the .bin files are committed)
src/replay_data.c: data/replay/sndh-1.67.bin tools/bin2c.py
	python3 tools/bin2c.py $< replay_sndh167 > $@

$(DATA): %.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(UI): %.o: %.c src/ui.h src/model.h src/format.h src/widgets.h src/edit.h
	$(CC) $(CFLAGS) $(GTK_CFLAGS) -c -o $@ $<

tests/test_format: tests/test_format.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

tests/test_ice: tests/test_ice.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^ -lm

# MYMGTK_ORIG: the unpacked MYM_V167 folder; MYMGTK_ICE: files maxYMiser packed (repacked byte for byte)
test: tests/test_format tests/test_ice
	tests/test_format
	tests/test_ice $(MYMGTK_ICE) tests/data

clean:
	rm -f mymgtk src/*.o src/replay_data.c tests/test_format tests/load_corpus

.PHONY: all clean test
