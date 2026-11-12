CC ?= gcc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE
GTK_CFLAGS := $(shell pkg-config --cflags gtk4 libadwaita-1)
GTK_LIBS := $(shell pkg-config --libs gtk4 libadwaita-1)

ENGINE := src/model.o src/format.o
UI := src/main.o src/patternview.o src/songview.o src/instpanel.o

all: mymgtk

mymgtk: $(ENGINE) $(UI)
	$(CC) -o $@ $^ $(GTK_LIBS)

# the engine has no GTK
$(ENGINE): %.o: %.c src/model.h src/format.h
	$(CC) $(CFLAGS) -c -o $@ $<

$(UI): %.o: %.c src/ui.h src/model.h src/format.h
	$(CC) $(CFLAGS) $(GTK_CFLAGS) -c -o $@ $<

tests/test_format: tests/test_format.c $(ENGINE)
	$(CC) $(CFLAGS) -Isrc -o $@ $^

test: tests/test_format
	tests/test_format

clean:
	rm -f mymgtk src/*.o tests/test_format

.PHONY: all clean test
