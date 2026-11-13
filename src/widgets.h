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
void hexfield_set_next(GtkWidget *w, int (*next)(void));   /* N: the value next() gives (if >= 0) */

GtkWidget *small_label(const char *text);       /* a dim caption */
GtkWidget *panel_frame(const char *title, GtkWidget *child);
GtkWidget *flat_button(const char *label, const char *tip, GCallback cb, gpointer data);

/* a file dialog that opens in the folder last used (else fallback_folder, if not NULL); file_dialog_used(f)
 * after one returns a file remembers its folder, between runs too */
GtkFileDialog *file_dialog_new(const char *title, const char *fallback_folder);
void file_dialog_used(GFile *file);

/* mymgtk's own settings (~/.config/mymgtk/mymgtk.ini; MYM.CNF stays maxYMiser's) */
char *setting_get(const char *group, const char *key);      /* g_free it; NULL if not set */
void setting_set(const char *group, const char *key, const char *value);

#endif
