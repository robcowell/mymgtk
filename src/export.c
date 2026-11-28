/* Export WAV (mymgtk's own; maxYMiser has none): the song once through, to where it loops, rendered by the
 * emulated ST as it plays it, into a 16-bit stereo WAV at the output's rate. The machine is the one playback
 * uses, so playback stops and the sound output pauses while it renders (about 90 times faster than real time):
 * render.c. Export SNDH for Demos is here too (below). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "engine/player.h"
#include "render.h"
#include "sndhflag.h"
#include "ui.h"
#include "widgets.h"

typedef struct {
    Editor *e;
    Render *r;
    char *name, *path;
} Export;

static void finish(Export *x)
{
    const char *err = render_error(x->r);
    gboolean ok = render_write_wav(x->r, x->path);
    unsigned secs = (unsigned)render_seconds(x->r);
    render_free(x->r);
    x->e->playing = FALSE;
    audio_pause(FALSE);
    if (err) ed_status(x->e, "Export stopped: %s", err);
    else if (!ok) ed_status(x->e, "Couldn't write %s", x->name);
    else ed_status(x->e, "Exported %s: %u:%02u", x->name, secs / 60, secs % 60);
    g_free(x->name);
    g_free(x->path);
    g_free(x);
}

static gboolean step(gpointer data)
{
    Export *x = data;
    if (!render_step(x->r, 4)) {                 /* (4 seconds a turn, then the window gets a look in) */
        finish(x);
        return G_SOURCE_REMOVE;
    }
    unsigned secs = (unsigned)render_seconds(x->r);
    ed_status(x->e, "Exporting %s: %u:%02u", x->name, secs / 60, secs % 60);
    return G_SOURCE_CONTINUE;
}

static void chosen(GObject *src, GAsyncResult *res, gpointer data)
{
    Editor *e = data;
    GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!file) return;
    file_dialog_used(file);
    char *path = g_file_get_path(file);
    g_object_unref(file);
    ed_stop(e);
    audio_pause(TRUE);
    RenderOpts o = { .loops = 1 };
    const char *err = NULL;
    Render *r = render_begin(e->song, &o, &err);
    if (!r) {
        audio_pause(FALSE);
        ed_status(e, "The replayer couldn't take the song: %s", err);
        g_free(path);
        return;
    }
    e->stale = FALSE;
    Export *x = g_new0(Export, 1);
    x->e = e;
    x->r = r;
    x->name = g_path_get_basename(path);
    x->path = path;
    g_idle_add(step, x);
}

/* the song's file name with another ending (or "song" + it) */
static char *export_name(Editor *e, const char *suffix)
{
    if (!e->path) return g_strconcat("song", suffix, NULL);
    char *base = g_path_get_basename(e->path);
    char *dot = strrchr(base, '.');
    if (dot) *dot = 0;
    char *name = g_strconcat(base, suffix, NULL);
    g_free(base);
    return name;
}

static void export_dialog(Editor *e, const char *title, const char *suffix, GAsyncReadyCallback done)
{
    char *name = export_name(e, suffix);
    char *dir = e->path ? g_path_get_dirname(e->path) : NULL;
    GtkFileDialog *fd = file_dialog_new(title, dir);
    gtk_file_dialog_set_initial_name(fd, name);
    gtk_file_dialog_save(fd, GTK_WINDOW(e->window), NULL, done, e);
    g_object_unref(fd);
    g_free(dir);
    g_free(name);
}

void ed_export_wav(Editor *e) { export_dialog(e, "Export the song as a WAV", ".wav", chosen); }

/* Export SNDH for Demos (mymgtk's own, sndhflag.h, formats.md 6.6): the SNDH Disk Op. saves (with its Time box),
 * not ICE-packed (demo tools read the header), plus a FLAG tag saying which MFP timers, STe DMA sound and LMC1992
 * the song uses. It's an export: the song's file and its unsaved state stay as they were. */
extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

static void demo_chosen(GObject *src, GAsyncResult *res, gpointer data)
{
    Editor *e = data;
    GFile *file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!file) return;
    file_dialog_used(file);
    char *path = g_file_get_path(file);
    g_object_unref(file);
    char *name = g_path_get_basename(path);
    char flags[MYM_SNDH_FLAGS_MAX];
    mym_sndh_flags(e->song, flags);
    Buf b = {0};
    const char *err = mym_save_sndh_demo(e->song, replay_sndh167, replay_sndh167_len, TRUE,
                                         e->timed ? (unsigned)e->play_seconds : 0, &b);
    if (err) ed_status(e, "Couldn't export %s: %s", name, err);
    else if (!mym_write_file(path, &b)) ed_status(e, "Couldn't write %s", name);
    else ed_status(e, "Exported %s for demos: FLAG~%s", name, flags);
    buf_free(&b);
    g_free(name);
    g_free(path);
}

void ed_export_sndh_demo(Editor *e)
{
    export_dialog(e, "Export the song as an SNDH for demos (with a FLAG tag)", "_demo.snd", demo_chosen);
}
