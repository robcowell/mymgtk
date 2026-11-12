/* Small widgets for maxYMiser's compact panels. */
#ifndef MYM_WIDGETS_H
#define MYM_WIDGETS_H

#include <gtk/gtk.h>

/* a hex number field, as maxYMiser's: type a value (Enter), or the wheel / Up / Down step it */
typedef void (*HexChanged)(GtkWidget *w, int value, gpointer data);
GtkWidget *hexfield_new(int digits, int lo, int hi, HexChanged cb, gpointer data);
void hexfield_set(GtkWidget *w, int value);     /* (no callback) */
int hexfield_get(GtkWidget *w);
void hexfield_set_signed(GtkWidget *w, gboolean on);
void hexfield_set_decimal(GtkWidget *w);

GtkWidget *small_label(const char *text);       /* a dim caption */
GtkWidget *panel_frame(const char *title, GtkWidget *child);
GtkWidget *flat_button(const char *label, const char *tip, GCallback cb, gpointer data);

#endif
