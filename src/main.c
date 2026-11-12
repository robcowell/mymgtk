/* mymgtk: the window. The pattern editor on the left (with the sequence editor under it), the song list and the
 * instruments on the right, the editing controls and a status line at the bottom. */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "format.h"
#include "ui.h"

#define UNDO_MAX 200

int pattern_view_track_x(Editor *e, int t);

static Editor E;

/* ---------------------------------------------------------------- undo (snapshots, as GoatTracker compares them) */
static MymSong *snapshot(const MymSong *s)
{
    MymSong *c = g_memdup2(s, sizeof *s);       /* (the sample buffers are shared: samples aren't edited yet) */
    return c;
}

void ed_checkpoint(Editor *e)
{
    g_ptr_array_add(e->undo, snapshot(e->song));
    if (e->undo->len > UNDO_MAX)
        g_ptr_array_remove_index(e->undo, 0);
    g_ptr_array_set_size(e->redo, 0);
}

static void swap_in(Editor *e, GPtrArray *from, GPtrArray *to)
{
    if (!from->len)
        return;
    MymSong *old = g_ptr_array_steal_index(from, from->len - 1);
    g_ptr_array_add(to, snapshot(e->song));
    memcpy(e->song, old, sizeof *old);
    g_free(old);
    ed_changed(e);
    inst_panel_refresh(e);
}

void ed_undo(Editor *e) { swap_in(e, e->undo, e->redo); }
void ed_redo(Editor *e) { swap_in(e, e->redo, e->undo); }

static void update_title(Editor *e)
{
    char *base = e->path ? g_path_get_basename(e->path) : g_strdup("New song");
    char *t = g_strdup_printf("%s%s", e->dirty ? "• " : "", base);
    gtk_window_set_title(GTK_WINDOW(e->window), t);
    g_free(t);
    g_free(base);
}

void ed_changed(Editor *e)
{
    e->dirty = TRUE;
    update_title(e);
    pattern_view_redraw(e);
    song_view_redraw(e);
    if (gtk_widget_get_visible(e->seqpanel))
        seq_panel_refresh(e);
    ed_refresh_controls(e);
}

void ed_status(Editor *e, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *t = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    gtk_label_set_text(GTK_LABEL(e->status), t);
    g_free(t);
}

/* the song position: the tracks show its patterns (manual 6) */
void ed_set_songpos(Editor *e, int pos)
{
    MymSong *s = e->song;
    pos = CLAMP(pos, 0, MYM_SONGLEN - 1);
    e->songpos = pos;
    s->state[ST_SONGPOS] = (uint8_t)pos;
    for (int t = 0; t < MYM_TRACKS; t++)
        s->state[ST_CURPATT + t] = s->songlist[pos][t];
    pattern_view_redraw(e);
    song_view_redraw(e);
}

/* ---------------------------------------------------------------- controls */
static gboolean filling;

void ed_refresh_controls(Editor *e)
{
    MymSong *s = e->song;
    filling = TRUE;
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->octave), s->state[ST_OCTAVE]);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->add), s->state[ST_ADD]);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->editvol), s->state[ST_EDITVOL] ? (s->state[ST_EDITVOL] & 15) : -1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->length), s->length);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->repeat), s->repeat);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->speed), s->state[ST_SPEED]);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(e->tc), s->state[ST_TCHZ]);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->editbtn), e->edit);
    if (e->edit)
        gtk_widget_add_css_class(e->editbtn, "destructive-action");
    else
        gtk_widget_remove_css_class(e->editbtn, "destructive-action");
    filling = FALSE;
    gtk_widget_queue_draw(e->pattern);
}

static void state_spin(GtkSpinButton *sp, gpointer data)
{
    if (filling)
        return;
    int off = GPOINTER_TO_INT(data);
    int v = (int)gtk_spin_button_get_value(sp);
    MymSong *s = E.song;
    if (off == ST_EDITVOL)
        v = v < 0 ? 0 : v == 0 ? MYM_VOL_ZERO : v;
    if (off == ST_OCTAVE || off == ST_ADD || off == ST_EDITVOL) {     /* editor settings, not song data */
        s->state[off] = (uint8_t)v;
        return;
    }
    ed_checkpoint(&E);
    if (off == 0x100)
        s->length = (uint8_t)v;
    else if (off == 0x101)
        s->repeat = (uint8_t)v;
    else
        s->state[off] = (uint8_t)v;
    ed_changed(&E);
}

static void edit_toggled(GtkToggleButton *b, gpointer data)
{
    (void)data;
    if (filling)
        return;
    E.edit = gtk_toggle_button_get_active(b);
    ed_refresh_controls(&E);
    gtk_widget_grab_focus(E.pattern);
}

static GtkWidget *labelled(const char *label, GtkWidget *w)
{
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *l = gtk_label_new(label);
    gtk_widget_add_css_class(l, "dim-label");
    gtk_box_append(GTK_BOX(b), l);
    gtk_box_append(GTK_BOX(b), w);
    return b;
}

static GtkWidget *spin(int lo, int hi, int off, const char *tip)
{
    GtkWidget *sp = gtk_spin_button_new_with_range(lo, hi, 1);
    gtk_widget_set_valign(sp, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(sp, tip);
    g_signal_connect(sp, "value-changed", G_CALLBACK(state_spin), GINT_TO_POINTER(off));
    return sp;
}

/* ---------------------------------------------------------------- files */
static void load(Editor *e, const char *path)
{
    MymSong *s = mym_new();
    const char *err = mym_load_file(s, path);
    if (err) {
        char *base = g_path_get_basename(path);
        ed_status(e, "Couldn't open %s: %s", base, err);
        g_free(base);
        mym_free(s);
        return;
    }
    mym_free(e->song);
    e->song = s;
    g_free(e->path);
    e->path = g_strdup(path);
    e->dirty = FALSE;
    e->row = 0;
    g_ptr_array_set_size(e->undo, 0);
    g_ptr_array_set_size(e->redo, 0);
    ed_set_songpos(e, s->state[ST_SONGPOS] < (s->length ? s->length : 256) ? s->state[ST_SONGPOS] : 0);
    inst_panel_refresh(e);
    ed_refresh_controls(e);
    update_title(e);
    int n = mym_pattern_used_max(s) + 1;
    ed_status(e, "%s%s%s · %d song positions · %d patterns", s->title[0] ? s->title : "Loaded",
              s->artist[0] ? " by " : "", s->artist, s->length ? s->length : 256, n);
}

static void open_done(GObject *src, GAsyncResult *res, gpointer data)
{
    Editor *e = data;
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f)
        return;
    char *path = g_file_get_path(f);
    load(e, path);
    g_free(path);
    g_object_unref(f);
}

static void open_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    Editor *e = data;
    GtkFileDialog *fd = gtk_file_dialog_new();
    gtk_file_dialog_set_title(fd, "Open a maxYMiser song");
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "maxYMiser songs (SNDH, .MYS, .MYV)");
    const char *pats[] = {"*.snd", "*.SND", "*.sndh", "*.SNDH", "*.mys", "*.MYS", "*.myv", "*.MYV"};
    for (size_t i = 0; i < G_N_ELEMENTS(pats); i++)
        gtk_file_filter_add_pattern(flt, pats[i]);
    GListStore *store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, flt);
    gtk_file_dialog_set_filters(fd, G_LIST_MODEL(store));
    gtk_file_dialog_open(fd, GTK_WINDOW(e->window), NULL, open_done, e);
    g_object_unref(store);
    g_object_unref(flt);
    g_object_unref(fd);
}

/* ---------------------------------------------------------------- window-wide keys */
static gboolean window_key(GtkEventControllerKey *c, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)c; (void)code;
    Editor *e = data;
    if ((mods & GDK_CONTROL_MASK) && (kv == GDK_KEY_z || kv == GDK_KEY_Z)) {
        if (mods & GDK_SHIFT_MASK) ed_redo(e); else ed_undo(e);
        return TRUE;
    }
    if ((mods & GDK_CONTROL_MASK) && (kv == GDK_KEY_y || kv == GDK_KEY_Y)) {
        ed_redo(e);
        return TRUE;
    }
    if ((mods & GDK_CONTROL_MASK) && (kv == GDK_KEY_o || kv == GDK_KEY_O)) {
        open_clicked(NULL, e);
        return TRUE;
    }
    return FALSE;
}

/* ---------------------------------------------------------------- the window */
static gboolean screenshot(gpointer data)
{
    const char *path = data;
    GtkWidget *w = GTK_WIDGET(E.window);
    GdkPaintable *pt = gtk_widget_paintable_new(w);
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(pt, snap, gtk_widget_get_width(w), gtk_widget_get_height(w));
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    if (node) {
        GdkTexture *tex = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(w)), node, NULL);
        gdk_texture_save_to_png(tex, path);
        g_object_unref(tex);
        gsk_render_node_unref(node);
    }
    g_object_unref(pt);
    g_application_quit(g_application_get_default());
    return G_SOURCE_REMOVE;
}

static void activate(GtkApplication *app, gpointer data)
{
    (void)data;
    Editor *e = &E;
    e->window = ADW_APPLICATION_WINDOW(adw_application_window_new(app));
    gtk_window_set_default_size(GTK_WINDOW(e->window), 1360, 860);

    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    GtkWidget *open = gtk_button_new_from_icon_name("document-open-symbolic");
    gtk_widget_set_tooltip_text(open, "Open a song (Ctrl+O)");
    g_signal_connect(open, "clicked", G_CALLBACK(open_clicked), e);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), open);
    GtkWidget *undo = gtk_button_new_from_icon_name("edit-undo-symbolic");
    gtk_widget_set_tooltip_text(undo, "Undo (Ctrl+Z)");
    g_signal_connect_swapped(undo, "clicked", G_CALLBACK(ed_undo), e);
    GtkWidget *redo = gtk_button_new_from_icon_name("edit-redo-symbolic");
    gtk_widget_set_tooltip_text(redo, "Redo (Ctrl+Y)");
    g_signal_connect_swapped(redo, "clicked", G_CALLBACK(ed_redo), e);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), undo);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), redo);
    GtkWidget *play = gtk_button_new_from_icon_name("media-playback-start-symbolic");
    gtk_widget_set_tooltip_text(play, "Play (the sound engine comes with milestone 3)");
    gtk_widget_set_sensitive(play, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), play);
    e->editbtn = gtk_toggle_button_new_with_label("Edit");
    gtk_widget_set_tooltip_text(e->editbtn, "Edit mode: keys write notes (Space)");
    g_signal_connect(e->editbtn, "toggled", G_CALLBACK(edit_toggled), e);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), e->editbtn);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);

    /* left: track headers, the pattern editor, the sequence editor */
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *pattern = pattern_view_new(e);
    GtkWidget *heads = gtk_fixed_new();
    gtk_widget_set_size_request(heads, -1, 26);
    for (int t = 0; t < MYM_TRACKS; t++) {
        e->patlabel[t] = gtk_label_new("");
        gtk_widget_add_css_class(e->patlabel[t], "heading");
        gtk_fixed_put(GTK_FIXED(heads), e->patlabel[t], pattern_view_track_x(e, t), 4);
    }
    gtk_box_append(GTK_BOX(left), heads);
    gtk_box_append(GTK_BOX(left), pattern);
    gtk_box_append(GTK_BOX(left), seq_panel_new(e));
    GtkWidget *ctl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    gtk_widget_set_margin_start(ctl, 12);
    gtk_widget_set_margin_top(ctl, 6);
    gtk_widget_set_margin_bottom(ctl, 6);
    e->octave = spin(0, 7, ST_OCTAVE, "Keyboard octave (F1-F8)");
    e->add = spin(0, 16, ST_ADD, "Rows to move on after entering a note");
    e->editvol = spin(-1, 15, ST_EDITVOL, "Volume written with each note (-1: none)");
    gtk_box_append(GTK_BOX(ctl), labelled("Octave", e->octave));
    gtk_box_append(GTK_BOX(ctl), labelled("Add", e->add));
    gtk_box_append(GTK_BOX(ctl), labelled("Volume", e->editvol));
    gtk_box_append(GTK_BOX(left), ctl);

    /* right: the song and the instruments */
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(right, 6);
    gtk_widget_set_margin_end(right, 6);
    gtk_widget_set_margin_top(right, 6);
    GtkWidget *songhead = gtk_label_new("Song");
    gtk_widget_add_css_class(songhead, "heading");
    gtk_label_set_xalign(GTK_LABEL(songhead), 0);
    gtk_box_append(GTK_BOX(right), songhead);
    GtkWidget *songrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *grid = song_view_new(e);
    gtk_widget_set_size_request(grid, -1, 220);
    gtk_widget_set_vexpand(grid, FALSE);
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_frame_set_child(GTK_FRAME(frame), grid);
    gtk_box_append(GTK_BOX(songrow), frame);
    GtkWidget *songctl = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    e->length = spin(1, 255, 0x100, "Song length (positions)");
    e->repeat = spin(0, 255, 0x101, "Where the song repeats from");
    e->speed = spin(1, 255, ST_SPEED, "Replay calls per row (1/16th note)");
    e->tc = spin(50, 200, ST_TCHZ, "Replay rate in Hz (from the 200Hz system timer)");
    gtk_box_append(GTK_BOX(songctl), labelled("Length", e->length));
    gtk_box_append(GTK_BOX(songctl), labelled("Repeat", e->repeat));
    gtk_box_append(GTK_BOX(songctl), labelled("Speed", e->speed));
    gtk_box_append(GTK_BOX(songctl), labelled("Rate (Hz)", e->tc));
    gtk_box_append(GTK_BOX(songrow), songctl);
    gtk_box_append(GTK_BOX(right), songrow);
    GtkWidget *insthead = gtk_label_new("Instruments");
    gtk_widget_add_css_class(insthead, "heading");
    gtk_label_set_xalign(GTK_LABEL(insthead), 0);
    gtk_box_append(GTK_BOX(right), insthead);
    gtk_box_append(GTK_BOX(right), inst_panel_new(e));

    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_start_child(GTK_PANED(paned), left);
    gtk_paned_set_end_child(GTK_PANED(paned), right);
    gtk_paned_set_resize_end_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_shrink_end_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 860);

    GtkWidget *main = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(paned, TRUE);
    gtk_box_append(GTK_BOX(main), paned);
    e->status = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(e->status), 0);
    gtk_label_set_ellipsize(GTK_LABEL(e->status), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(e->status, "dim-label");
    gtk_widget_set_margin_start(e->status, 12);
    gtk_widget_set_margin_top(e->status, 4);
    gtk_widget_set_margin_bottom(e->status, 6);
    gtk_box_append(GTK_BOX(main), e->status);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), main);
    adw_application_window_set_content(e->window, tv);

    GtkEventController *k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(window_key), e);
    gtk_widget_add_controller(GTK_WIDGET(e->window), k);

    ed_set_songpos(e, 0);
    inst_panel_refresh(e);
    ed_refresh_controls(e);
    update_title(e);
    ed_status(e, "Space: edit mode · notes on Z-M and Q-P · F1-F8 octave · Tab next track · Caps Lock note off");
    gtk_window_present(GTK_WINDOW(e->window));
    gtk_widget_grab_focus(e->pattern);
    const char *shot = g_getenv("MYMGTK_SCREENSHOT");
    if (shot)
        g_timeout_add(g_getenv("MYMGTK_SCREENSHOT_AFTER") ? atoi(g_getenv("MYMGTK_SCREENSHOT_AFTER")) : 1200,
                      screenshot, (gpointer)shot);
}

static int open_files(GApplication *app, GFile **files, int n, const char *hint, gpointer data)
{
    (void)hint; (void)data;
    activate(GTK_APPLICATION(app), NULL);
    if (n > 0) {
        char *path = g_file_get_path(files[0]);
        load(&E, path);
        g_free(path);
    }
    return 0;
}

int main(int argc, char **argv)
{
    E.song = mym_new();
    E.mark_track = -1;
    E.undo = g_ptr_array_new_with_free_func(g_free);
    E.redo = g_ptr_array_new_with_free_func(g_free);
    AdwApplication *app = adw_application_new("io.github.robcowell.mymgtk", G_APPLICATION_HANDLES_OPEN |
                                              G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    g_signal_connect(app, "open", G_CALLBACK(open_files), NULL);
    int r = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    mym_free(E.song);
    return r;
}
