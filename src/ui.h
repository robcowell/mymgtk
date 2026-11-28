/* The editor's state and the parts of the window, laid out as maxYMiser's screen is: the panel area (About,
 * Help, Normal, Config, Zap/Pack, Transps., Adv.Edit, Disk Op., S.E.Ext.) and the button grid at the top left,
 * the instrument selector and editor down the right, the channels at the bottom left. Only ui files use GTK. */
#ifndef MYM_UI_H
#define MYM_UI_H

#include <adwaita.h>
#include <gtk/gtk.h>

#include "format.h"
#include "model.h"

/* cursor columns of a YM track and of the DMA track */
enum { YC_NOTE, YC_INST1, YC_INST2, YC_VOL, YC_FX1, YC_FX1V1, YC_FX1V2, YC_FX2, YC_FX2V1, YC_FX2V2, YC_COUNT };
enum { DC_NOTE1, DC_SMP1, DC_VOL1, DC_NOTE2, DC_SMP2, DC_VOL2, DC_COUNT };

typedef struct Editor {
    MymSong *song;
    char *path;                     /* the file it came from (or NULL) */
    gboolean dirty;
    gboolean edit;                  /* record: keys write notes */
    int track, col, row;            /* the pattern cursor */
    int blk_mask, blk_first, blk_last;      /* the block (keys.md 4.4): tracks A B C DMA1 DMA2 as bits 0-4, rows */
    gboolean marking;                       /* Alt held since the block was started */
    int song_first, song_count;             /* the song editor's marked positions */
    int songpos;                    /* the song editor's cursor */
    int songtrack;
    gboolean ice, timed;            /* Disk Op.'s ICE and Time boxes */
    char year[5];                   /* Config's Year: written into saved SNDHs (as maxYMiser, not the file's) */
    MymCnf cnf;                     /* the configuration (~/.config/mymgtk/MYM.CNF, maxYMiser's own format) */
    GPtrArray *undo, *redo;         /* MymSong snapshots */
    /* widgets */
    AdwApplicationWindow *window;
    GtkWidget *pattern, *songgrid, *status, *panels, *diskstatus;
    GtkWidget *add, *editvol, *length, *repeat, *speed, *tc, *bpm, *zync;
    GtkWidget *mutes[MYM_TRACKS];
    GtkWidget *rec_song, *rec_pattern;
    GtkWidget *info;                /* the line under the channels: the field under the cursor, in words */
    /* playback (M3) */
    gboolean sound;                 /* the audio output is open */
    gboolean stale;                 /* the song changed since it went into the player */
    gboolean playing;
    int play_pos, play_row;         /* where the replayer is */
    int play_seconds;               /* the play clock (Normal's Time; Disk Op.'s Time saves it) */
    GtkWidget *time;
} Editor;

int track_columns(int track);
int column_x(int track, int col);   /* in characters, within the track */
int column_w(int track, int col);
int track_chars(int track);
int ed_shown_tracks(Editor *e);     /* 3, or 4 when STe DMA is on */

/* editing */
void ed_checkpoint(Editor *e);      /* before a change: an undo step */
void ed_changed(Editor *e);         /* after one: redraw everything, mark dirty */
void ed_undo(Editor *e);
void ed_redo(Editor *e);
void ed_status(Editor *e, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
void ed_set_songpos(Editor *e, int pos);
void ed_select_instrument(Editor *e, int n);
void ed_refresh_controls(Editor *e);
int ed_current_pattern(Editor *e, int track);
void ed_set_edit(Editor *e, gboolean on);
void ed_load(Editor *e, const char *path);
void ed_new_song(Editor *e, MymSong *s, const char *path);
char *ed_cnf_path(void);
gboolean ed_save_cnf(Editor *e);
void ed_reapply_cnf(Editor *e);    /* (Zap: the configuration over the cleared song, if Reload is ticked) */

GtkWidget *pattern_view_new(Editor *e);
void pattern_view_redraw(Editor *e);
void pattern_view_new_patterns(Editor *e, gboolean all);   /* Shift+N / Ctrl+N */
void pattern_view_zoom(Editor *e, int step);
void pattern_view_describe(Editor *e);     /* the info line, again */   /* the text size: +1, -1, 0 = the default */
GtkWidget *song_view_new(Editor *e);
void song_view_redraw(Editor *e);
GtkWidget *inst_column_new(Editor *e);      /* the instrument selector and editor (the right of the screen) */
void inst_panel_refresh(Editor *e);
void inst_panel_summary_refresh(Editor *e);    /* the "Plays:" line, after any edit */
GtkWidget *inst_selector_new(Editor *e);    /* (its top: names and banks) */
int inst_panel_sample(void);                /* the DIGIDRUMS sample slot (0..7) */
void inst_panel_set_sample(int i);
void inst_panel_focus_seq(void);            /* the sequence editor takes the keys */
void inst_panel_focus_field(char which);    /* 'L' length, 'P' repeat, 'U' sequence number, 'V' volume seq. */
void ed_refresh_panels(Editor *e);
/* playback: the replayer in the emulated ST (engine/player.h) */
void ed_play(Editor *e, gboolean from_top, gboolean pattern);
void ed_stop(Editor *e);
void ed_jam(Editor *e, int note, int track, gboolean second, int inst);   /* a note as you type it */
void ed_jam_release(Editor *e, int track, gboolean second);
void ed_export_wav(Editor *e);
void ed_export_sndh_demo(Editor *e);    /* an SNDH with a FLAG tag (export.c, sndhflag.h) */
/* MIDI (midiui.c: the ports; mididev.c: maxYMiser's behaviour) */
GtkWidget *midi_button_new(Editor *e);
void midi_start(Editor *e);
void ed_midi_in(Editor *e, const uint8_t *msg, int n);      /* export.c: the song once through, as a WAV */              /* its key let go */
void ed_play_at(Editor *e, gboolean from_top, gboolean pattern, int row);
void seq_panel_refresh(Editor *e);
GtkWidget *panels_new(Editor *e);           /* the panel area, a tab for each panel */
GtkWidget *transport_new(Editor *e);        /* play song / pattern, stop, record (the header bar) */
void panels_show(Editor *e, const char *name);
void panels_disk(Editor *e, gboolean save);   /* Ctrl+F / Ctrl+S: load or save an SNDH */

#endif
