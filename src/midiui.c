/* MIDI in the window: the header bar's MIDI menu (which of the system's ports mymgtk takes MIDI from and sends
 * it to; maxYMiser had the ST's one pair of ports), the connections remembered by name in mymgtk.ini, and the
 * input read on the main loop and handed to the MIDI behaviour (mididev.c). */
#include <glib-unix.h>
#include <string.h>

#include "engine/player.h"
#include "midi.h"
#include "ui.h"
#include "widgets.h"

#define MAXPORTS 64

static GtkWidget *popover_box;

/* the remembered connections: "name\nname..." per direction */
static char *saved(bool input) { return setting_get("midi", input ? "inputs" : "outputs"); }

static bool listed(const char *list, const char *name)
{
    if (!list) return false;
    char **v = g_strsplit(list, "\n", -1);
    bool found = false;
    for (char **p = v; *p && !found; p++) found = !strcmp(*p, name);
    g_strfreev(v);
    return found;
}

static void remember(bool input, const char *name, bool on)
{
    char *list = saved(input);
    char **v = g_strsplit(list ? list : "", "\n", -1);
    GString *out = g_string_new(NULL);
    for (char **p = v; *p; p++)
        if (**p && strcmp(*p, name)) g_string_append_printf(out, "%s%s", out->len ? "\n" : "", *p);
    if (on) g_string_append_printf(out, "%s%s", out->len ? "\n" : "", name);
    setting_set("midi", input ? "inputs" : "outputs", out->str);
    g_string_free(out, TRUE);
    g_strfreev(v);
    g_free(list);
}

typedef struct { MidiPort port; bool input; } PortRef;

static void port_toggled(GtkCheckButton *b, gpointer d)
{
    PortRef *r = d;
    bool on = gtk_check_button_get_active(b);
    if (midi_connect(r->port.client, r->port.port, r->input, on))
        remember(r->input, r->port.name, on);
}

static void fill(GtkPopover *pop, gpointer data)
{
    (void)pop; (void)data;
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(popover_box)))
        gtk_box_remove(GTK_BOX(popover_box), c);
    if (!midi_is_open()) {
        gtk_box_append(GTK_BOX(popover_box), gtk_label_new("No MIDI (the ALSA sequencer didn't open)"));
        return;
    }
    for (int dir = 0; dir < 2; dir++) {
        bool input = dir == 0;
        GtkWidget *h = small_label(input ? "TAKE MIDI FROM" : "SEND MIDI TO");
        gtk_widget_set_margin_top(h, dir ? 8 : 0);
        gtk_box_append(GTK_BOX(popover_box), h);
        MidiPort ports[MAXPORTS];
        int n = midi_list(ports, MAXPORTS, input);
        char *list = saved(input);
        for (int i = 0; i < n; i++) {
            GtkWidget *b = gtk_check_button_new_with_label(ports[i].name);
            gtk_check_button_set_active(GTK_CHECK_BUTTON(b), listed(list, ports[i].name));
            PortRef *r = g_new(PortRef, 1);
            r->port = ports[i];
            r->input = input;
            g_signal_connect_data(b, "toggled", G_CALLBACK(port_toggled), r, (GClosureNotify)(void (*)(void))g_free, 0);
            gtk_box_append(GTK_BOX(popover_box), b);
        }
        if (!n) gtk_box_append(GTK_BOX(popover_box), small_label("(none)"));
        g_free(list);
    }
    char t[96];
    g_snprintf(t, sizeof t, "Other programs can connect to mymgtk (ALSA client %d)", midi_client());
    GtkWidget *note = small_label(t);
    gtk_widget_set_margin_top(note, 8);
    gtk_box_append(GTK_BOX(popover_box), note);
}

GtkWidget *midi_button_new(Editor *e)
{
    (void)e;
    GtkWidget *b = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(b), "MIDI");
    gtk_widget_set_tooltip_text(b, "MIDI ports: what mymgtk plays from and sends to");
    GtkWidget *pop = gtk_popover_new();
    popover_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_start(popover_box, 8);
    gtk_widget_set_margin_end(popover_box, 8);
    gtk_widget_set_margin_top(popover_box, 8);
    gtk_widget_set_margin_bottom(popover_box, 8);
    gtk_popover_set_child(GTK_POPOVER(pop), popover_box);
    g_signal_connect(pop, "show", G_CALLBACK(fill), NULL);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(b), pop);
    return b;
}

/* ---------------------------------------------------------------- input on the main loop */
static gboolean readable(gint fd, GIOCondition cond, gpointer data)
{
    (void)fd; (void)cond;
    Editor *e = data;
    uint8_t buf[256];
    int n;
    while ((n = midi_read(buf, sizeof buf)) > 0)
        ed_midi_in(e, buf, n);
    return G_SOURCE_CONTINUE;
}

void midi_start(Editor *e)
{
    const char *err = NULL;
    if (!midi_open(&err)) {
        ed_status(e, "No MIDI: %s", err);
        return;
    }
    /* the ports connected last time, by name */
    for (int dir = 0; dir < 2; dir++) {
        MidiPort ports[MAXPORTS];
        int n = midi_list(ports, MAXPORTS, dir == 0);
        char *list = saved(dir == 0);
        for (int i = 0; i < n; i++)
            if (listed(list, ports[i].name)) midi_connect(ports[i].client, ports[i].port, dir == 0, true);
        g_free(list);
    }
    player_set_midi_out(midi_send);            /* the clock, start/stop and the DMA "mid" notes */
    struct pollfd fds[8];
    int n = midi_poll_fds(fds, 8);
    for (int i = 0; i < n; i++)
        g_unix_fd_add(fds[i].fd, G_IO_IN, readable, e);
}
