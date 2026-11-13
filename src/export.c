/* Export WAV (mymgtk's own; maxYMiser has none): the song once through, to where it loops, rendered by the
 * emulated ST as it plays it, into a 16-bit stereo WAV at the output's rate. The machine is the one playback
 * uses, so playback stops and the sound output pauses while it renders (about 90 times faster than real time). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "engine/player.h"
#include "ui.h"
#include "widgets.h"

#define CHUNK 4800                  /* frames between position checks */
#define MAX_SECONDS (15 * 60)

typedef struct {
    Editor *e;
    FILE *f;
    char *name;
    uint32_t rate, frames;
    int last_pos, last_row;
} Export;

static void le32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void le16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

static void header(FILE *f, uint32_t rate, uint32_t frames)
{
    rewind(f);
    fwrite("RIFF", 1, 4, f); le32(f, 36 + frames * 4); fwrite("WAVEfmt ", 1, 8, f);
    le32(f, 16); le16(f, 1); le16(f, 2); le32(f, rate); le32(f, rate * 4); le16(f, 4); le16(f, 16);
    fwrite("data", 1, 4, f); le32(f, frames * 4);
}

static void finish(Export *x, const char *err)
{
    header(x->f, x->rate, x->frames);
    gboolean ok = !ferror(x->f);
    fclose(x->f);
    player_stop();
    x->e->playing = FALSE;
    audio_pause(FALSE);
    if (err) ed_status(x->e, "Export stopped: %s", err);
    else if (!ok) ed_status(x->e, "Couldn't write %s", x->name);
    else ed_status(x->e, "Exported %s: %u:%02u", x->name, x->frames / x->rate / 60, x->frames / x->rate % 60);
    g_free(x->name);
    g_free(x);
}

static gboolean step(gpointer data)
{
    Export *x = data;
    static float buf[2 * CHUNK];
    for (int k = 0; k < 40; k++) {              /* (4 seconds a turn, then the window gets a look in) */
        player_render(buf, CHUNK);
        for (int i = 0; i < 2 * CHUNK; i++) {
            float v = buf[i] > 1 ? 1 : buf[i] < -1 ? -1 : buf[i];
            le16(x->f, (uint16_t)(int16_t)lrintf(v * 32767));
        }
        x->frames += CHUNK;
        int pos, row;
        if (!player_position(&pos, &row)) {
            const char *err = player_error();
            finish(x, err[0] ? err : NULL);
            return G_SOURCE_REMOVE;
        }
        /* once through: until the song goes back (to its repeat), or a one-position song starts over */
        if (pos < x->last_pos || (pos == x->last_pos && row < x->last_row) || x->frames >= MAX_SECONDS * x->rate) {
            finish(x, NULL);
            return G_SOURCE_REMOVE;
        }
        x->last_pos = pos;
        x->last_row = row;
    }
    ed_status(x->e, "Exporting %s: %u:%02u", x->name, x->frames / x->rate / 60, x->frames / x->rate % 60);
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
    FILE *f = fopen(path, "wb");
    if (!f) {
        ed_status(e, "Couldn't create %s", path);
        g_free(path);
        return;
    }
    ed_stop(e);
    audio_pause(TRUE);
    if (!player_loaded())
        player_open(48000);
    const char *err = player_play(e->song, 0, false);
    if (err) {
        fclose(f);
        audio_pause(FALSE);
        ed_status(e, "The replayer couldn't take the song: %s", err);
        g_free(path);
        return;
    }
    e->stale = FALSE;
    Export *x = g_new0(Export, 1);
    x->e = e;
    x->f = f;
    x->name = g_path_get_basename(path);
    x->rate = player_rate();
    header(f, x->rate, 0);
    g_free(path);
    g_idle_add(step, x);
}

void ed_export_wav(Editor *e)
{
    char *name;
    if (e->path) {
        char *base = g_path_get_basename(e->path);
        char *dot = strrchr(base, '.');
        if (dot) *dot = 0;
        name = g_strdup_printf("%s.wav", base);
        g_free(base);
    } else
        name = g_strdup("song.wav");
    char *dir = e->path ? g_path_get_dirname(e->path) : NULL;
    GtkFileDialog *fd = file_dialog_new("Export the song as a WAV", dir);
    gtk_file_dialog_set_initial_name(fd, name);
    gtk_file_dialog_save(fd, GTK_WINDOW(e->window), NULL, chosen, e);
    g_object_unref(fd);
    g_free(dir);
    g_free(name);
}
