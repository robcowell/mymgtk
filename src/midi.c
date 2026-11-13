/* MIDI through the ALSA sequencer (no GTK): one client, "mymgtk", with an input port and an output port that
 * other programs and devices connect to (or mymgtk connects for them). Messages travel as raw MIDI bytes, as
 * they did through the ST's MIDI ports, so the behaviour above this works on bytes as maxYMiser does. */
#include "midi.h"

#include <alsa/asoundlib.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static snd_seq_t *seq;
static int in_port = -1, out_port = -1;
static snd_midi_event_t *enc, *dec;
static pthread_mutex_t out_lock = PTHREAD_MUTEX_INITIALIZER;   /* (the audio thread sends too) */
static char client_name[32] = "mymgtk";

void midi_set_name(const char *name)
{
    snprintf(client_name, sizeof client_name, "%s", name);
}

bool midi_open(const char **err)
{
    if (seq)
        return true;
    int r = snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK);
    if (r < 0) {
        *err = snd_strerror(r);
        seq = NULL;
        return false;
    }
    char port[48];
    snd_seq_set_client_name(seq, client_name);
    snprintf(port, sizeof port, "%s in", client_name);
    in_port = snd_seq_create_simple_port(seq, port, SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                         SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    snprintf(port, sizeof port, "%s out", client_name);
    out_port = snd_seq_create_simple_port(seq, port, SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
                                          SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (in_port < 0 || out_port < 0 || snd_midi_event_new(256, &enc) < 0 || snd_midi_event_new(256, &dec) < 0) {
        *err = "couldn't create the MIDI ports";
        midi_close();
        return false;
    }
    snd_midi_event_no_status(dec, 1);       /* (whole messages out, no running status) */
    return true;
}

void midi_close(void)
{
    if (enc) snd_midi_event_free(enc);
    if (dec) snd_midi_event_free(dec);
    enc = dec = NULL;
    if (seq) snd_seq_close(seq);
    seq = NULL;
}

bool midi_is_open(void) { return seq != NULL; }

int midi_client(void) { return seq ? snd_seq_client_id(seq) : -1; }

int midi_poll_fds(struct pollfd *fds, int max)
{
    return seq ? snd_seq_poll_descriptors(seq, fds, (unsigned)max, POLLIN) : 0;
}

int midi_read(uint8_t *buf, int max)
{
    if (!seq)
        return 0;
    snd_seq_event_t *ev = NULL;
    for (;;) {
        int r = snd_seq_event_input(seq, &ev);
        if (r < 0 || !ev)
            return 0;
        if (ev->type == SND_SEQ_EVENT_PORT_SUBSCRIBED || ev->type == SND_SEQ_EVENT_PORT_UNSUBSCRIBED)
            continue;
        if (ev->type == SND_SEQ_EVENT_SYSEX) {
            int n = (int)ev->data.ext.len < max ? (int)ev->data.ext.len : max;
            memcpy(buf, ev->data.ext.ptr, (size_t)n);
            return n;
        }
        long n = snd_midi_event_decode(dec, buf, max, ev);
        if (n > 0)
            return (int)n;
    }
}

void midi_send(const uint8_t *bytes, int n)
{
    if (!seq || n <= 0)
        return;
    snd_seq_event_t ev;
    pthread_mutex_lock(&out_lock);
    snd_midi_event_reset_encode(enc);
    for (int i = 0; i < n; i++) {
        snd_seq_ev_clear(&ev);
        if (snd_midi_event_encode_byte(enc, bytes[i], &ev) == 1) {
            snd_seq_ev_set_source(&ev, out_port);
            snd_seq_ev_set_subs(&ev);
            snd_seq_ev_set_direct(&ev);
            snd_seq_event_output_direct(seq, &ev);
        }
    }
    pthread_mutex_unlock(&out_lock);
}

/* ---------------------------------------------------------------- the other ports, for connecting */
int midi_list(MidiPort *out, int max, bool inputs)
{
    if (!seq)
        return 0;
    int n = 0;
    snd_seq_client_info_t *ci;
    snd_seq_port_info_t *pi;
    snd_seq_client_info_alloca(&ci);
    snd_seq_port_info_alloca(&pi);
    snd_seq_client_info_set_client(ci, -1);
    while (snd_seq_query_next_client(seq, ci) >= 0 && n < max) {
        int c = snd_seq_client_info_get_client(ci);
        if (c == snd_seq_client_id(seq) || c == SND_SEQ_CLIENT_SYSTEM)
            continue;
        snd_seq_port_info_set_client(pi, c);
        snd_seq_port_info_set_port(pi, -1);
        while (snd_seq_query_next_port(seq, pi) >= 0 && n < max) {
            unsigned caps = snd_seq_port_info_get_capability(pi);
            /* an input for us is a port we can read from; an output, one we can write to */
            unsigned want = inputs ? SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ
                                   : SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE;
            if ((caps & want) != want || (caps & SND_SEQ_PORT_CAP_NO_EXPORT))
                continue;
            out[n].client = c;
            out[n].port = snd_seq_port_info_get_port(pi);
            snprintf(out[n].name, sizeof out[n].name, "%s: %s", snd_seq_client_info_get_name(ci),
                     snd_seq_port_info_get_name(pi));
            n++;
        }
    }
    return n;
}

bool midi_connect(int client, int port, bool input, bool on)
{
    if (!seq)
        return false;
    int r = input ? (on ? snd_seq_connect_from(seq, in_port, client, port) : snd_seq_disconnect_from(seq, in_port, client, port))
                  : (on ? snd_seq_connect_to(seq, out_port, client, port) : snd_seq_disconnect_to(seq, out_port, client, port));
    return r >= 0;
}
