/* MIDI through the ALSA sequencer: raw MIDI bytes in and out of a client "mymgtk" (ports "mymgtk in" and
 * "mymgtk out"). No GTK. */
#ifndef MYM_MIDI_H
#define MYM_MIDI_H

#include <poll.h>
#include <stdbool.h>
#include <stdint.h>

void midi_set_name(const char *name);               /* before midi_open: the client's name ("mymgtk") */
bool midi_open(const char **err);
void midi_close(void);
bool midi_is_open(void);
int midi_client(void);                              /* our ALSA client number, -1 if closed */
int midi_poll_fds(struct pollfd *fds, int max);     /* for a main loop to watch */
/* the next message received (status byte first; a SysEx whole), its length, 0 if none is waiting */
int midi_read(uint8_t *buf, int max);
void midi_send(const uint8_t *bytes, int n);        /* to everything connected to "mymgtk out" */

typedef struct {
    int client, port;
    char name[128];
} MidiPort;
/* the system's ports we can take MIDI from (inputs) or send it to */
int midi_list(MidiPort *out, int max, bool inputs);
bool midi_connect(int client, int port, bool input, bool on);

#endif
