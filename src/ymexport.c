/* ymonkey: export. Audio (a WAV: the song a number of times through, with a fade-out, normalised), an SNDH
 * with its play time set (players show it, and stop there), and maxYMiser's own pair of files (.MYS + .MYV). */
#include <string.h>

#include "audio.h"
#include "engine/player.h"
#include "format.h"
#include "render.h"
#include "widgets.h"
#include "ym.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

static char *default_name(const char *ext)
{
    const char *t = ym_song->title[0] ? ym_song->title : "song";
    char *n = g_strdup_printf("%s.%s", t, ext);
    for (char *c = n; *c; c++) if (*c == '/') *c = '-';
    return n;
}

static GtkFileDialog *save_dialog(const char *title, const char *ext)
{
    GtkFileDialog *fd = file_dialog_new(title, NULL);
    char *n = default_name(ext);
    gtk_file_dialog_set_initial_name(fd, n);
    g_free(n);
    return fd;
}

static char *chosen_path(GObject *src, GAsyncResult *res, const char *ext)
{
    GFile *f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return NULL;
    file_dialog_used(f);
    char *path = g_file_get_path(f);
    g_object_unref(f);
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    if (!strchr(base, '.')) {
        char *p = g_strconcat(path, ".", ext, NULL);
        g_free(path);
        path = p;
    }
    return path;
}

/* ---------------------------------------------------------------- audio */
static int loops = 2;
static double fade = 5;
static char *wavpath;

static gboolean render_step_cb(gpointer data)
{
    Render *r = data;
    if (render_step(r, 6)) {
        int s = (int)render_seconds(r);
        ym_status("Exporting: %d:%02d rendered…", s / 60, s % 60);
        return G_SOURCE_CONTINUE;
    }
    const char *err = render_error(r);
    bool ok = !err && render_write_wav(r, wavpath);
    int s = (int)render_seconds(r);
    render_free(r);
    audio_pause(0);
    player_load(ym_song);
    char *base = g_path_get_basename(wavpath);
    if (err) ym_toast("The export stopped: %s", err);
    else if (!ok) ym_toast("Couldn't write %s", base);
    else {
        ym_toast("Exported %s (%d:%02d)", base, s / 60, s % 60);
        ym_status("Exported %s", wavpath);
    }
    g_free(base);
    return G_SOURCE_REMOVE;
}

static void on_wav_chosen(GObject *src, GAsyncResult *res, gpointer d)
{
    (void)d;
    char *path = chosen_path(src, res, "wav");
    if (!path) return;
    g_free(wavpath);
    wavpath = path;
    ym_stop();
    audio_pause(1);
    RenderOpts o = { .loops = loops, .fade = fade, .normalise = true };
    const char *err = NULL;
    Render *r = render_begin(ym_song, &o, &err);
    if (!r) {
        audio_pause(0);
        ym_toast("The replayer couldn't take the song: %s", err ? err : "");
        return;
    }
    g_idle_add(render_step_cb, r);
}

static void on_audio_response(AdwAlertDialog *d, const char *response, gpointer data)
{
    GtkWidget **w = data;
    if (!strcmp(response, "export")) {
        loops = (int)gtk_spin_button_get_value(GTK_SPIN_BUTTON(w[0]));
        fade = gtk_spin_button_get_value(GTK_SPIN_BUTTON(w[1]));
        GtkFileDialog *fd = save_dialog("Export as a WAV", "wav");
        gtk_file_dialog_save(fd, ym_window, NULL, on_wav_chosen, NULL);
        g_object_unref(fd);
    }
    (void)d;
    g_free(w);
}

static GtkWidget *spin_row(GtkWidget *box, const char *title, const char *sub, double lo, double hi, double v)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    GtkWidget *s = gtk_spin_button_new_with_range(lo, hi, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(s), v);
    gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), s);
    gtk_list_box_append(GTK_LIST_BOX(box), row);
    return s;
}

void export_audio(void)
{
    if (!ym_sound()) player_open(48000);
    AdwDialog *d = adw_alert_dialog_new("Export Audio", "A WAV of the song as the ST plays it, made louder to "
                                        "just under full scale.");
    GtkWidget *box = gtk_list_box_new();
    gtk_widget_add_css_class(box, "boxed-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(box), GTK_SELECTION_NONE);
    GtkWidget **w = g_new(GtkWidget *, 2);
    w[0] = spin_row(box, "Times through", "The song plays to its end, then repeats from the loop", 1, 8, loops);
    w[1] = spin_row(box, "Fade-out", "Seconds after the last time through (0: none)", 0, 20, fade);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "_Cancel", "export", "_Export…", NULL);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "export", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "export");
    g_signal_connect(d, "response", G_CALLBACK(on_audio_response), w);
    adw_dialog_present(d, GTK_WIDGET(ym_window));
}

/* ---------------------------------------------------------------- SNDH */
static void on_sndh_chosen(GObject *src, GAsyncResult *res, gpointer d)
{
    (void)d;
    char *path = chosen_path(src, res, "snd");
    if (!path) return;
    double times[2 * MYM_SONGLEN];
    double secs = arr_times(ym_song, times, MYM_SONGLEN);
    Buf b = { 0 };
    mym_save_sndh(ym_song, replay_sndh167, replay_sndh167_len, true, (unsigned)(secs + 0.5), &b);
    char *base = g_path_get_basename(path);
    if (mym_write_file(path, &b)) ym_toast("Exported %s", base);
    else ym_toast("Couldn't write %s", base);
    buf_free(&b);
    g_free(base);
    g_free(path);
}

void export_sndh(void)
{
    GtkFileDialog *fd = save_dialog("Export an SNDH (with its play time)", "snd");
    gtk_file_dialog_save(fd, ym_window, NULL, on_sndh_chosen, NULL);
    g_object_unref(fd);
}

/* ---------------------------------------------------------------- .MYS + .MYV */
static void on_mys_chosen(GObject *src, GAsyncResult *res, gpointer d)
{
    (void)d;
    char *path = chosen_path(src, res, "MYS");
    if (!path) return;
    char *dot = strrchr(path, '.');
    char *stem = g_strndup(path, (gsize)(dot - path));
    bool upper = g_ascii_isupper(dot[1]);
    char *mys = g_strconcat(stem, upper ? ".MYS" : ".mys", NULL), *myv = g_strconcat(stem, upper ? ".MYV" : ".myv", NULL);
    Buf a = { 0 }, b = { 0 };
    mym_save_mys(ym_song, &a);
    mym_save_myv(ym_song, &b);
    bool ok = mym_write_file(mys, &a) && mym_write_file(myv, &b);
    char *base = g_path_get_basename(stem);
    if (ok) ym_toast("Exported %s.MYS and .MYV", base);
    else ym_toast("Couldn't write %s", base);
    buf_free(&a);
    buf_free(&b);
    g_free(base);
    g_free(mys);
    g_free(myv);
    g_free(stem);
    g_free(path);
}

void export_mys_myv(void)
{
    GtkFileDialog *fd = save_dialog("Export maxYMiser's Song and Voices (.MYS is the song; .MYV beside it)", "MYS");
    gtk_file_dialog_save(fd, ym_window, NULL, on_mys_chosen, NULL);
    g_object_unref(fd);
}
