#include "widgets.h"

#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int digits, lo, hi, value;
    gboolean is_signed, filling;
    int base;
    HexChanged cb;
    gpointer data;
    int (*next)(void);      /* 'N': the next unused number (maxYMiser's N key), or NULL */
} Hex;

static Hex *hex_of(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "hex"); }

static void show(GtkWidget *w)
{
    Hex *h = hex_of(w);
    char buf[16];
    int v = h->value;
    if (h->base == 10)
        g_snprintf(buf, sizeof buf, "%d", v);
    else if (h->is_signed && v < 0)
        g_snprintf(buf, sizeof buf, "-%0*X", h->digits - 1, -v);
    else
        g_snprintf(buf, sizeof buf, "%0*X", h->digits, v & ((1 << (4 * h->digits)) - 1));
    h->filling = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(w), buf);
    h->filling = FALSE;
}

static void commit(GtkWidget *w, int v)
{
    Hex *h = hex_of(w);
    v = CLAMP(v, h->lo, h->hi);
    gboolean changed = v != h->value;
    h->value = v;
    show(w);
    if (changed && h->cb)
        h->cb(w, v, h->data);
}

static void parse(GtkWidget *w)
{
    const char *t = gtk_editable_get_text(GTK_EDITABLE(w));
    char *end;
    long v = strtol(t, &end, hex_of(w)->base);
    if (end == t)
        show(w);
    else
        commit(w, (int)v);
}

static void on_activate(GtkEntry *en, gpointer d) { (void)d; parse(GTK_WIDGET(en)); }

static void on_leave(GtkEventControllerFocus *c, gpointer d)
{
    (void)d;
    parse(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(c)));
}

static gboolean on_scroll(GtkEventControllerScroll *c, double dx, double dy, gpointer d)
{
    (void)dx; (void)d;
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(c));
    commit(w, hex_of(w)->value + (dy < 0 ? 1 : -1));
    return TRUE;
}

static gboolean on_key(GtkEventControllerKey *c, guint kv, guint code, GdkModifierType m, gpointer d)
{
    (void)code; (void)m; (void)d;
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(c));
    Hex *h = hex_of(w);
    switch (kv) {
    case GDK_KEY_Up: commit(w, h->value + 1); return TRUE;
    case GDK_KEY_Down: commit(w, h->value - 1); return TRUE;
    case GDK_KEY_Page_Up: commit(w, h->value + 16); return TRUE;
    case GDK_KEY_Page_Down: commit(w, h->value - 16); return TRUE;
    case GDK_KEY_n: case GDK_KEY_N:
        if (h->next) {
            int v = h->next();
            if (v >= 0) commit(w, v);
            return TRUE;
        }
        return FALSE;
    default: return FALSE;
    }
}

GtkWidget *hexfield_new(int digits, int lo, int hi, HexChanged cb, gpointer data)
{
    GtkWidget *w = gtk_entry_new();
    Hex *h = g_new0(Hex, 1);
    h->digits = digits;
    h->lo = lo;
    h->hi = hi;
    h->value = lo > 0 ? lo : 0;
    h->base = 16;
    h->cb = cb;
    h->data = data;
    g_object_set_data_full(G_OBJECT(w), "hex", h, g_free);
    gtk_editable_set_width_chars(GTK_EDITABLE(w), digits);
    gtk_editable_set_max_width_chars(GTK_EDITABLE(w), digits);
    gtk_entry_set_max_length(GTK_ENTRY(w), digits + 1);
    gtk_editable_set_alignment(GTK_EDITABLE(w), 0.5);
    gtk_widget_add_css_class(w, "monospace");
    gtk_widget_add_css_class(w, "hexfield");
    gtk_widget_set_valign(w, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(w, GTK_ALIGN_START);
    g_signal_connect(w, "activate", G_CALLBACK(on_activate), NULL);
    GtkEventController *f = gtk_event_controller_focus_new();
    g_signal_connect(f, "leave", G_CALLBACK(on_leave), NULL);
    gtk_widget_add_controller(w, f);
    GtkEventController *s = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(s, "scroll", G_CALLBACK(on_scroll), NULL);
    gtk_widget_add_controller(w, s);
    GtkEventController *k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key), NULL);
    gtk_widget_add_controller(w, k);
    show(w);
    return w;
}

void hexfield_set_next(GtkWidget *w, int (*next)(void)) { hex_of(w)->next = next; }

void hexfield_set(GtkWidget *w, int value)
{
    Hex *h = hex_of(w);
    h->value = CLAMP(value, h->lo, h->hi);
    show(w);
}

int hexfield_get(GtkWidget *w) { return hex_of(w)->value; }

void hexfield_set_decimal(GtkWidget *w)
{
    hex_of(w)->base = 10;
    show(w);
}

void hexfield_set_signed(GtkWidget *w, gboolean on)
{
    hex_of(w)->is_signed = on;
    show(w);
}

GtkWidget *small_label(const char *text)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_add_css_class(l, "caption");
    return l;
}

GtkWidget *panel_frame(const char *title, GtkWidget *child)
{
    GtkWidget *f = gtk_frame_new(NULL);
    if (title) {
        GtkWidget *l = gtk_label_new(title);
        gtk_widget_add_css_class(l, "caption-heading");
        gtk_frame_set_label_widget(GTK_FRAME(f), l);
    }
    gtk_widget_set_margin_start(child, 6);
    gtk_widget_set_margin_end(child, 6);
    gtk_widget_set_margin_top(child, 4);
    gtk_widget_set_margin_bottom(child, 6);
    gtk_frame_set_child(GTK_FRAME(f), child);
    return f;
}

GtkWidget *flat_button(const char *label, const char *tip, GCallback cb, gpointer data)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    if (tip)
        gtk_widget_set_tooltip_text(b, tip);
    if (cb)
        g_signal_connect(b, "clicked", cb, data);
    return b;
}

/* ---------------------------------------------------------------- file dialogs: the folder last used
 * Every file dialog opens where the last one was used, kept between runs in ~/.config/mymgtk/mymgtk.ini. */
static char *ini_path(void) { return g_build_filename(g_get_user_config_dir(), "mymgtk", "mymgtk.ini", NULL); }

char *setting_get(const char *group, const char *key)
{
    GKeyFile *k = g_key_file_new();
    char *path = ini_path(), *v = NULL;
    if (g_key_file_load_from_file(k, path, G_KEY_FILE_KEEP_COMMENTS, NULL))
        v = g_key_file_get_string(k, group, key, NULL);
    g_free(path);
    g_key_file_unref(k);
    return v;
}

void setting_set(const char *group, const char *key, const char *value)
{
    GKeyFile *k = g_key_file_new();
    char *path = ini_path();
    g_key_file_load_from_file(k, path, G_KEY_FILE_KEEP_COMMENTS, NULL);
    g_key_file_set_string(k, group, key, value);
    char *cfg = g_path_get_dirname(path);
    g_mkdir_with_parents(cfg, 0755);
    g_key_file_save_to_file(k, path, NULL);
    g_free(cfg);
    g_free(path);
    g_key_file_unref(k);
}

static char *last_folder(void)
{
    char *dir = setting_get("dialogs", "folder");
    if (dir && !g_file_test(dir, G_FILE_TEST_IS_DIR)) {
        g_free(dir);
        dir = NULL;
    }
    return dir;
}

GtkFileDialog *file_dialog_new(const char *title, const char *fallback_folder)
{
    GtkFileDialog *fd = gtk_file_dialog_new();
    gtk_file_dialog_set_title(fd, title);
    char *dir = last_folder();
    const char *use = dir ? dir : fallback_folder;
    if (use) {
        GFile *f = g_file_new_for_path(use);
        gtk_file_dialog_set_initial_folder(fd, f);
        g_object_unref(f);
    }
    g_free(dir);
    return fd;
}

void file_dialog_used(GFile *file)
{
    GFile *parent = file ? g_file_get_parent(file) : NULL;
    char *dir = parent ? g_file_get_path(parent) : NULL;
    if (dir)
        setting_set("dialogs", "folder", dir);
    g_free(dir);
    if (parent)
        g_object_unref(parent);
}
