/* ymonkey: the window. A header bar (open, play, undo and redo, save, export, the menu), the arrangement above
 * the piano roll, the instruments down the right, and a bottom bar with what the song uses of the chip and the
 * file. Edits go into the replayer as it plays (player_update), as in mymgtk. Undo keeps whole-song snapshots. */
#include <glib-unix.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "edit.h"
#include "engine/player.h"
#include "format.h"
#include "midi.h"
#include "widgets.h"
#include "ym.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

GtkWindow *ym_window;
MymSong *ym_song;

static AdwApplication *app;
static AdwToastOverlay *toasts;
static AdwWindowTitle *title;
static GtkButton *playbutton;
static GtkLabel *statuslabel, *timelabel, *limitslabel, *warnlabel;
static GtkWidget *warnbutton;
static char *songfile;
static bool sound, stale, wasplaying, quitting;
static double songseconds;

/* ---------------------------------------------------------------- messages */
void ym_toast(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *t = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    adw_toast_overlay_add_toast(toasts, adw_toast_new(t));
    g_free(t);
}

void ym_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *t = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    gtk_label_set_text(statuslabel, t);
    g_free(t);
}

bool ym_ste(void) { return ym_song->state[ST_DMAMODE] != 0; }
int ym_lanes(void) { return ym_ste() ? 4 : 3; }

const char *ym_lane_name(int t)
{
    static const char *const names[YM_LANES] = { "Voice A", "Voice B", "Voice C", "Drums (STe)" };
    return t >= 0 && t < YM_LANES ? names[t] : "";
}

/* ---------------------------------------------------------------- undo: whole-song snapshots */
typedef struct {
    MymSong *song;
    unsigned gen;
} Snap;

#define UNDO_MAX 100
static GPtrArray *undos, *redos;
static unsigned gen, generations, savedgen;

static void snap_free(gpointer p)
{
    Snap *s = p;
    mym_free(s->song);
    g_free(s);
}

static Snap *snap_now(void)
{
    Snap *s = g_new(Snap, 1);
    s->song = mym_new();
    mym_copy(s->song, ym_song);
    s->gen = gen;
    return s;
}

static bool dirty(void) { return gen != savedgen; }

static const char *songtitle(void)
{
    static char buf[256];
    if (ym_song->title[0]) return ym_song->title;
    if (songfile) {
        char *b = g_path_get_basename(songfile);
        g_strlcpy(buf, b, sizeof buf);
        g_free(b);
        return buf;
    }
    return "Untitled Song";
}

static void setaction(const char *name, bool on)
{
    GAction *a = g_action_map_lookup_action(G_ACTION_MAP(ym_window), name);
    if (a) g_simple_action_set_enabled(G_SIMPLE_ACTION(a), on);
}

static void update_title(void)
{
    char *t = g_strdup_printf("%s%s", dirty() ? "• " : "", songtitle());
    adw_window_title_set_title(title, t);
    adw_window_title_set_subtitle(title, ym_song->artist);
    g_free(t);
    setaction("undo", undos->len > 0);
    setaction("redo", redos->len > 0);
}

static void format_time(double seconds, char *buf, size_t n)
{
    int s = (int)(seconds + 0.5);
    g_snprintf(buf, n, "%d:%02d", s / 60, s % 60);
}

static void update_time(void)
{
    char now[16], total[16], buf[48];
    format_time(ym_playing() ? player_clock() : 0, now, sizeof now);
    format_time(songseconds, total, sizeof total);
    g_snprintf(buf, sizeof buf, "%s / %s", now, total);
    gtk_label_set_text(timelabel, buf);
}

/* how much of what a song can hold this one uses, and the chip's shared parts */
static void update_health(void)
{
    bool used[256];
    int patterns = 0, seqs = 0, insts = 0, samples = 0;
    mym_patterns_used(ym_song, used);
    for (int e = 0; e < arr_length(ym_song); e++)
        if (ym_song->songlist[e][3] < MYM_REAL_PATTERNS) used[ym_song->songlist[e][3]] = true;
    for (int p = 0; p < MYM_REAL_PATTERNS; p++) patterns += used[p];
    mym_sequences_used(ym_song, used);
    for (int q = 1; q < MYM_SEQUENCES; q++) seqs += used[q];
    for (int i = 1; i <= MYM_INSTRUMENTS; i++) {
        const uint8_t *in = mym_inst(ym_song, i);
        bool any = in[0] != 0;
        for (int k = 0; k < SEQ_KINDS; k++) any |= in[IN_SEQ + k] != 0;
        insts += any;
    }
    for (int i = 0; i < MYM_SAMPLES; i++) samples += mym_sample_len(ym_song, i) > 0;
    char buf[200];
    g_snprintf(buf, sizeof buf, "%d of %d patterns · %d of %d instruments · %d of 255 sequences · %d of 8 samples",
               patterns, MYM_REAL_PATTERNS, insts, MYM_INSTRUMENTS, seqs, samples);
    gtk_label_set_text(limitslabel, buf);
    const char *w = sound_view_warnings();
    gtk_widget_set_visible(warnbutton, w != NULL);
    if (w) gtk_label_set_text(warnlabel, w);
    double times[2 * MYM_SONGLEN];
    songseconds = arr_times(ym_song, times, MYM_SONGLEN);
    update_time();
}

void ym_refresh_all(void)
{
    arrange_view_refresh();
    roll_view_refresh();
    roll_view_instruments_changed();
    sound_view_refresh();
    update_title();
    update_health();
}

void ym_begin(void)
{
    g_ptr_array_add(undos, snap_now());
    if (undos->len > UNDO_MAX) g_ptr_array_remove_index(undos, 0);
    g_ptr_array_set_size(redos, 0);
    gen = ++generations;
}

void ym_cancel(void)
{
    if (!undos->len) return;
    Snap *s = g_ptr_array_steal_index(undos, undos->len - 1);
    gen = s->gen;
    snap_free(s);
}

static void to_player(void)
{
    if (sound) stale = !player_update(ym_song);
}

void ym_edited(void)
{
    to_player();
    ym_refresh_all();
}

static void undoredo(bool redo)
{
    GPtrArray *from = redo ? redos : undos, *to = redo ? undos : redos;
    if (!from->len) return;
    Snap *s = g_ptr_array_steal_index(from, from->len - 1);
    g_ptr_array_add(to, snap_now());
    mym_copy(ym_song, s->song);
    gen = s->gen;
    snap_free(s);
    ym_edited();
}

/* ---------------------------------------------------------------- playback */
bool ym_sound(void) { return sound; }

bool ym_playing(void) { return sound && player_position(NULL, NULL); }

static int looppos = -1;                         /* the position looping (its songpos isn't the replayer's) */

static void update_playbutton(void)
{
    bool p = ym_playing();
    gtk_button_set_icon_name(playbutton, p ? "media-playback-stop-symbolic" : "media-playback-start-symbolic");
    gtk_widget_set_tooltip_text(GTK_WIDGET(playbutton), p ? "Stop (Space)" : "Play the song (Space)");
}

/* the selected position's clips, every lane, over and over (maxYMiser's pattern play) */
void ym_play_position(int pos)
{
    if (!sound) { ym_toast("There's no sound output"); return; }
    if (pos < 0) arrange_selection(NULL, &pos);
    if (pos < 0 || pos >= arr_length(ym_song)) pos = 0;
    roll_view_release_all();
    /* pattern play plays the editor's "patterns shown" (state +4..+7), not a position: they're set from the
     * position for the start, and put back, so playing doesn't change what's saved */
    uint8_t shown[4];
    memcpy(shown, ym_song->state + ST_CURPATT, 4);
    memcpy(ym_song->state + ST_CURPATT, ym_song->songlist[pos], 4);
    ym_song->state[0x1B] = 0xFF;                 /* (pattern play) */
    const char *err = player_play(ym_song, pos, true);
    memcpy(ym_song->state + ST_CURPATT, shown, 4);
    ym_song->state[0x1B] = 0;
    looppos = err ? -1 : pos;
    stale = false;
    if (err) ym_toast("The replayer couldn't play the song: %s", err);
    else ym_status("Looping position %d (Space stops)", pos + 1);
    update_playbutton();
}

void ym_play_from(int pos)
{
    if (!sound) { ym_toast("There's no sound output"); return; }
    roll_view_release_all();
    ym_song->state[0x1B] = 0;                    /* (not pattern play) */
    looppos = -1;
    const char *err = player_play(ym_song, pos < 0 ? 0 : pos, false);
    stale = false;
    if (err) ym_toast("The replayer couldn't play the song: %s", err);
    update_playbutton();
}

void ym_stop(void)
{
    if (sound) player_stop();
    update_playbutton();
    arrange_view_tick(-1, -1, false);
    roll_view_tick(-1, -1, false);
}

static void toggle_play(void)
{
    if (ym_playing()) ym_stop();
    else ym_play_from(0);
}

void ym_jam(int note, int inst, int track)
{
    if (!sound) return;
    if (stale && !ym_playing()) {                /* the instruments as they are now */
        player_load(ym_song);
        stale = false;
    }
    ym_song->state[ST_CURINST] = (uint8_t)inst;
    player_note(note, inst, track);
}

void ym_jam_off(int track)
{
    if (sound) player_note(MYM_NOTE_OFF, 0, track);
}

static gboolean tick(gpointer data)
{
    (void)data;
    bool playing = ym_playing();
    int pos = -1, row = -1;
    if (playing) player_position(&pos, &row);
    if (playing && looppos >= 0) pos = looppos;
    if (playing || wasplaying) {
        arrange_view_tick(pos, row, playing);
        roll_view_tick(pos, row, playing);
        update_time();
    }
    if (playing != wasplaying) update_playbutton();
    if (wasplaying && !playing && sound) {
        const char *e = player_error();
        if (e && e[0]) ym_toast("The replayer stopped: %s", e);
    }
    wasplaying = playing;
    return G_SOURCE_CONTINUE;
}

/* ---------------------------------------------------------------- files */
static void set_songfile(const char *path)
{
    g_free(songfile);
    songfile = path ? g_canonicalize_filename(path, NULL) : NULL;
}

void ym_song_replaced(MymSong *s, const char *path)
{
    ym_stop();
    if (ym_song && ym_song != s) mym_free(ym_song);
    ym_song = s;
    if (!s->year[0]) {
        GDateTime *now = g_date_time_new_now_local();
        g_snprintf(s->year, sizeof s->year, "%04d", g_date_time_get_year(now));
        g_date_time_unref(now);
    }
    s->state[ST_MUTES] = 0;
    set_songfile(path);
    g_ptr_array_set_size(undos, 0);
    g_ptr_array_set_size(redos, 0);
    gen = savedgen = ++generations;
    if (sound) {
        const char *err = player_load(s);
        if (err) ym_toast("The replayer couldn't take the song: %s", err);
        stale = false;
    }
    arrange_select(0, 0);
    ym_refresh_all();
    ym_status("Click a clip to see its notes, drag it to move it (Ctrl to copy), right-click for more.");
}

void ym_open_path(const char *path)
{
    MymSong *s = mym_new();
    const char *err = mym_load_file(s, path);
    if (err) {
        mym_free(s);
        ym_toast("That song couldn't be opened: %s", err);
        return;
    }
    ym_song_replaced(s, path);
    const char *w = mym_load_warning();
    if (w && w[0]) ym_toast("%s", w);
}

static void (*pending)(void);

static void savesong_as(void);

static bool write_song(const char *path)
{
    Buf b = { 0 };
    mym_save_sndh(ym_song, replay_sndh167, replay_sndh167_len, true, 0, &b);
    bool ok = mym_write_file(path, &b);
    buf_free(&b);
    if (!ok) {
        ym_toast("The song couldn't be saved there");
        pending = NULL;
        return false;
    }
    set_songfile(path);
    savedgen = gen;
    update_title();
    ym_toast("Saved");
    if (pending) {
        void (*next)(void) = pending;
        pending = NULL;
        next();
    }
    return true;
}

static void save_song(void)
{
    if (songfile) write_song(songfile);
    else savesong_as();
}

static GListModel *song_filters(void)
{
    GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    GtkFileFilter *f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, "maxYMiser songs (SNDH)");
    gtk_file_filter_add_suffix(f, "snd");
    gtk_file_filter_add_suffix(f, "SND");
    gtk_file_filter_add_suffix(f, "sndh");
    gtk_file_filter_add_suffix(f, "mys");
    gtk_file_filter_add_suffix(f, "MYS");
    g_list_store_append(filters, f);
    g_object_unref(f);
    return G_LIST_MODEL(filters);
}

static void on_save_chosen(GObject *src, GAsyncResult *res, gpointer data)
{
    (void)data;
    GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!file) { pending = NULL; return; }
    file_dialog_used(file);
    char *path = g_file_get_path(file);
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    if (!strchr(base, '.')) {
        char *p = g_strconcat(path, ".snd", NULL);
        g_free(path);
        path = p;
    }
    write_song(path);
    g_free(path);
    g_object_unref(file);
}

static void savesong_as(void)
{
    char *dir = songfile ? g_path_get_dirname(songfile) : NULL;
    GtkFileDialog *fd = file_dialog_new("Save the Song", dir);
    GListModel *filters = song_filters();
    gtk_file_dialog_set_filters(fd, filters);
    char *name = songfile ? g_path_get_basename(songfile)
                          : g_strdup_printf("%s.snd", ym_song->title[0] ? ym_song->title : "Untitled");
    gtk_file_dialog_set_initial_name(fd, name);
    gtk_file_dialog_save(fd, ym_window, NULL, on_save_chosen, NULL);
    g_object_unref(filters);
    g_object_unref(fd);
    g_free(name);
    g_free(dir);
}

static void on_discard_response(AdwAlertDialog *d, const char *response, gpointer data)
{
    (void)d; (void)data;
    if (!strcmp(response, "save")) save_song();
    else if (!strcmp(response, "discard")) {
        void (*next)(void) = pending;
        pending = NULL;
        if (next) next();
    } else
        pending = NULL;
}

/* next now, or once the unsaved changes are saved or discarded */
static void confirm_discard(void (*next)(void))
{
    if (!dirty()) { next(); return; }
    pending = next;
    char *body = g_strdup_printf("“%s” has changes that haven't been saved.", songtitle());
    AdwDialog *d = adw_alert_dialog_new("Save Changes?", body);
    g_free(body);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "_Cancel", "discard", "_Discard", "save", "_Save", NULL);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "discard", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "save", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "save");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect(d, "response", G_CALLBACK(on_discard_response), NULL);
    adw_dialog_present(d, GTK_WIDGET(ym_window));
}

static void on_opened(GObject *src, GAsyncResult *res, gpointer data)
{
    (void)data;
    GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!file) return;
    file_dialog_used(file);
    char *path = g_file_get_path(file);
    ym_open_path(path);
    g_free(path);
    g_object_unref(file);
}

static void choose_open(void)
{
    GtkFileDialog *fd = file_dialog_new("Open a Song", NULL);
    GListModel *filters = song_filters();
    gtk_file_dialog_set_filters(fd, filters);
    gtk_file_dialog_open(fd, ym_window, NULL, on_opened, NULL);
    g_object_unref(filters);
    g_object_unref(fd);
}

static void new_song(void) { ym_song_replaced(start_empty_song(), NULL); }

static char *dropped;
static void open_dropped(void)
{
    if (dropped) ym_open_path(dropped);
    g_free(dropped);
    dropped = NULL;
}

static gboolean on_drop(GtkDropTarget *t, const GValue *v, double x, double y, gpointer d)
{
    (void)t; (void)x; (void)y; (void)d;
    GFile *f = g_value_get_object(v);
    char *path = f ? g_file_get_path(f) : NULL;
    if (!path) return FALSE;
    g_free(dropped);
    dropped = path;
    confirm_discard(open_dropped);
    return TRUE;
}

char *ym_examples_dir(void)
{
    const char *env = g_getenv("MYMGTK_EXAMPLES");
    if (env) return g_strdup(env);
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *dir = g_path_get_dirname(exe);
        char *ex = g_build_filename(dir, "examples", NULL);
        g_free(dir);
        g_free(exe);
        if (g_file_test(ex, G_FILE_TEST_IS_DIR)) return ex;
        g_free(ex);
    }
    for (const char *const *d = g_get_system_data_dirs(); *d; d++) {
        char *ex = g_build_filename(*d, "mymgtk", "examples", NULL);
        if (g_file_test(ex, G_FILE_TEST_IS_DIR)) return ex;
        g_free(ex);
    }
    return NULL;
}

/* ---------------------------------------------------------------- the song's details */
static void details_changed(GtkEditable *e, gpointer field)
{
    char *dst = field;
    const char *t = gtk_editable_get_text(e);
    if (!strcmp(dst, t)) return;
    ym_begin();
    g_strlcpy(dst, t, 27);
    ym_edited();
}

static void song_details(void)
{
    AdwDialog *d = adw_alert_dialog_new("Song Details", "Saved in the SNDH, where players show them.");
    GtkWidget *box = gtk_list_box_new();
    gtk_widget_add_css_class(box, "boxed-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(box), GTK_SELECTION_NONE);
    const char *labels[2] = { "Title", "Composer" };
    char *fields[2] = { ym_song->title, ym_song->artist };
    for (int i = 0; i < 2; i++) {
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), labels[i]);
        gtk_editable_set_text(GTK_EDITABLE(row), fields[i]);
        gtk_editable_set_max_width_chars(GTK_EDITABLE(row), 26);
        g_signal_connect(row, "changed", G_CALLBACK(details_changed), fields[i]);
        gtk_list_box_append(GTK_LIST_BOX(box), row);
    }
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "close", "_Close");
    adw_dialog_present(d, GTK_WIDGET(ym_window));
}

/* ---------------------------------------------------------------- mymgtk */
char *ym_mymgtk_command(void)
{
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *dir = g_path_get_dirname(exe);
        char *m = g_build_filename(dir, "mymgtk", NULL);
        g_free(dir);
        g_free(exe);
        if (g_file_test(m, G_FILE_TEST_IS_EXECUTABLE)) return m;
        g_free(m);
    }
    char *m = g_find_program_in_path("mymgtk");
    return m;
}

static void launch_mymgtk(void)
{
    char *cmd = ym_mymgtk_command();
    if (!cmd) { ym_toast("mymgtk isn't installed"); return; }
    char *argv[] = { cmd, songfile, NULL };
    GError *err = NULL;
    if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, &err)) {
        ym_toast("mymgtk couldn't be started: %s", err->message);
        g_error_free(err);
    } else
        ym_toast("Opened in mymgtk: save it there, then open it here again to see the changes");
    g_free(cmd);
}

static void open_in_mymgtk(void)
{
    if (!songfile || dirty()) {
        pending = launch_mymgtk;
        save_song();
        return;
    }
    launch_mymgtk();
}

/* ---------------------------------------------------------------- MIDI: notes from a controller */
static gboolean midi_readable(gint fd, GIOCondition c, gpointer d)
{
    (void)fd; (void)c; (void)d;
    uint8_t m[256];
    int n;
    while ((n = midi_read(m, sizeof m)) > 0) {
        if (n < 3) continue;
        int kind = m[0] & 0xF0;
        if (kind == 0x90) roll_view_midi_note(m[1], m[2]);
        else if (kind == 0x80) roll_view_midi_note(m[1], 0);
    }
    return G_SOURCE_CONTINUE;
}

static bool connect_input(const char *name, bool on)
{
    MidiPort ports[64];
    int n = midi_list(ports, 64, true);
    for (int i = 0; i < n; i++)
        if (!strcmp(ports[i].name, name)) return midi_connect(ports[i].client, ports[i].port, true, on);
    return false;
}

static void midi_start(void)
{
    const char *err = NULL;
    midi_set_name("ymonkey");
    if (!midi_open(&err)) return;
    struct pollfd fds[8];
    int n = midi_poll_fds(fds, 8);
    for (int i = 0; i < n; i++) g_unix_fd_add(fds[i].fd, G_IO_IN, midi_readable, NULL);
    char *name = setting_get("ymonkey", "midi-input");
    if (name && name[0] && !connect_input(name, true)) g_printerr("ymonkey: the MIDI input \"%s\" isn't there\n", name);
    g_free(name);
}

static void on_midi_chosen(GObject *drop, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(drop));
    GtkStringObject *item = gtk_drop_down_get_selected_item(GTK_DROP_DOWN(drop));
    const char *name = sel && item ? gtk_string_object_get_string(item) : "";
    char *old = setting_get("ymonkey", "midi-input");
    if (old && old[0]) connect_input(old, false);
    g_free(old);
    if (name[0] && !connect_input(name, true)) ym_toast("That MIDI input couldn't be connected");
    setting_set("ymonkey", "midi-input", name);
}

static void choose_midi(void)
{
    if (!midi_is_open()) { ym_toast("MIDI isn't available (the ALSA sequencer couldn't be opened)"); return; }
    AdwDialog *d = adw_alert_dialog_new("MIDI Input", "Notes played on this MIDI controller sound with the current "
                                        "instrument, and are written into the clip when step entry is on.");
    MidiPort ports[64];
    int n = midi_list(ports, 64, true), selected = 0;
    char *cur = setting_get("ymonkey", "midi-input");
    GtkStringList *list = gtk_string_list_new(NULL);
    gtk_string_list_append(list, "Off");
    for (int i = 0; i < n; i++) {
        gtk_string_list_append(list, ports[i].name);
        if (cur && !strcmp(cur, ports[i].name)) selected = i + 1;
    }
    if (cur && cur[0] && !selected) {             /* (the saved one stays listed when it isn't plugged in) */
        gtk_string_list_append(list, cur);
        selected = n + 1;
    }
    g_free(cur);
    GtkWidget *drop = gtk_drop_down_new(G_LIST_MODEL(list), NULL);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), (guint)selected);
    g_signal_connect(drop, "notify::selected", G_CALLBACK(on_midi_chosen), NULL);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), drop);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "close", "_Close");
    adw_dialog_present(d, GTK_WIDGET(ym_window));
}

/* ---------------------------------------------------------------- quitting */
static void quit_now(void)
{
    if (quitting) return;
    quitting = true;
    roll_view_release_all();
    if (sound) { player_stop(); audio_close(); }
    midi_close();
    g_application_quit(G_APPLICATION(app));
}

static gboolean on_close_request(GtkWindow *w, gpointer d)
{
    (void)w; (void)d;
    confirm_discard(quit_now);
    return TRUE;
}

static gboolean on_signal(gpointer d)
{
    (void)d;
    quit_now();
    return G_SOURCE_REMOVE;
}

/* key releases don't come while another window has the focus */
static void on_active(GtkWindow *w, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (!gtk_window_is_active(w)) roll_view_release_all();
}

/* ---------------------------------------------------------------- actions */
static void act(GSimpleAction *a, GVariant *param, gpointer data)
{
    (void)param; (void)data;
    const char *n = g_action_get_name(G_ACTION(a));
    if (!strcmp(n, "new")) confirm_discard(new_song);
    else if (!strcmp(n, "template")) confirm_discard(start_with_a_beat);
    else if (!strcmp(n, "open")) confirm_discard(choose_open);
    else if (!strcmp(n, "save")) save_song();
    else if (!strcmp(n, "save-as")) savesong_as();
    else if (!strcmp(n, "undo")) undoredo(false);
    else if (!strcmp(n, "redo")) undoredo(true);
    else if (!strcmp(n, "details")) song_details();
    else if (!strcmp(n, "learn")) start_learn();
    else if (!strcmp(n, "welcome")) confirm_discard(start_welcome);
    else if (!strcmp(n, "mymgtk")) open_in_mymgtk();
    else if (!strcmp(n, "midi")) choose_midi();
    else if (!strcmp(n, "export-audio")) export_audio();
    else if (!strcmp(n, "export-sndh")) export_sndh();
    else if (!strcmp(n, "export-mys")) export_mys_myv();
    else if (!strcmp(n, "quit")) confirm_discard(quit_now);
}

static const GActionEntry actions[] = {
    { "new", act, NULL, NULL, NULL, { 0 } }, { "template", act, NULL, NULL, NULL, { 0 } }, { "open", act, NULL, NULL, NULL, { 0 } }, { "save", act, NULL, NULL, NULL, { 0 } }, { "save-as", act, NULL, NULL, NULL, { 0 } }, { "undo", act, NULL, NULL, NULL, { 0 } },
    { "redo", act, NULL, NULL, NULL, { 0 } }, { "details", act, NULL, NULL, NULL, { 0 } }, { "learn", act, NULL, NULL, NULL, { 0 } }, { "welcome", act, NULL, NULL, NULL, { 0 } }, { "mymgtk", act, NULL, NULL, NULL, { 0 } }, { "midi", act, NULL, NULL, NULL, { 0 } },
    { "export-audio", act, NULL, NULL, NULL, { 0 } }, { "export-sndh", act, NULL, NULL, NULL, { 0 } }, { "export-mys", act, NULL, NULL, NULL, { 0 } }, { "quit", act, NULL, NULL, NULL, { 0 } },
};

static GMenuModel *main_menu(void)
{
    GMenu *m = g_menu_new(), *s;
    const char *items[][2] = {
        { "_New Song", "win.new" }, { "New Song with a _Beat", "win.template" }, { "_Open…", "win.open" }, { NULL, NULL },
        { "_Save", "win.save" }, { "Save _As…", "win.save-as" }, { "Song _Details…", "win.details" }, { NULL, NULL },
        { "Open in _mymgtk", "win.mymgtk" }, { NULL, NULL },
        { "_Learn the YM", "win.learn" }, { "_Welcome Screen", "win.welcome" }, { "_MIDI Input…", "win.midi" }, { NULL, NULL },
        { "_Quit", "win.quit" }, { NULL, NULL },
    };
    s = g_menu_new();
    for (size_t i = 0; i < G_N_ELEMENTS(items); i++) {
        if (items[i][0]) { g_menu_append(s, items[i][0], items[i][1]); continue; }
        g_menu_append_section(m, NULL, G_MENU_MODEL(s));
        g_object_unref(s);
        s = g_menu_new();
    }
    g_object_unref(s);
    return G_MENU_MODEL(m);
}

static GtkWidget *icon_button(const char *icon, const char *tip, const char *action)
{
    GtkWidget *b = gtk_button_new_from_icon_name(icon);
    gtk_widget_set_tooltip_text(b, tip);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(b), action);
    return b;
}

static void loop_clicked(void) { ym_play_position(-1); }

static gboolean sc_play(GtkWidget *w, GVariant *a, gpointer d) { (void)w; (void)a; (void)d; toggle_play(); return TRUE; }
static gboolean sc_stop(GtkWidget *w, GVariant *a, gpointer d) { (void)w; (void)a; (void)d; ym_stop(); return TRUE; }
static gboolean sc_loop(GtkWidget *w, GVariant *a, gpointer d)
{
    (void)w; (void)a; (void)d;
    if (ym_playing()) ym_stop();
    else ym_play_position(-1);
    return TRUE;
}

static void add_shortcut(GtkShortcutController *sc, const char *accel, GtkShortcutFunc fn)
{
    gtk_shortcut_controller_add_shortcut(sc, gtk_shortcut_new(gtk_shortcut_trigger_parse_string(accel),
                                                              gtk_callback_action_new(fn, NULL, NULL)));
}

static const char *initial_file;

/* MYMGTK_SCREENSHOT=<png>: the window into a PNG after MYMGTK_SCREENSHOT_AFTER ms (default 1500), then quit */
static gboolean screenshot(gpointer data)
{
    const char *path = data;
    GtkWidget *w = GTK_WIDGET(ym_window);
    GdkPaintable *p = gtk_widget_paintable_new(w);
    int width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(p, snap, width, height);
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    if (node) {
        GskRenderer *r = gtk_native_get_renderer(GTK_NATIVE(w));
        GdkTexture *tex = gsk_renderer_render_texture(r, node, &GRAPHENE_RECT_INIT(0, 0, width, height));
        gdk_texture_save_to_png(tex, path);
        g_object_unref(tex);
        gsk_render_node_unref(node);
    }
    g_object_unref(p);
    quit_now();
    return G_SOURCE_REMOVE;
}

static void on_activate(GtkApplication *application, gpointer data)
{
    (void)data;
    static const char *accels[][3] = {
        { "win.new", "<Control>n", NULL }, { "win.open", "<Control>o", NULL }, { "win.save", "<Control>s", NULL },
        { "win.save-as", "<Control><Shift>s", NULL }, { "win.undo", "<Control>z", NULL },
        { "win.redo", "<Control><Shift>z", "<Control>y" }, { "win.quit", "<Control>q", NULL },
        { "win.export-audio", "<Control>e", NULL }, { "win.learn", "F1", NULL },
    };
    ym_window = GTK_WINDOW(adw_application_window_new(application));
    gtk_window_set_default_size(ym_window, 1440, 860);
    g_signal_connect(ym_window, "close-request", G_CALLBACK(on_close_request), NULL);
    g_signal_connect(ym_window, "notify::is-active", G_CALLBACK(on_active), NULL);
    g_action_map_add_action_entries(G_ACTION_MAP(ym_window), actions, G_N_ELEMENTS(actions), NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(accels); i++) {
        const char *list[] = { accels[i][1], accels[i][2], NULL };
        gtk_application_set_accels_for_action(application, accels[i][0], list);
    }
    undos = g_ptr_array_new_with_free_func(snap_free);
    redos = g_ptr_array_new_with_free_func(snap_free);
    ym_song = start_empty_song();

    const char *err = NULL;
    sound = audio_open(&err) != 0;
    midi_start();

    GtkWidget *view = adw_toolbar_view_new();
    GtkWidget *header = adw_header_bar_new();
    title = ADW_WINDOW_TITLE(adw_window_title_new("ymonkey", ""));
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), GTK_WIDGET(title));
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), icon_button("document-open-symbolic", "Open a song (Ctrl+O)", "win.open"));
    playbutton = GTK_BUTTON(gtk_button_new_from_icon_name("media-playback-start-symbolic"));
    gtk_widget_add_css_class(GTK_WIDGET(playbutton), "suggested-action");
    g_signal_connect_swapped(playbutton, "clicked", G_CALLBACK(toggle_play), NULL);
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), GTK_WIDGET(playbutton));
    GtkWidget *loopbutton = gtk_button_new_from_icon_name("media-playlist-repeat-symbolic");
    gtk_widget_set_tooltip_text(loopbutton, "Loop the selected position: its clips in every lane (Shift+Space)");
    g_signal_connect_swapped(loopbutton, "clicked", G_CALLBACK(loop_clicked), NULL);
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), loopbutton);

    GtkWidget *menu = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu), "open-menu-symbolic");
    gtk_widget_set_tooltip_text(menu, "Main menu");
    GMenuModel *model = main_menu();
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(menu), model);
    g_object_unref(model);
    gtk_menu_button_set_primary(GTK_MENU_BUTTON(menu), TRUE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), menu);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(box, "linked");
    gtk_box_append(GTK_BOX(box), icon_button("edit-undo-symbolic", "Undo (Ctrl+Z)", "win.undo"));
    gtk_box_append(GTK_BOX(box), icon_button("edit-redo-symbolic", "Redo (Ctrl+Shift+Z)", "win.redo"));
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), box);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), icon_button("document-save-symbolic", "Save (Ctrl+S)", "win.save"));
    {
        GMenu *m = g_menu_new();
        g_menu_append(m, "Audio (WAV)…", "win.export-audio");
        g_menu_append(m, "SNDH Music File…", "win.export-sndh");
        g_menu_append(m, "maxYMiser Song and Voices (.MYS + .MYV)…", "win.export-mys");
        GtkWidget *b = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(b), "document-send-symbolic");
        gtk_widget_set_tooltip_text(b, "Export the song");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(b), G_MENU_MODEL(m));
        g_object_unref(m);
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), b);
    }
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), header);

    GtkWidget *content = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_paned_set_start_child(GTK_PANED(content), arrange_view_new());
    gtk_paned_set_end_child(GTK_PANED(content), roll_view_new());
    gtk_paned_set_position(GTK_PANED(content), 372);
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *side = sound_view_new();
    gtk_paned_set_start_child(GTK_PANED(paned), content);
    gtk_paned_set_end_child(GTK_PANED(paned), side);
    gtk_paned_set_resize_end_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_shrink_end_child(GTK_PANED(paned), FALSE);
    gtk_widget_set_size_request(side, 340, -1);
    toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(toasts, paned);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), GTK_WIDGET(toasts));

    GtkWidget *bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_start(bottom, 12);
    gtk_widget_set_margin_end(bottom, 12);
    gtk_widget_set_margin_top(bottom, 6);
    gtk_widget_set_margin_bottom(bottom, 6);
    statuslabel = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(statuslabel, 0);
    gtk_label_set_ellipsize(statuslabel, PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(GTK_WIDGET(statuslabel), TRUE);
    gtk_box_append(GTK_BOX(bottom), GTK_WIDGET(statuslabel));
    limitslabel = GTK_LABEL(gtk_label_new(""));
    gtk_widget_add_css_class(GTK_WIDGET(limitslabel), "dim-label");
    gtk_widget_set_tooltip_text(GTK_WIDGET(limitslabel), "How much of what a song can hold this one uses");
    gtk_box_append(GTK_BOX(bottom), GTK_WIDGET(limitslabel));
    {
        GtkWidget *pop = gtk_popover_new();
        warnlabel = GTK_LABEL(gtk_label_new(""));
        gtk_label_set_wrap(warnlabel, TRUE);
        gtk_label_set_max_width_chars(warnlabel, 44);
        gtk_popover_set_child(GTK_POPOVER(pop), GTK_WIDGET(warnlabel));
        warnbutton = gtk_menu_button_new();
        gtk_menu_button_set_label(GTK_MENU_BUTTON(warnbutton), "Shared parts");
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(warnbutton), "dialog-warning-symbolic");
        gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(warnbutton), FALSE);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(warnbutton), pop);
        gtk_widget_add_css_class(warnbutton, "flat");
        gtk_widget_add_css_class(warnbutton, "warning");
        gtk_widget_set_tooltip_text(warnbutton, "More than one voice uses a part of the chip there's only one of");
        gtk_widget_set_visible(warnbutton, FALSE);
        gtk_box_append(GTK_BOX(bottom), warnbutton);
    }
    timelabel = GTK_LABEL(gtk_label_new(""));
    gtk_widget_add_css_class(GTK_WIDGET(timelabel), "numeric");
    gtk_box_append(GTK_BOX(bottom), GTK_WIDGET(timelabel));
    adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(view), bottom);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(ym_window), view);

    GtkEventController *sc = gtk_shortcut_controller_new();
    gtk_shortcut_controller_set_scope(GTK_SHORTCUT_CONTROLLER(sc), GTK_SHORTCUT_SCOPE_GLOBAL);
    add_shortcut(GTK_SHORTCUT_CONTROLLER(sc), "space", sc_play);
    add_shortcut(GTK_SHORTCUT_CONTROLLER(sc), "Escape", sc_stop);
    add_shortcut(GTK_SHORTCUT_CONTROLLER(sc), "<Shift>space", sc_loop);
    gtk_widget_add_controller(GTK_WIDGET(ym_window), sc);
    GtkDropTarget *drop = gtk_drop_target_new(G_TYPE_FILE, GDK_ACTION_COPY);
    g_signal_connect(drop, "drop", G_CALLBACK(on_drop), NULL);
    gtk_widget_add_controller(GTK_WIDGET(ym_window), GTK_EVENT_CONTROLLER(drop));

    ym_song_replaced(ym_song, NULL);
    if (initial_file) ym_open_path(initial_file);
    g_timeout_add(30, tick, NULL);
    gtk_window_present(ym_window);
    if (!sound) ym_toast("Sound output couldn't be started: %s", err ? err : "");
    const char *shot = g_getenv("MYMGTK_SCREENSHOT");
    if (shot) {
        const char *after = g_getenv("MYMGTK_SCREENSHOT_AFTER");
        g_timeout_add(after ? atoi(after) : 1500, screenshot, (gpointer)shot);
    }
    if (!initial_file) start_welcome();
}

int main(int argc, char **argv)
{
    if (argc > 1) initial_file = argv[1];
    app = adw_application_new(YM_APPID, G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    g_unix_signal_add(SIGINT, on_signal, NULL);
    g_unix_signal_add(SIGTERM, on_signal, NULL);
    int status = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    return status;
}
