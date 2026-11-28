/* mymgtk: the window, laid out as maxYMiser's screen: the panel area and its buttons at the top left, the
 * instrument selector and editor down the right, the channels at the bottom left, a status line under it all. */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "engine/player.h"
#include "format.h"
#include "ui.h"
#include "widgets.h"

#define UNDO_MAX 200

static Editor E;

/* ---------------------------------------------------------------- undo (snapshots, as GoatTracker compares them)
 * A snapshot is the song with its sample memory in a shared block: snapshots taken while the samples don't change
 * share one copy (the 8 x 32 KiB buffers would otherwise be most of every snapshot). */
static int8_t *last_digimem;          /* the newest snapshot's block (a GRcBox; this holds a reference too) */

static MymSong *snapshot(const MymSong *s)
{
    MymSong *c = g_memdup2(s, sizeof *s);
    if (last_digimem && !memcmp(last_digimem, s->digimem, MYM_DIGIMEM))
        c->digimem = g_rc_box_acquire(last_digimem);
    else {
        c->digimem = g_rc_box_alloc(MYM_DIGIMEM);
        memcpy(c->digimem, s->digimem, MYM_DIGIMEM);
        if (last_digimem)
            g_rc_box_release(last_digimem);
        last_digimem = g_rc_box_acquire(c->digimem);
    }
    return c;
}

static void snapshot_free(gpointer p)
{
    MymSong *c = p;
    g_rc_box_release(c->digimem);
    g_free(c);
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
    mym_copy(e->song, old);
    snapshot_free(old);
    ed_changed(e);
    inst_panel_refresh(e);
    ed_refresh_panels(e);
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
    /* the edit reaches the replayer as it plays (as in maxYMiser); if it can't, the song is reloaded before it
     * plays again */
    if (e->sound)
        e->stale = !player_update(e->song);
    update_title(e);
    pattern_view_redraw(e);
    song_view_redraw(e);
    seq_panel_refresh(e);
    inst_panel_summary_refresh(e);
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

void ed_set_edit(Editor *e, gboolean on)
{
    e->edit = on;
    e->song->state[0x1A] = on ? 0xFF : 0;     /* (recording: the replayer reads it too) */
    if (e->sound) player_sync(e->song);
    ed_refresh_controls(e);
}

int ed_shown_tracks(Editor *e) { return e->song->state[ST_DMAMODE] ? MYM_TRACKS : MYM_YM_TRACKS; }

/* ---------------------------------------------------------------- controls */
void ed_refresh_controls(Editor *e)
{
    MymSong *s = e->song;
    hexfield_set(e->add, s->state[ST_ADD]);
    hexfield_set(e->editvol, s->state[ST_EDITVOL] ? (s->state[ST_EDITVOL] & 15) : -1);
    hexfield_set(e->length, s->length);
    hexfield_set(e->repeat, s->repeat);
    hexfield_set(e->speed, s->state[ST_SPEED]);
    hexfield_set(e->tc, s->state[ST_TCHZ]);
    char t[16];
    int speed = s->state[ST_SPEED] ? s->state[ST_SPEED] : 1;
    g_snprintf(t, sizeof t, "%d", s->state[ST_TCHZ] * 60 / (speed * 4));   /* (rows are 1/16th notes) */
    gtk_label_set_text(GTK_LABEL(e->bpm), t);
    for (int i = 0; i < 2; i++) {
        GtkWidget *b = i ? e->rec_pattern : e->rec_song;
        if (e->edit)
            gtk_widget_add_css_class(b, "destructive-action");
        else
            gtk_widget_remove_css_class(b, "destructive-action");
    }
    ed_refresh_panels(e);
    if (e->pattern) gtk_widget_queue_draw(e->pattern);
}

/* ---------------------------------------------------------------- files */
void ed_new_song(Editor *e, MymSong *s, const char *path)
{
    mym_free(e->song);
    e->song = s;
    g_strlcpy(s->year, e->year, sizeof s->year);     /* (maxYMiser ignores a loaded file's YEAR) */
    if (e->cnf.reload)                                /* Config's Reload: the configuration over the song's */
        mym_cnf_apply(&e->cnf, s);
    g_free(e->path);
    e->path = path ? g_strdup(path) : NULL;
    e->dirty = FALSE;
    e->row = 0;
    e->blk_mask = 0;
    if (e->track >= ed_shown_tracks(e))
        e->track = 0;
    g_ptr_array_set_size(e->undo, 0);
    g_ptr_array_set_size(e->redo, 0);
    ed_set_songpos(e, s->state[ST_SONGPOS] < (s->length ? s->length : 256) ? s->state[ST_SONGPOS] : 0);
    inst_panel_refresh(e);
    ed_refresh_controls(e);
    update_title(e);
    if (e->sound) {
        e->playing = FALSE;
        const char *err = player_load(s);
        if (err) ed_status(e, "The replayer couldn't take the song: %s", err);
        e->stale = FALSE;
    }
}

/* ---------------------------------------------------------------- playback */
void ed_play(Editor *e, gboolean from_top, gboolean pattern) { ed_play_at(e, from_top, pattern, 0); }

void ed_play_at(Editor *e, gboolean from_top, gboolean pattern, int row)
{
    if (!e->sound) {
        ed_status(e, "No sound output");
        return;
    }
    int pos = from_top ? 0 : e->songpos;
    e->song->state[0x1B] = (uint8_t)(pattern ? 0xFF : 0);
    const char *err = player_play_at(e->song, pos, pattern, row);
    e->stale = FALSE;
    if (err) {
        ed_status(e, "The replayer stopped: %s", err);
        return;
    }
    e->playing = TRUE;
    e->play_seconds = 0;
    gtk_label_set_text(GTK_LABEL(e->time), "0:00");
    e->play_pos = pos;
    e->play_row = row;
    ed_status(e, pattern ? "Playing the patterns at position %02X" : "Playing the song from position %02X", pos);
    pattern_view_redraw(e);
}

void ed_stop(Editor *e)
{
    if (e->sound)
        player_stop();
    e->playing = FALSE;
    pattern_view_redraw(e);
    song_view_redraw(e);
}

static int jammed[5];               /* the note each track last auditioned */

void ed_jam(Editor *e, int note, int track, gboolean second, int inst)
{
    if (!e->sound)
        return;
    if (e->stale && !e->playing) {                  /* the instruments as they are now */
        player_load(e->song);
        e->stale = FALSE;
    }
    int ch = track < MYM_YM_TRACKS ? track : (second ? 4 : 3);
    jammed[ch] = note;
    player_note(note, inst, ch);
}

/* a note key let go: the track's note stops if it's still the one that key started */
void ed_jam_release(Editor *e, int track, gboolean second)
{
    int ch = track < MYM_YM_TRACKS ? track : (second ? 4 : 3);
    if (!e->sound || !jammed[ch])
        return;
    jammed[ch] = 0;
    player_note(MYM_NOTE_OFF, 0, ch);
}

/* follow the replayer: its position, and the pattern scrolling with it (Config's Scroll) */
static gboolean follow(gpointer data)
{
    Editor *e = data;
    if (!e->sound || !e->playing)
        return G_SOURCE_CONTINUE;
    int secs = (int)player_clock() % 600;           /* (three digits, M:SS, as maxYMiser's) */
    if (secs != e->play_seconds) {
        e->play_seconds = secs;
        char t[16];
        g_snprintf(t, sizeof t, "%d:%02d", secs / 60, secs % 60);
        gtk_label_set_text(GTK_LABEL(e->time), t);
    }
    int pos = 0, row = 0;
    if (!player_position(&pos, &row)) {
        const char *err = player_error();
        if (err[0]) ed_status(e, "The replayer stopped: %s", err);
        e->playing = FALSE;
        pattern_view_redraw(e);
        return G_SOURCE_CONTINUE;
    }
    if (pos != e->play_pos || row != e->play_row) {
        e->play_pos = pos;
        e->play_row = row;
        if (e->song->state[ST_SCROLL] && !e->edit) {
            if (pos != e->songpos && !e->song->state[0x1B]) ed_set_songpos(e, pos);
            e->row = row;
        }
        pattern_view_redraw(e);
        song_view_redraw(e);
    }
    return G_SOURCE_CONTINUE;
}

void ed_load(Editor *e, const char *path)
{
    MymSong *s = mym_new();
    const char *err = mym_load_file(s, path);
    char *base = g_path_get_basename(path);
    if (err) {
        ed_status(e, "Couldn't open %s: %s", base, err);
        g_free(base);
        mym_free(s);
        return;
    }
    ed_new_song(e, s, path);
    const char *w = mym_load_warning();
    ed_status(e, "%s%s%s · %d song positions · %d patterns%s%s", s->title[0] ? s->title : base,
              s->artist[0] ? " by " : "", s->artist, s->length ? s->length : 256, mym_pattern_used_max(s) + 1,
              w[0] ? " · " : "", w);
    g_free(base);
}

/* ---------------------------------------------------------------- the configuration (MYM.CNF) */
char *ed_cnf_path(void) { return g_build_filename(g_get_user_config_dir(), "mymgtk", "MYM.CNF", NULL); }

static void load_cnf(Editor *e)
{
    char *path = ed_cnf_path();
    gchar *bytes = NULL;
    gsize n = 0;
    if (g_file_get_contents(path, &bytes, &n, NULL) && mym_cnf_unpack(&e->cnf, (const uint8_t *)bytes, n)) {
        memcpy(e->year, e->cnf.year, 4);
        e->year[4] = 0;
        mym_cnf_apply(&e->cnf, e->song);             /* (at start, as maxYMiser does) */
        g_strlcpy(e->song->year, e->year, sizeof e->song->year);
    }
    g_free(bytes);
    g_free(path);
}

/* after Zap/Pack clears the song: MYM.CNF read again and applied if Reload is ticked (sub_2cd3e) */
void ed_reapply_cnf(Editor *e)
{
    char *path = ed_cnf_path();
    gchar *bytes = NULL;
    gsize n = 0;
    MymCnf c;
    if (g_file_get_contents(path, &bytes, &n, NULL) && mym_cnf_unpack(&c, (const uint8_t *)bytes, n) && e->cnf.reload)
        mym_cnf_apply(&c, e->song);
    g_free(bytes);
    g_free(path);
}

gboolean ed_save_cnf(Editor *e)
{
    mym_cnf_capture(&e->cnf, e->song);
    memcpy(e->cnf.year, e->year, 4);
    uint8_t b[MYM_CNF_SIZE];
    mym_cnf_pack(&e->cnf, b);
    char *path = ed_cnf_path();
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    gboolean ok = g_file_set_contents(path, (const gchar *)b, MYM_CNF_SIZE, NULL);
    g_free(dir);
    g_free(path);
    return ok;
}

/* ---------------------------------------------------------------- window-wide keys */
/* The keys that work whatever has the focus (docs/re/keys.md 5, 6.3, 6.5), except while typing in a text field:
 * playback and edit mode, jam mode, and maxYMiser's Control + letter panel keys (taken by their place on the
 * keyboard, as the note keys are). Ctrl+Z is mymgtk's undo (in maxYMiser it opens Zap/Pack). */
static gboolean window_key(GtkEventControllerKey *c, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)c;
    Editor *e = data;
    gboolean ctrl = (mods & GDK_CONTROL_MASK) != 0, shift = (mods & GDK_SHIFT_MASK) != 0;
    int sc = code >= 8 ? (int)code - 8 : 0;
    if (ctrl && sc == 0x2C) {                                /* Z */
        if (shift) ed_redo(e); else ed_undo(e);
        return TRUE;
    }
    if (ctrl && sc == 0x15) { ed_redo(e); return TRUE; }     /* Y */
    if (ctrl && (sc == 0x0D || kv == GDK_KEY_plus || kv == GDK_KEY_KP_Add)) { pattern_view_zoom(e, 1); return TRUE; }
    if (ctrl && (sc == 0x0C || kv == GDK_KEY_KP_Subtract)) { pattern_view_zoom(e, -1); return TRUE; }
    if (ctrl && sc == 0x0B) { pattern_view_zoom(e, 0); return TRUE; }
    GtkWidget *focus = gtk_root_get_focus(GTK_ROOT(e->window));
    if (focus && (GTK_IS_TEXT(focus) || GTK_IS_EDITABLE(focus)))
        return FALSE;
    gboolean in_song = focus == e->songgrid;
    if (ctrl && !(mods & GDK_ALT_MASK)) {
        static const struct { uint8_t sc; const char *panel; } P[] = {
            {0x1E, "advedit"}, {0x30, "about"}, {0x2E, "config"}, {0x20, "diskop"}, {0x12, "seext"},
            {0x23, "help"}, {0x14, "transps"}, {0x2D, "normal"},
        };
        for (size_t i = 0; i < G_N_ELEMENTS(P); i++)
            if (P[i].sc == sc) { panels_show(e, P[i].panel); return TRUE; }
        switch (sc) {
        case 0x21: panels_disk(e, FALSE); return TRUE;           /* F: fast load (an SNDH) */
        case 0x1F: panels_disk(e, TRUE); return TRUE;            /* S: fast save */
        case 0x18: gtk_widget_grab_focus(e->songgrid); return TRUE;   /* O: the song editor */
        case 0x10: inst_panel_focus_seq(); return TRUE;          /* Q: the sequence editor */
        case 0x26: inst_panel_focus_field('L'); return TRUE;     /* L: the sequence's length */
        case 0x19: inst_panel_focus_field('P'); return TRUE;     /* P: its repeat */
        case 0x16: inst_panel_focus_field('U'); return TRUE;     /* U: the sequence number */
        case 0x2F: inst_panel_focus_field('V'); return TRUE;     /* V: the instrument's volume sequence */
        case 0x31: pattern_view_new_patterns(e, TRUE); return TRUE;   /* N: four empty patterns */
        case 0x13: gtk_widget_queue_draw(GTK_WIDGET(e->window)); return TRUE;   /* R: redraw */
        }
    }
    if (kv == GDK_KEY_space && !in_song) {                   /* playing: stop, edit off; else edit on/off */
        if (e->playing) { ed_stop(e); ed_set_edit(e, FALSE); }
        else ed_set_edit(e, !e->edit);
        return TRUE;
    }
    if (kv == GDK_KEY_Return && !shift && !in_song) {
        ed_set_edit(e, FALSE);
        if (ctrl) { ed_stop(e); ed_set_songpos(e, 0); ed_play(e, TRUE, FALSE); }
        else if (!e->playing) ed_play(e, FALSE, FALSE);
        return TRUE;
    }
    if (sc == 0x2B && !ctrl) {                               /* the # ~ key: play the patterns (Shift: from the row) */
        if (shift) { if (!e->playing) ed_play_at(e, FALSE, TRUE, e->row); }
        else ed_play(e, FALSE, TRUE);
        return TRUE;
    }
    if (kv == GDK_KEY_Shift_R) {                             /* Right Shift: record and play the patterns */
        if (ctrl) ed_play(e, FALSE, TRUE);
        else if (e->playing) ed_set_edit(e, !e->edit);
        else { ed_set_edit(e, TRUE); ed_play(e, FALSE, TRUE); }
        return TRUE;
    }
    if (kv == GDK_KEY_F10) {                                 /* jam mode on / off (manual 11) */
        e->song->state[ST_JAM] = shift ? 0 : 0xFF;
        if (e->sound) player_sync(e->song);
        ed_refresh_controls(e);
        ed_status(e, "Jam mode %s", shift ? "off" : "on");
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

/* the window in mymgtk's palette (palette.h): libadwaita's colours set to it, maxYMiser-like bevelled buttons,
 * hex fields as dark wells with amber digits, frames titled in light blue */
static const char *CSS =
    "@define-color window_bg_color #0f1626; @define-color window_fg_color #cfe0ff;"
    "@define-color view_bg_color #0c1220; @define-color view_fg_color #eaf2ff;"
    "@define-color headerbar_bg_color #172036; @define-color headerbar_fg_color #cfe0ff;"
    "@define-color headerbar_backdrop_color #131b2e; @define-color headerbar_shade_color rgba(0,0,0,0.4);"
    "@define-color popover_bg_color #172036; @define-color popover_fg_color #cfe0ff;"
    "@define-color dialog_bg_color #172036; @define-color dialog_fg_color #cfe0ff;"
    "@define-color card_bg_color #141d31; @define-color card_fg_color #cfe0ff;"
    "@define-color accent_bg_color #3d6fb8; @define-color accent_fg_color #ffffff; @define-color accent_color #8ab6ff;"
    "@define-color destructive_bg_color #a8423a; @define-color destructive_fg_color #ffffff;"
    "@define-color destructive_color #ff7a7a; @define-color borders #2b3a5c;"
    "frame { border: 1px solid #2b3a5c; border-radius: 6px; background-color: #141d31; }"
    "frame > label, .caption-heading { color: #8ab6ff; font-weight: bold; }"
    "frame > label { margin: 0 4px; }"
    ".caption { color: #9fb2d6; }"
    "button:not(.flat):not(.image-button):not(.titlebutton):not(.minimize):not(.maximize):not(.close) {"
    "  background-image: linear-gradient(to bottom, #2a3c61, #1f2d4a); color: #dbe8ff;"
    "  border: 1px solid #3a4d76; border-bottom-color: #121a2c; box-shadow: inset 0 1px rgba(255,255,255,0.08);"
    "  font-weight: bold; }"
    "button:not(.flat):not(.image-button):not(.titlebutton):not(.minimize):not(.maximize):not(.close):hover { background-image: linear-gradient(to bottom, #34497a, #263859); }"
    "button:not(.flat):not(.image-button):not(.titlebutton):not(.minimize):not(.maximize):not(.close):active, button:not(.flat):not(.image-button):not(.titlebutton):not(.minimize):not(.maximize):not(.close):checked {"
    "  background-image: none; background-color: #3d6fb8; color: #ffffff; }"
    "button.destructive-action { background-image: none; background-color: #a8423a; color: #ffffff; }"
    "headerbar button { font-weight: bold; }"
    "windowcontrols button { background-image: none; border: none; box-shadow: none; }"
    ".hexfield { min-height: 0; padding: 0 3px; min-width: 0; background-color: #0c1220; color: #ffc562;"
    "  border: 1px solid #2b3a5c; border-radius: 3px; font-family: monospace; }"
    ".sample-slots button { min-width: 0; padding: 2px 7px; font-family: monospace; }"
    ".sample-slots button:not(.flat):not(.image-button):not(.titlebutton):not(.minimize):not(.maximize):not(.close).sample-empty:not(:checked) { color: #5c6b8c; font-weight: normal; }"
    ".hexfield.seq-none { color: #3a4766; }"
    ".field-info { padding: 3px 8px; background-color: #0c1220; color: #b8c8e8; border-top: 1px solid #2b3a5c; }"
    ".bank-header { padding: 3px 8px 1px; color: #8ab6ff; font-weight: bold; background-color: #131b2e; }"
    ".hexfield:focus-within { border-color: #8ab6ff; box-shadow: 0 0 0 1px #3d6fb8; }"
    "entry { background-color: #0c1220; border: 1px solid #2b3a5c; }"
    "checkbutton check { background-color: #0c1220; border: 1px solid #3a4d76; }"
    "checkbutton check:checked { background-color: #3d6fb8; border-color: #8ab6ff; color: #ffffff; }"
    ".inst-names { background-color: #0c1220; }"
    ".inst-names row { min-height: 0; padding: 1px 0; color: #eaf2ff; }"
    ".inst-names row:selected { background-color: rgba(61,111,184,0.75); color: #ffffff; }"
    ".inst-num { padding: 0 6px; color: #b8c8e8; }"
    ".inst-names row:selected .inst-num { background-color: #3d6fb8; color: #ffffff; font-weight: bold; }"
    "dropdown > button { font-weight: normal; }"
    "textview, textview text { background-color: #0c1220; color: #cfe0ff; }";

/* ---------------------------------------------------------------- the example songs (examples/README.md) */
/* MYMGTK_EXAMPLES, else examples/ beside the program, else the installed data folder */
static char *examples_dir(void)
{
    const char *env = g_getenv("MYMGTK_EXAMPLES");
    if (env)
        return g_strdup(env);
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *dir = g_path_get_dirname(exe);
        char *ex = g_build_filename(dir, "examples", NULL);
        g_free(dir);
        g_free(exe);
        if (g_file_test(ex, G_FILE_TEST_IS_DIR))
            return ex;
        g_free(ex);
    }
    for (const char *const *d = g_get_system_data_dirs(); *d; d++) {
        char *ex = g_build_filename(*d, "mymgtk", "examples", NULL);
        if (g_file_test(ex, G_FILE_TEST_IS_DIR))
            return ex;
        g_free(ex);
    }
    return NULL;
}

static void open_example(GSimpleAction *a, GVariant *param, gpointer data)
{
    (void)a;
    Editor *e = data;
    char *dir = examples_dir();
    if (!dir)
        return;
    char *path = g_build_filename(dir, g_variant_get_string(param, NULL), NULL);
    ed_stop(e);
    ed_load(e, path);
    g_free(path);
    g_free(dir);
}

/* the menu: the examples' SNDH titles, in their file names' order */
static GtkWidget *examples_button(Editor *e)
{
    GtkWidget *b = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(b), "Examples");
    gtk_widget_set_tooltip_text(b, "Open an example song");
    char *dir = examples_dir();
    GDir *d = dir ? g_dir_open(dir, 0, NULL) : NULL;
    if (!d) {
        gtk_widget_set_sensitive(b, FALSE);
        g_free(dir);
        return b;
    }
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    for (const char *n; (n = g_dir_read_name(d));)
        if (g_str_has_suffix(n, ".SND") || g_str_has_suffix(n, ".snd"))
            g_ptr_array_add(names, g_strdup(n));
    g_dir_close(d);
    g_ptr_array_sort_values(names, (GCompareFunc)g_strcmp0);
    GMenu *menu = g_menu_new();
    for (guint i = 0; i < names->len; i++) {
        const char *n = g_ptr_array_index(names, i);
        char *path = g_build_filename(dir, n, NULL);
        MymSong *s = mym_new();
        char *label = !mym_load_file(s, path) && s->title[0]
                          ? g_strdup_printf("%s%s%s", s->title, s->artist[0] ? " · " : "", s->artist)
                          : g_strdup(n);
        mym_free(s);
        GMenuItem *it = g_menu_item_new(label, NULL);
        g_menu_item_set_action_and_target_value(it, "win.example", g_variant_new_string(n));
        g_menu_append_item(menu, it);
        g_object_unref(it);
        g_free(label);
        g_free(path);
    }
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(b), G_MENU_MODEL(menu));
    g_object_unref(menu);
    GSimpleAction *act = g_simple_action_new("example", G_VARIANT_TYPE_STRING);
    g_signal_connect(act, "activate", G_CALLBACK(open_example), e);
    g_action_map_add_action(G_ACTION_MAP(e->window), G_ACTION(act));
    g_object_unref(act);
    g_ptr_array_unref(names);
    g_free(dir);
    return b;
}

static void activate(GtkApplication *app, gpointer data)
{
    (void)data;
    Editor *e = &E;
    if (e->window) {
        gtk_window_present(GTK_WINDOW(e->window));
        return;
    }
    adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_FORCE_DARK);
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, CSS);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_window_set_default_icon_name("io.github.robcowell.mymgtk");
    e->window = ADW_APPLICATION_WINDOW(adw_application_window_new(app));
    gtk_window_set_default_size(GTK_WINDOW(e->window), 1280, 860);

    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    GtkWidget *undo = gtk_button_new_from_icon_name("edit-undo-symbolic");
    gtk_widget_set_tooltip_text(undo, "Undo (Ctrl+Z)");
    g_signal_connect_swapped(undo, "clicked", G_CALLBACK(ed_undo), e);
    GtkWidget *redo = gtk_button_new_from_icon_name("edit-redo-symbolic");
    gtk_widget_set_tooltip_text(redo, "Redo (Ctrl+Y)");
    g_signal_connect_swapped(redo, "clicked", G_CALLBACK(ed_redo), e);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), undo);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), redo);
    GtkWidget *transport = transport_new(e);
    gtk_widget_set_margin_start(transport, 12);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), transport);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), examples_button(e));
    /* Export WAV, and in its menu Export SNDH for Demos (a FLAG tag for demo tools: export.c) */
    GtkWidget *wav = adw_split_button_new();
    adw_split_button_set_label(ADW_SPLIT_BUTTON(wav), "Export WAV");
    gtk_widget_set_tooltip_text(wav, "Render the song once through, as the ST plays it, to a WAV file");
    g_signal_connect_swapped(wav, "clicked", G_CALLBACK(ed_export_wav), e);
    GMenu *xmenu = g_menu_new();
    g_menu_append(xmenu, "Export SNDH for Demos\u2026", "win.export-demo-sndh");
    adw_split_button_set_menu_model(ADW_SPLIT_BUTTON(wav), G_MENU_MODEL(xmenu));
    g_object_unref(xmenu);
    GSimpleAction *xact = g_simple_action_new("export-demo-sndh", NULL);
    g_signal_connect_swapped(xact, "activate", G_CALLBACK(ed_export_sndh_demo), e);
    g_action_map_add_action(G_ACTION_MAP(e->window), G_ACTION(xact));
    g_object_unref(xact);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), wav);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), midi_button_new(e));
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);

    /* the screen (after maxYMiser's): the panels (tabbed) over the channels, the instruments down the right */
    GtkWidget *screen = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(screen), 8);
    gtk_grid_set_row_spacing(GTK_GRID(screen), 8);
    gtk_widget_set_margin_start(screen, 8);
    gtk_widget_set_margin_end(screen, 8);
    gtk_widget_set_margin_top(screen, 6);
    GtkWidget *top = panels_new(e);
    gtk_widget_set_size_request(top, -1, 300);
    gtk_widget_set_vexpand(top, FALSE);          /* (the channels take the rest, as on the ST) */
    gtk_grid_attach(GTK_GRID(screen), top, 0, 0, 1, 1);
    GtkWidget *chans = pattern_view_new(e);
    GtkWidget *cf = gtk_frame_new(NULL);
    GtkWidget *cbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *csw = gtk_scrolled_window_new();          /* (larger text scrolls sideways, not the window wider) */
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(csw), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(csw), chans);
    gtk_widget_set_vexpand(csw, TRUE);
    gtk_box_append(GTK_BOX(cbox), csw);
    e->info = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(e->info), 0);
    gtk_label_set_ellipsize(GTK_LABEL(e->info), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(e->info, "field-info");
    gtk_box_append(GTK_BOX(cbox), e->info);
    gtk_frame_set_child(GTK_FRAME(cf), cbox);
    gtk_widget_set_hexpand(cf, TRUE);
    gtk_widget_set_vexpand(cf, TRUE);
    gtk_grid_attach(GTK_GRID(screen), cf, 0, 1, 1, 1);
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *sel = inst_selector_new(e);
    gtk_box_append(GTK_BOX(right), sel);
    gtk_box_append(GTK_BOX(right), inst_column_new(e));
    gtk_widget_set_size_request(right, 430, -1);
    gtk_grid_attach(GTK_GRID(screen), right, 1, 0, 1, 2);

    GtkWidget *main = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(screen, TRUE);
    gtk_box_append(GTK_BOX(main), screen);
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

    const char *aerr = NULL;
    e->sound = audio_open(&aerr) != 0;
    if (e->sound) {
        player_load(e->song);
        g_timeout_add(30, follow, e);
    }
    ed_set_songpos(e, 0);
    inst_panel_refresh(e);
    ed_refresh_controls(e);
    update_title(e);
    midi_start(e);
    if (e->sound)
        ed_status(e, "Return plays the song, # the patterns, Space stops · Space or Right Shift: record · notes on Z-M and Q-P · F1-F8 octave · Help lists the keys");
    else
        ed_status(e, "No sound output (%s)", aerr ? aerr : "SDL");
    gtk_window_present(GTK_WINDOW(e->window));
    gtk_widget_grab_focus(e->pattern);
    const char *panel = g_getenv("MYMGTK_PANEL");
    if (panel)
        panels_show(e, panel);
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
        ed_load(&E, path);
        g_free(path);
    }
    return 0;
}

int main(int argc, char **argv)
{
    E.song = mym_new();
    GDateTime *now = g_date_time_new_now_local();
    g_snprintf(E.year, sizeof E.year, "%04d", g_date_time_get_year(now));
    g_date_time_unref(now);
    g_strlcpy(E.song->year, E.year, sizeof E.song->year);
    /* maxYMiser's defaults (what it saves as MYM.CNF untouched), with this year */
    static const uint8_t DEFAULT_CNF[MYM_CNF_SIZE] = {0xff, 0x00, 0x07, 0x06, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00,
                                                      0xff, 0xff, 0x00, '2', '0', '2', '5', 0x00, 0x01, 0x02, 0x03,
                                                      0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00};
    mym_cnf_unpack(&E.cnf, DEFAULT_CNF, sizeof DEFAULT_CNF);
    memcpy(E.cnf.year, E.year, 4);
    mym_cnf_apply(&E.cnf, E.song);
    load_cnf(&E);
    E.undo = g_ptr_array_new_with_free_func(snapshot_free);
    E.redo = g_ptr_array_new_with_free_func(snapshot_free);
    AdwApplication *app = adw_application_new("io.github.robcowell.mymgtk", G_APPLICATION_HANDLES_OPEN |
                                              G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    g_signal_connect(app, "open", G_CALLBACK(open_files), NULL);
    int r = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    audio_close();
    mym_free(E.song);
    return r;
}
