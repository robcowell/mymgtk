/* MIDI through ALSA: our output connected to our own input, messages come back as they went. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "midi.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int wait_read(uint8_t *buf, int max)
{
    for (int i = 0; i < 200; i++) {
        int n = midi_read(buf, max);
        if (n) return n;
        usleep(1000);
    }
    return 0;
}

int main(void)
{
    const char *err = NULL;
    if (!midi_open(&err)) { printf("skipped: no ALSA sequencer (%s)\n", err); return 0; }
    CHECK(midi_connect(midi_client(), 0, false, true), "our out into our in");
    uint8_t buf[64];
    static const uint8_t on[3] = {0x92, 60, 100}, clock[1] = {0xF8}, spp[3] = {0xF2, 0x10, 0x01};
    static const uint8_t mmc[6] = {0xF0, 0x7F, 0x7F, 0x06, 0x02, 0xF7};
    midi_send(on, 3);
    int n = wait_read(buf, sizeof buf);
    CHECK(n == 3 && !memcmp(buf, on, 3), "note on (%d bytes)", n);
    midi_send(clock, 1);
    n = wait_read(buf, sizeof buf);
    CHECK(n == 1 && buf[0] == 0xF8, "clock");
    midi_send(spp, 3);
    n = wait_read(buf, sizeof buf);
    CHECK(n == 3 && !memcmp(buf, spp, 3), "song position");
    midi_send(mmc, 6);
    n = wait_read(buf, sizeof buf);
    CHECK(n == 6 && !memcmp(buf, mmc, 6), "MMC stop (SysEx) (%d bytes)", n);
    MidiPort ports[64];
    int np = midi_list(ports, 64, true);
    CHECK(np >= 1, "the system's MIDI inputs are listed (%d)", np);
    midi_close();
    printf(fails ? "%d failed\n" : "midi: all passed\n", fails);
    return fails != 0;
}
