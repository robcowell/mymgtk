/* tests/midisend CLIENT:PORT HEX...: send MIDI bytes (one message per argument group "90 3c 64") to a port */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "midi.h"

int main(int argc, char **argv)
{
    const char *err;
    if (argc < 3 || !midi_open(&err)) return 2;
    int c, p;
    if (sscanf(argv[1], "%d:%d", &c, &p) != 2 || !midi_connect(c, p, false, true)) return 2;
    for (int i = 2; i < argc; i++) {
        uint8_t b[64];
        int n = 0;
        for (char *t = strtok(argv[i], " "); t && n < 64; t = strtok(NULL, " ")) b[n++] = (uint8_t)strtol(t, NULL, 16);
        midi_send(b, n);
        usleep(20000);
    }
    midi_close();
    return 0;
}
