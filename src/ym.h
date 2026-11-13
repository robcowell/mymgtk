/* ymonkey: a beginner's YM composer on mymgtk's engine (docs/ymonkey.md). It keeps no copy of the song: the
 * window draws and edits the MymSong itself, through arrange.h (the song list as lanes of clips), roll.h
 * (patterns as notes) and recipe.h (instruments from presets), so every song it saves is an ordinary
 * maxYMiser SNDH. The only files with GTK are ym*.c. */
#ifndef YM_H
#define YM_H

#include <adwaita.h>
#include <gtk/gtk.h>

#include "arrange.h"
#include "model.h"
#include "roll.h"

#define YM_APPID "io.github.robcowell.ymonkey"
#define YM_LANES 4                         /* A, B, C and the STe drums */

/* ymui.c: the window, files, undo, playback */
extern GtkWindow *ym_window;
extern MymSong *ym_song;
void ym_toast(const char *fmt, ...) G_GNUC_PRINTF(1, 2);
void ym_status(const char *fmt, ...) G_GNUC_PRINTF(1, 2);
void ym_begin(void);                       /* before an edit: an undo step */
void ym_edited(void);                      /* after one: into the player, redraw, title */
void ym_cancel(void);                      /* an edit begun that didn't happen: drop its undo step */
void ym_song_replaced(MymSong *s, const char *path);   /* a new or loaded song (takes s) */
void ym_open_path(const char *path);
bool ym_ste(void);                          /* the song has the STe drum lane (DMA mode 1) */
int ym_lanes(void);                         /* 3 or 4 */
const char *ym_lane_name(int t);
bool ym_sound(void);                        /* sound output is open */
void ym_play_from(int pos);                 /* -1: from the top */
void ym_play_position(int pos);             /* loop one position's clips, every lane (-1: the selected one) */
void ym_stop(void);
bool ym_playing(void);
void ym_jam(int note, int inst, int track); /* a note while you play: on a track */
void ym_jam_off(int track);
void ym_refresh_all(void);
char *ym_examples_dir(void);
char *ym_mymgtk_command(void);              /* how to run mymgtk, or NULL */

/* ymarrange.c: the lanes */
GtkWidget *arrange_view_new(void);
void arrange_view_refresh(void);            /* after any change of the song */
void arrange_view_tick(int pos, int row, bool playing);
void arrange_select(int track, int pos);
bool arrange_selection(int *track, int *pos);
void arrange_tempo_refresh(void);
extern const double ym_palette[8][3];

/* ymroll.c: the piano roll of the selected clip */
GtkWidget *roll_view_new(void);
void roll_view_show(int track, int pos);    /* track -1: nothing */
void roll_view_refresh(void);
void roll_view_tick(int pos, int row, bool playing);
void roll_view_instruments_changed(void);
void roll_view_set_instrument(int inst);
int roll_view_instrument(void);
void roll_view_release_all(void);
void roll_view_midi_note(int note, int velocity);   /* MIDI note on (velocity 0: off), MIDI note numbers */

/* ymsound.c: the instruments sidebar */
GtkWidget *sound_view_new(void);
void sound_view_refresh(void);
void sound_view_select(int inst);
/* the shared parts of the chip more than one voice uses (for the status bar): a sentence, or NULL */
const char *sound_view_warnings(void);

/* ymstart.c: the welcome screen, the starter song, Learn the YM */
void start_welcome(void);
void start_with_a_beat(void);
void start_learn(void);
MymSong *start_empty_song(void);

/* ymexport.c */
void export_audio(void);
void export_sndh(void);
void export_mys_myv(void);

#endif
