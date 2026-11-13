/* The top left of maxYMiser's screen: the panel area and, beside it, the button grid that picks the panel
 * (About, Help, Normal, Config, Zap/Pack, Transps., Adv.Edit | Play Sng, Play Ptn, Stop, Rec. Sng, Rec. Ptn,
 * Disk Op., S.E.Ext.), as maxYMiser lays them out (manual 8). */
#include <stdlib.h>
#include <string.h>

#include "edit.h"
#include "engine/player.h"
#include "format.h"
#include "ice.h"
#include "ui.h"
#include "widgets.h"

extern const unsigned char replay_sndh167[];
extern const unsigned int replay_sndh167_len;

static Editor *E;
static gboolean filling;

static GtkWidget *section_title(const char *t)
{
    GtkWidget *l = gtk_label_new(t);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_add_css_class(l, "heading");
    return l;
}

static GtkWidget *vbox(int sp) { return gtk_box_new(GTK_ORIENTATION_VERTICAL, sp); }
static GtkWidget *hbox(int sp) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, sp); }

/* ---------------------------------------------------------------- About */
static GtkWidget *title_entry, *artist_entry;

static void tag_changed(GtkEditable *ed, gpointer data)
{
    if (filling) return;
    char *dst = data == (gpointer)1 ? E->song->title : E->song->artist;
    const char *t = gtk_editable_get_text(ed);
    ed_checkpoint(E);
    g_strlcpy(dst, t, 27);
    ed_changed(E);
}

static GtkWidget *about_panel(void)
{
    GtkWidget *b = vbox(4);
    GtkWidget *t = gtk_label_new("mymgtk");
    gtk_widget_add_css_class(t, "title-2");
    gtk_label_set_xalign(GTK_LABEL(t), 0);
    gtk_box_append(GTK_BOX(b), t);
    gtk_box_append(GTK_BOX(b), small_label("An editor for maxYMiser FM v1.67 music"));
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 12);
    static const char *C[][2] = {{"maxYMiser: code, design", "gwEm"}, {"Design", "Dma-Sc"}, {"Graphics", "STSurvivor"}};
    for (int i = 0; i < 3; i++) {
        gtk_grid_attach(GTK_GRID(g), small_label(C[i][0]), 0, i, 1, 1);
        gtk_grid_attach(GTK_GRID(g), small_label(C[i][1]), 1, i, 1, 1);
    }
    gtk_box_append(GTK_BOX(b), g);
    title_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(title_entry), "Title");
    gtk_entry_set_max_length(GTK_ENTRY(title_entry), 26);
    g_signal_connect(title_entry, "changed", G_CALLBACK(tag_changed), (gpointer)1);
    artist_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(artist_entry), "Artist");
    gtk_entry_set_max_length(GTK_ENTRY(artist_entry), 26);
    g_signal_connect(artist_entry, "changed", G_CALLBACK(tag_changed), (gpointer)2);
    gtk_widget_set_margin_top(title_entry, 8);
    gtk_box_append(GTK_BOX(b), small_label("Title"));
    gtk_box_append(GTK_BOX(b), title_entry);
    gtk_box_append(GTK_BOX(b), small_label("Artist"));
    gtk_box_append(GTK_BOX(b), artist_entry);
    return b;
}

/* ---------------------------------------------------------------- Help (in our words) */
static const char *HELP_KEYS =
    "CURSOR (rows and columns wrap)\n"
    "Arrows         move              Tab / Shift+Tab  next / previous track\n"
    "PgUp / PgDn    16 rows (Help / Undo on the ST)    Home  row 0\n"
    "Alt+Q W E R T  to track A, B, C, DMA 1, DMA 2\n\n"
    "EDITING (record on: Space, Rec. Ptn or Right Shift)\n"
    "Z..M, Q..P     notes (two octaves)   F1-F8 octave   F9 drum entry (C-4, the key picks the instrument)\n"
    "hex digits     instrument, volume, effect value: the cursor goes down by Add after each digit\n"
    "`  / Shift+`   Add + 1 / - 1         Caps Lock  note off\n"
    "Delete         note and instrument (on the volume: the volume)\n"
    "Shift / Ctrl / Alt + Delete   the row / volume and effects / the effect under the cursor\n"
    "Insert, Shift+Return   insert a row (Ctrl: on every track)   BackSpace  delete the row above (Ctrl: all)\n\n"
    "BLOCKS AND CLIPBOARD (paste mode and column mask: Adv.Edit)\n"
    "Alt+Down / Up  mark rows from the cursor   Alt+Right / Left  add / drop a track\n"
    "F3 cut  F4 copy  F5 paste:  Shift  the track   Ctrl  the pattern   Alt  the block\n"
    "F1 / F2 a semitone down / up, all notes;  F7 / F8 the current instrument's:\n"
    "               Shift  the track   Ctrl  all tracks   Alt  the block\n\n"
    "PLAYING\n"
    "Return  the song (Ctrl: from the top)   # (UK; \\ on US)  the patterns (Shift: from the row)\n"
    "Right Shift    record and play the patterns   Space  stop (stopped: record on / off)\n"
    "Ctrl+Left/Right   song position   Shift+Left/Right  the track's pattern\n"
    "F10 / Shift+F10   jam mode: in jam, those take effect when the pattern ends\n"
    "Shift+Q W E R T   mute a track   Shift+S  scroll   Shift+N / Ctrl+N  unused pattern(s)\n\n"
    "INSTRUMENTS (keypad)\n"
    "1-8  in the bank   / *  bank 3 / 4 (Ctrl: 1 / 2)   Enter  next bank   0  none   + -  next / previous\n"
    ".  clear the instrument (DMA track: its sample)   Ctrl/Shift+Up/Down  previous / next\n\n"
    "PANELS (Ctrl+)\n"
    "A Adv.Edit  B About  C Config  D Disk Op.  E S.E.Ext.  H Help  T Transps.  X Normal\n"
    "F load an SNDH  S save one  O song editor  Q sequence editor  N four unused patterns\n"
    "L / P  the sequence's length / repeat   U  the sequence number   V  the instrument's volume sequence\n"
    "Ctrl+Z / Ctrl+Y   undo / redo (mymgtk's; maxYMiser's Ctrl+Z is Zap/Pack)\n"
    "Ctrl+= / Ctrl+- / Ctrl+0   the channels' text bigger / smaller / as it was (or Ctrl+scroll)\n\n"
    "SONG EDITOR (Normal)\n"
    "hex digits     pattern number    N  the first unused pattern   Shift+arrows  the pattern +/- 1\n"
    "F3 F4 F5       cut, copy, paste an entry   Alt+Down/Up  mark positions   Alt+F3 F4 F5  cut, copy, paste them\n"
    "BackSpace      empty pattern     Caps Lock  note-off pattern   Space  jam loop\n"
    "Insert / Delete   a song position   Return / Esc  back to the pattern\n\n"
    "SEQUENCE EDITOR\n"
    "Up / Down      step (wraps to the repeat)   Left / Right  digit   Shift+arrows  the digit +/- 1\n"
    "F3 F4 F5       cut, copy, paste a step      Insert / Delete  a step   Return / Esc  back\n"
    "N (in a sequence number)   the first unused sequence";

static const char *HELP_FX =
    "1 porta flags      2 arpeggio flags   3 vibrato flags\n"
    "4 transpose flags  5 fix freq flags   6 fix detune flags\n"
    "   (flags: 4 square, 2 buzzer, 1 timer)\n"
    "7 PWM slide ($80 resets)   8 PWM sequence   9 pulse width\n"
    "A arpeggio seq   B pattern break   C start sync on/off\n"
    "D detune coarse  E detune fine     F fixed freq seq\n"
    "G digi sample    H pitch slide     I timer seq\n"
    "L volume seq     M mixer seq       N noise seq\n"
    "O noise transpose   P portamento   Q sequence speed\n"
    "R digi rate      S song speed      T transpose\n"
    "U STe microwire: 00-0C bass, 10-1C treble, 80-A0 volume, C0-E0 pan\n"
    "V vibrato seq    W buzzer waveform\n"
    "X extra 2/3-step arpeggio (xy: +x, +y semitones; y=F: 2 steps)\n"
    "Y timer allocation (7 all, 4 A, 2 B, 1 D)   Z demo sync code";
static const char *HELP_YM =
    "MIXER SEQUENCE $NSBT\n"
    "N noise on (1)   S square on (1)\n"
    "B buzzer: 0 off, 1 the instrument's wave, else this waveform\n"
    "T timer effect: 1 sync square, 5 SID, 9 pulse width, B sync buzzer,\n"
    "  C sync-buzzer FM, D digidrum, E buzzer FM, F square FM\n\n"
    "BUZZER WAVES  0-3 \\___  4-7 /|__  8 \\|\\|  A \\/\\/  C /|/|  E /\\/\\\n\n"
    "PERIODS  f(square) = 125000 / period   f(buzzer) = 7812.5 / period\n"
    "C-1 $EEE  D-1 $D4D  E-1 $BDA  F-1 $B2F  G-1 $9F7  A-1 $8E1  B-1 $7E9";
static const char *HELP_DMA =
    "STE DMA TRACK: two channels of note, sample (1-8), volume.\n"
    "Middle C plays a sample at 8287 Hz; an octave up doubles it.\n"
    "Config sets the mode: one or two resampled channels, one channel at the\n"
    "STe's own rates, or MIDI note out.";
static const char *HELP_MIDI =
    "Each YM track and DMA channel has a MIDI channel and instrument (Config).\n"
    "Controllers (when on): 16-20 mutes, 21 speed, 22 song position, 23 jam,\n"
    "28-31 noise transpose, 32-37 transpose, 38-43 volume, 44-47 next patterns;\n"
    "60-67 an instrument's sequences, 109-117 its parameters.";

static GtkWidget *help_text;

static void help_page(GtkToggleButton *b, gpointer text)
{
    if (gtk_toggle_button_get_active(b))
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(help_text)), text, -1);
}

static GtkWidget *help_panel(void)
{
    GtkWidget *b = hbox(6);
    GtkWidget *tabs = vbox(2);
    static const char *L[] = {"KEYS", "FX", "YM", "DMA", "MIDI"};
    const char *T[] = {HELP_KEYS, HELP_FX, HELP_YM, HELP_DMA, HELP_MIDI};
    GtkWidget *first = NULL;
    help_text = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(help_text), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(help_text), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(help_text), GTK_WRAP_NONE);   /* (columns kept: it scrolls sideways) */
    for (int i = 0; i < 5; i++) {
        GtkWidget *t = gtk_toggle_button_new_with_label(L[i]);
        if (first)
            gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(t), GTK_TOGGLE_BUTTON(first));
        else
            first = t;
        g_signal_connect(t, "toggled", G_CALLBACK(help_page), (gpointer)T[i]);
        gtk_box_append(GTK_BOX(tabs), t);
    }
    gtk_box_append(GTK_BOX(b), tabs);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), help_text);
    gtk_widget_set_hexpand(sw, TRUE);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_box_append(GTK_BOX(b), sw);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(first), TRUE);
    return b;
}

/* ---------------------------------------------------------------- Normal (the song editor) */
static GtkWidget *modebtn;

static void song_field(GtkWidget *w, int v, gpointer data)
{
    (void)w;
    if (filling) return;
    int what = GPOINTER_TO_INT(data);
    MymSong *s = E->song;
    if (what == ST_ADD || what == ST_EDITVOL) {             /* editor settings, not song data */
        s->state[what] = what == ST_EDITVOL ? (uint8_t)(v < 0 ? 0 : v == 0 ? MYM_VOL_ZERO : v) : (uint8_t)v;
        return;
    }
    ed_checkpoint(E);
    if (what == 0x100) s->length = (uint8_t)v;
    else if (what == 0x101) s->repeat = (uint8_t)v;
    else s->state[what] = (uint8_t)v;
    ed_changed(E);
}

static void song_step(GtkButton *b, gpointer d) { (void)b; ed_set_songpos(E, E->songpos + GPOINTER_TO_INT(d)); }

static void mute_toggled(GtkToggleButton *b, gpointer d)
{
    if (filling) return;
    int t = GPOINTER_TO_INT(d);
    MymSong *s = E->song;
    if (gtk_toggle_button_get_active(b)) s->state[ST_MUTES] |= (uint8_t)(1 << t);
    else s->state[ST_MUTES] &= (uint8_t)~(1 << t);
    if (E->sound) player_sync(s);
    pattern_view_redraw(E);
}

static void mode_clicked(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    E->song->state[ST_JAM] ^= 1;
    if (E->sound) player_sync(E->song);
    ed_refresh_controls(E);
}

static GtkWidget *normal_panel(void)
{
    GtkWidget *b = vbox(4);
    GtkWidget *top = hbox(10);
    GtkWidget *left = vbox(2);
    GtkWidget *row = hbox(4);
    GtkWidget *grid = song_view_new(E);
    GtkWidget *fr = gtk_frame_new(NULL);
    gtk_frame_set_child(GTK_FRAME(fr), grid);
    gtk_widget_set_vexpand(fr, TRUE);
    gtk_box_append(GTK_BOX(row), fr);
    GtkWidget *arrows = vbox(2);
    GtkWidget *up = gtk_button_new_from_icon_name("go-up-symbolic");
    g_signal_connect(up, "clicked", G_CALLBACK(song_step), GINT_TO_POINTER(-1));
    GtkWidget *down = gtk_button_new_from_icon_name("go-down-symbolic");
    g_signal_connect(down, "clicked", G_CALLBACK(song_step), GINT_TO_POINTER(1));
    gtk_widget_set_valign(arrows, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(arrows), up);
    gtk_box_append(GTK_BOX(arrows), down);
    gtk_box_append(GTK_BOX(row), arrows);
    gtk_widget_set_vexpand(row, TRUE);
    gtk_box_append(GTK_BOX(left), row);
    GtkWidget *lr = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(lr), 6);
    gtk_grid_attach(GTK_GRID(lr), small_label("Len"), 0, 0, 1, 1);
    E->length = hexfield_new(2, 1, 255, song_field, GINT_TO_POINTER(0x100));
    gtk_widget_set_tooltip_text(E->length, "Song length (positions)");
    gtk_grid_attach(GTK_GRID(lr), E->length, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(lr), small_label("Rep"), 0, 1, 1, 1);
    E->repeat = hexfield_new(2, 0, 255, song_field, GINT_TO_POINTER(0x101));
    gtk_widget_set_tooltip_text(E->repeat, "Where the song repeats from");
    gtk_grid_attach(GTK_GRID(lr), E->repeat, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(left), lr);
    gtk_box_append(GTK_BOX(top), left);

    GtkWidget *right = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(right), 6);
    gtk_grid_set_row_spacing(GTK_GRID(right), 3);
    gtk_grid_attach(GTK_GRID(right), small_label("Speed"), 0, 0, 1, 1);
    E->speed = hexfield_new(2, 1, 255, song_field, GINT_TO_POINTER(ST_SPEED));
    gtk_widget_set_tooltip_text(E->speed, "Replay calls per row (a 1/16th note)");
    gtk_grid_attach(GTK_GRID(right), E->speed, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("BPM"), 0, 1, 1, 1);
    E->bpm = small_label("");
    gtk_grid_attach(GTK_GRID(right), E->bpm, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Interrupt TC"), 0, 2, 1, 1);
    E->tc = hexfield_new(3, 50, 200, song_field, GINT_TO_POINTER(ST_TCHZ));
    hexfield_set_decimal(E->tc);
    gtk_widget_set_tooltip_text(E->tc, "Replay rate in Hz, made from the 200 Hz system timer");
    gtk_grid_attach(GTK_GRID(right), E->tc, 1, 2, 1, 1);
    modebtn = gtk_button_new_with_label("");
    gtk_widget_set_tooltip_text(modebtn, "Normal or jam mode (F10 / Shift+F10)");
    g_signal_connect(modebtn, "clicked", G_CALLBACK(mode_clicked), NULL);
    gtk_grid_attach(GTK_GRID(right), modebtn, 0, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Time"), 0, 4, 1, 1);
    E->time = small_label("0:00");
    gtk_widget_set_tooltip_text(E->time, "The play clock, from PLAY; Disk Op. saves it as the SNDH's length when Time is ticked");
    gtk_grid_attach(GTK_GRID(right), E->time, 1, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Zync"), 0, 5, 1, 1);
    E->zync = small_label("00");
    gtk_widget_set_tooltip_text(E->zync, "The demo sync code the Z effect last set");
    gtk_grid_attach(GTK_GRID(right), E->zync, 1, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Vol"), 0, 6, 1, 1);
    E->editvol = hexfield_new(1, -1, 15, song_field, GINT_TO_POINTER(ST_EDITVOL));
    gtk_widget_set_tooltip_text(E->editvol, "The volume written with each note (-1: none)");
    gtk_grid_attach(GTK_GRID(right), E->editvol, 1, 6, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Add"), 0, 7, 1, 1);
    E->add = hexfield_new(2, 0, 16, song_field, GINT_TO_POINTER(ST_ADD));
    gtk_widget_set_tooltip_text(E->add, "Rows to move on after each note (` and Shift+`)");
    gtk_grid_attach(GTK_GRID(right), E->add, 1, 7, 1, 1);
    gtk_box_append(GTK_BOX(top), right);
    gtk_widget_set_vexpand(top, TRUE);
    gtk_box_append(GTK_BOX(b), top);

    GtkWidget *mutes = hbox(0);
    gtk_widget_add_css_class(mutes, "linked");
    static const char *M[MYM_TRACKS] = {"Chan 1", "Chan 2", "Chan 3", "STe DMA"};
    for (int t = 0; t < MYM_TRACKS; t++) {
        E->mutes[t] = gtk_toggle_button_new_with_label(M[t]);
        gtk_widget_set_tooltip_text(E->mutes[t], "Mute (the track still plays notes you play)");
        gtk_widget_set_hexpand(E->mutes[t], TRUE);
        g_signal_connect(E->mutes[t], "toggled", G_CALLBACK(mute_toggled), GINT_TO_POINTER(t));
        gtk_box_append(GTK_BOX(mutes), E->mutes[t]);
    }
    gtk_box_append(GTK_BOX(b), mutes);
    return b;
}

/* ---------------------------------------------------------------- Config */
static GtkWidget *cfg_scroll, *cfg_timer[3], *cfg_dma, *cfg_dmavol, *cfg_year, *cfg_ctrl, *cfg_lat;
static GtkWidget *cfg_midiinst[5], *cfg_midichan[5], *cfg_clock;
static const int MIDI_INST[5] = {0x20, 0x21, 0x22, 0x23, 0x32}, MIDI_CHAN[5] = {0x28, 0x29, 0x2A, 0x2B, 0x33};

static void cfg_check(GtkCheckButton *c, gpointer d)
{
    if (filling) return;
    int what = GPOINTER_TO_INT(d);
    MymSong *s = E->song;
    gboolean on = gtk_check_button_get_active(c);
    ed_checkpoint(E);
    if (what == ST_SCROLL) s->state[ST_SCROLL] = on;
    else if (what >= 0x200) {                               /* the timers: A 4, B 2, D 1 */
        int bit = 4 >> (what - 0x200);
        s->state[ST_TIMERS] = on ? (uint8_t)(s->state[ST_TIMERS] | bit) : (uint8_t)(s->state[ST_TIMERS] & ~bit);
    } else if (what == 0x1F) {
        s->state[0x1F] = on ? (uint8_t)(s->state[0x1F] | 4) : (uint8_t)(s->state[0x1F] & ~4);
    }
    ed_changed(E);
}

static void cfg_field(GtkWidget *w, int v, gpointer d)
{
    if (filling) return;
    int at = GPOINTER_TO_INT(d);
    if (at == 0x20 || at == 0x21 || at == 0x22 || at == 0x23 || at == 0x32) {
        /* a track's MIDI instrument: 00 "--" (off), 01-20, DD (drum kit); Up/Down go ... 20 DD 00 01 ... */
        if (v == 0x21) v = 0xDD;
        else if (v == 0xDC) v = 0x20;
        else if (v == 0xDE) v = 0x00;
        else if (v > 0x20 && v != 0xDD) v = 0x20;
        hexfield_set(w, v);
    }
    ed_checkpoint(E);
    E->song->state[GPOINTER_TO_INT(d)] = (uint8_t)v;
    ed_changed(E);
}

static void cfg_dma_changed(GtkDropDown *dd, GParamSpec *ps, gpointer d)
{
    (void)ps; (void)d;
    if (filling) return;
    ed_checkpoint(E);
    E->song->state[ST_DMAMODE] = (uint8_t)gtk_drop_down_get_selected(dd);
    ed_changed(E);
    pattern_view_redraw(E);
}

static void cfg_year_changed(GtkEditable *ed, gpointer d)
{
    (void)d;
    if (filling) return;
    g_strlcpy(E->year, gtk_editable_get_text(ed), sizeof E->year);
    g_strlcpy(E->song->year, E->year, sizeof E->song->year);
}

/* the clock: internal, MIDI (clocks, start/stop/continue and song position received), Sync24 (state +1F b0, b1) */
static void cfg_clock_changed(GtkDropDown *dd, GParamSpec *ps, gpointer d)
{
    (void)ps; (void)d;
    if (filling) return;
    static const uint8_t BITS[3] = {0, 1, 3};
    ed_checkpoint(E);
    E->song->state[0x1F] = (uint8_t)((E->song->state[0x1F] & ~3) | BITS[gtk_drop_down_get_selected(dd) % 3]);
    ed_changed(E);
}

static GtkWidget *cfg_reload;

static void cnf_save(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    char *path = ed_cnf_path();
    if (ed_save_cnf(E))
        ed_status(E, "Configuration saved: %s", path);
    else
        ed_status(E, "Couldn't save the configuration (%s)", path);
    g_free(path);
}

static void cnf_reload(GtkCheckButton *c, gpointer d)
{
    (void)d;
    if (!filling)
        E->cnf.reload = gtk_check_button_get_active(c);
}

static GtkWidget *config_panel(void)
{
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    gtk_grid_set_row_spacing(GTK_GRID(g), 4);
    cfg_scroll = gtk_check_button_new_with_label("Scroll");
    gtk_widget_set_tooltip_text(cfg_scroll, "The pattern follows playback (Shift+S)");
    g_signal_connect(cfg_scroll, "toggled", G_CALLBACK(cfg_check), GINT_TO_POINTER(ST_SCROLL));
    gtk_grid_attach(GTK_GRID(g), cfg_scroll, 0, 0, 1, 1);
    GtkWidget *tb = hbox(2);
    gtk_box_append(GTK_BOX(tb), small_label("Timers"));
    static const char *TN[3] = {"A", "B", "D"};
    for (int i = 0; i < 3; i++) {
        cfg_timer[i] = gtk_check_button_new_with_label(TN[i]);
        gtk_widget_set_tooltip_text(cfg_timer[i], "MFP timer effects on this YM channel (A, B, C)");
        g_signal_connect(cfg_timer[i], "toggled", G_CALLBACK(cfg_check), GINT_TO_POINTER(0x200 + i));
        gtk_box_append(GTK_BOX(tb), cfg_timer[i]);
    }
    gtk_grid_attach(GTK_GRID(g), tb, 1, 0, 2, 1);
    gtk_grid_attach(GTK_GRID(g), small_label("STe DMA"), 0, 1, 1, 1);
    const char *modes[] = {"Off", "1 channel", "2 channels", "STe rates", "MIDI out", NULL};
    cfg_dma = gtk_drop_down_new_from_strings(modes);
    g_signal_connect(cfg_dma, "notify::selected", G_CALLBACK(cfg_dma_changed), NULL);
    gtk_grid_attach(GTK_GRID(g), cfg_dma, 1, 1, 1, 1);
    GtkWidget *vb = hbox(4);
    gtk_box_append(GTK_BOX(vb), small_label("Vol"));
    cfg_dmavol = hexfield_new(1, 0, 3, cfg_field, GINT_TO_POINTER(ST_DMAVOL));
    gtk_widget_set_tooltip_text(cfg_dmavol, "DMA volume levels kept (0-3: fewer save memory and CPU)");
    gtk_box_append(GTK_BOX(vb), cfg_dmavol);
    gtk_grid_attach(GTK_GRID(g), vb, 2, 1, 1, 1);

    GtkWidget *midi = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(midi), 4);
    gtk_grid_attach(GTK_GRID(midi), small_label("Inst"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(midi), small_label("Chan"), 0, 1, 1, 1);
    for (int i = 0; i < 5; i++) {
        cfg_midiinst[i] = hexfield_new(2, 0, 255, cfg_field, GINT_TO_POINTER(MIDI_INST[i]));
        cfg_midichan[i] = hexfield_new(1, 0, 15, cfg_field, GINT_TO_POINTER(MIDI_CHAN[i]));
        gtk_widget_set_tooltip_text(cfg_midiinst[i], i < 3 ? "The instrument MIDI notes on this channel play: 01-20, DD a drum kit (each key an instrument), 00 off"
                                                           : "The sample MIDI notes on this channel play: 01-08, DD a drum kit, 00 off");
        gtk_widget_set_tooltip_text(cfg_midichan[i], "MIDI channel (0-F: 1-16)");
        gtk_grid_attach(GTK_GRID(midi), cfg_midiinst[i], i + 1, 0, 1, 1);
        gtk_grid_attach(GTK_GRID(midi), cfg_midichan[i], i + 1, 1, 1, 1);
    }
    cfg_ctrl = gtk_check_button_new_with_label("Ctrlrs");
    gtk_widget_set_tooltip_text(cfg_ctrl, "Respond to MIDI controllers");
    g_signal_connect(cfg_ctrl, "toggled", G_CALLBACK(cfg_check), GINT_TO_POINTER(0x1F));
    gtk_grid_attach(GTK_GRID(midi), cfg_ctrl, 6, 0, 1, 1);
    GtkWidget *lb = hbox(4);
    gtk_box_append(GTK_BOX(lb), small_label("Latency"));
    cfg_lat = hexfield_new(2, 0, 255, cfg_field, GINT_TO_POINTER(0x39));
    gtk_box_append(GTK_BOX(lb), cfg_lat);
    gtk_grid_attach(GTK_GRID(midi), lb, 6, 1, 1, 1);
    const char *clocks[] = {"Internal", "MIDI clock", "Sync24", NULL};
    cfg_clock = gtk_drop_down_new_from_strings(clocks);
    gtk_widget_set_tooltip_text(cfg_clock, "What drives playback: the song's own rate, or a MIDI clock (one tick a clock; start, stop, continue, song position)");
    g_signal_connect(cfg_clock, "notify::selected", G_CALLBACK(cfg_clock_changed), NULL);
    gtk_grid_attach(GTK_GRID(midi), cfg_clock, 7, 0, 1, 2);
    gtk_grid_attach(GTK_GRID(g), panel_frame("MIDI", midi), 0, 2, 3, 1);

    GtkWidget *yb = hbox(6);
    gtk_box_append(GTK_BOX(yb), small_label("Year"));
    cfg_year = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(cfg_year), 4);
    gtk_editable_set_width_chars(GTK_EDITABLE(cfg_year), 5);
    gtk_widget_set_tooltip_text(cfg_year, "The year in saved SNDH files");
    g_signal_connect(cfg_year, "changed", G_CALLBACK(cfg_year_changed), NULL);
    gtk_box_append(GTK_BOX(yb), cfg_year);
    GtkWidget *save = flat_button("Save CNF", "Save these settings (MYM.CNF in ~/.config/mymgtk: maxYMiser's own "
                                  "format), used each time mymgtk starts", G_CALLBACK(cnf_save), NULL);
    gtk_box_append(GTK_BOX(yb), save);
    cfg_reload = gtk_check_button_new_with_label("Reload");
    gtk_widget_set_tooltip_text(cfg_reload, "Put these settings back after loading a song (instead of the song's own)");
    g_signal_connect(cfg_reload, "toggled", G_CALLBACK(cnf_reload), NULL);
    gtk_box_append(GTK_BOX(yb), cfg_reload);
    gtk_grid_attach(GTK_GRID(g), yb, 0, 3, 3, 1);
    return g;
}

/* ---------------------------------------------------------------- Zap/Pack */
static GtkWidget *last_seq, *last_patt;

static void zap_done(GObject *src, GAsyncResult *res, gpointer d)
{
    const char *r = adw_alert_dialog_choose_finish(ADW_ALERT_DIALOG(src), res);
    if (g_strcmp0(r, "zap"))
        return;
    int what = GPOINTER_TO_INT(d);
    ed_checkpoint(E);
    mym_zap(E->song, what != 2, what != 1);
    if (what != 2)
        ed_reapply_cnf(E);
    ed_set_songpos(E, 0);
    ed_changed(E);
    inst_panel_refresh(E);
    ed_status(E, what == 0 ? "Song and instruments cleared (Undo brings them back)" :
              what == 1 ? "Song cleared (Undo brings it back)" : "Instruments cleared (Undo brings them back)");
}

static void zap(GtkButton *b, gpointer d)
{
    (void)b;
    static const char *W[] = {"Clear the song and the instruments?", "Clear the song?", "Clear the instruments?"};
    AdwDialog *dlg = adw_alert_dialog_new(W[GPOINTER_TO_INT(d)], "Undo can bring them back.");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel", "zap", "Zap", NULL);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "zap", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_choose(ADW_ALERT_DIALOG(dlg), GTK_WIDGET(E->window), NULL, zap_done, d);
}

static void zap_update(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    char t[16];
    g_snprintf(t, sizeof t, "%02X", mym_used_sequences(E->song) - 1);
    gtk_label_set_text(GTK_LABEL(last_seq), t);
    bool used[256];
    mym_patterns_used(E->song, used);
    int last = -1;
    for (int p = 0; p < MYM_REAL_PATTERNS; p++) if (used[p]) last = p;
    if (last >= 0) g_snprintf(t, sizeof t, "%02X", last);
    else g_strlcpy(t, "--", sizeof t);
    gtk_label_set_text(GTK_LABEL(last_patt), t);
}

/* Squish (docs/re/squish-seqgen.md 1.2): 0 both (patterns first), 1 patterns, 2 sequences */
static void squish(GtkButton *b, gpointer d)
{
    (void)b;
    int what = GPOINTER_TO_INT(d);
    ed_checkpoint(E);
    if (what != 2) mym_squish_patterns(E->song);
    if (what != 1) mym_squish_sequences(E->song);
    if (what != 2) ed_set_songpos(E, E->song->state[ST_SONGPOS]);
    ed_changed(E);
    inst_panel_refresh(E);
    zap_update(NULL, NULL);
    ed_status(E, "Squished: duplicates merged and the gaps closed (Undo brings them back)");
}

static GtkWidget *zap_panel(void)
{
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 6);
    gtk_grid_set_row_spacing(GTK_GRID(g), 6);
    static const char *H1[3] = {"All", "Song", "Instr"}, *H2[3] = {"All", "Patts", "Seqs"};
    for (int i = 0; i < 3; i++) {
        GtkWidget *l = small_label(H1[i]);
        gtk_label_set_xalign(GTK_LABEL(l), 0.5);
        gtk_grid_attach(GTK_GRID(g), l, i + 1, 0, 1, 1);
    }
    gtk_grid_attach(GTK_GRID(g), small_label("Devastate"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g), small_label("Squish"), 0, 2, 1, 1);
    for (int i = 0; i < 3; i++) {
        gtk_grid_attach(GTK_GRID(g), flat_button("ZAP", "Clear (asks first)", G_CALLBACK(zap), GINT_TO_POINTER(i)), i + 1, 1, 1, 1);
        static const char *TIP[3] = {"Squish the patterns, then the sequences",
                                     "Merge identical patterns, make empty and note-off ones presets, close the gaps (renumbers them)",
                                     "Merge identical sequences and close the gaps (renumbers them)"};
        gtk_grid_attach(GTK_GRID(g), flat_button("PACK", TIP[i], G_CALLBACK(squish), GINT_TO_POINTER(i)), i + 1, 2, 1, 1);
        GtkWidget *l = small_label(H2[i]);
        gtk_label_set_xalign(GTK_LABEL(l), 0.5);
        gtk_grid_attach(GTK_GRID(g), l, i + 1, 3, 1, 1);
    }
    gtk_grid_attach(GTK_GRID(g), flat_button("Update", "Show the last sequence and pattern in use", G_CALLBACK(zap_update), NULL), 0, 4, 1, 2);
    last_seq = small_label("--");
    last_patt = small_label("--");
    gtk_grid_attach(GTK_GRID(g), last_seq, 1, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(g), small_label("Last sequence"), 2, 4, 2, 1);
    gtk_grid_attach(GTK_GRID(g), last_patt, 1, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(g), small_label("Last pattern"), 2, 5, 2, 1);
    return g;
}

/* ---------------------------------------------------------------- Transps. */
/* Transps. (maxYMiser's sub_22d6a, as the F-keys): semitones and octaves on the cursor's track, all tracks'
 * patterns, the song or the block; Current: notes played with the current instrument (by the last number seen) */
static void transpose_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    int code = GPOINTER_TO_INT(d);           /* scope*100 + all*10 + op */
    int scope = code / 100, all = code / 10 % 10, op = code % 10;
    MymSong *s = E->song;
    int t5 = E->track < 3 ? E->track : E->col >= DC_NOTE2 ? 4 : 3;
    if (scope == SCOPE_BLOCK && !E->blk_mask) {
        ed_status(E, "Mark a block first (Alt+Down in the pattern)");
        return;
    }
    ed_checkpoint(E);
    int n;
    if (op < 4) {
        static const int AMOUNT[4] = {1, -1, 12, -12};
        int keep = all ? 0x1F : E->track == 3 ? 0x18 : 0x07;
        int inst_ym = s->state[ST_CURINST], inst_dma = inst_panel_sample() + 1;
        if (scope == SCOPE_SONG)
            n = mym_transpose_song(s, keep, inst_ym, inst_dma, all, AMOUNT[op]);
        else {
            int mask = scope == SCOPE_TRACK ? 1 << t5 : scope == SCOPE_PATTERN ? 0x1F : E->blk_mask;
            int first = scope == SCOPE_BLOCK ? E->blk_first : 0, last = scope == SCOPE_BLOCK ? E->blk_last : MYM_ROWS - 1;
            n = mym_transpose_tracks(s, s->state + ST_CURPATT, mask & keep, first, last, inst_ym, inst_dma, all, AMOUNT[op]);
        }
    } else {
        MymRange r = {(MymScope)scope, E->track, ed_current_pattern(E, E->track), E->blk_first, E->blk_last,
                      all ? 0 : s->state[ST_CURINST]};
        n = mym_volume(s, &r, op == 4 ? 1 : -1);
    }
    if (!n)
        g_ptr_array_remove_index(E->undo, E->undo->len - 1);
    else
        ed_changed(E);
    ed_status(E, "%d note%s changed", n, n == 1 ? "" : "s");
}

static GtkWidget *transps_panel(void)
{
    GtkWidget *b = vbox(6);
    static const char *ROWS[4] = {"Trak", "Patt", "Song", "Blok"};
    static const char *OPS[6] = {"Up", "Dow", "12U", "12D", "Up", "Dow"};
    static const char *TIPS[6] = {"A semitone up", "A semitone down", "An octave up", "An octave down",
                                  "Louder (one volume step)", "Quieter"};
    for (int all = 0; all < 2; all++) {
        GtkWidget *g = gtk_grid_new();
        gtk_grid_set_column_spacing(GTK_GRID(g), 2);
        gtk_grid_set_row_spacing(GTK_GRID(g), 2);
        gtk_grid_attach(GTK_GRID(g), small_label(all ? "All" : "Current"), 0, 0, 1, 1);
        for (int o = 0; o < 6; o++) {
            GtkWidget *l = small_label(o < 4 ? OPS[o] : o == 4 ? "Vol Up" : "Vol Dow");
            gtk_label_set_xalign(GTK_LABEL(l), 0.5);
            gtk_grid_attach(GTK_GRID(g), l, o + 1, 0, 1, 1);
        }
        for (int r = 0; r < 4; r++) {
            gtk_grid_attach(GTK_GRID(g), small_label(ROWS[r]), 0, r + 1, 1, 1);
            for (int o = 0; o < 6; o++) {
                GtkWidget *bt = gtk_button_new();
                gtk_widget_set_size_request(bt, 34, 18);
                gtk_widget_set_tooltip_text(bt, TIPS[o]);
                g_signal_connect(bt, "clicked", G_CALLBACK(transpose_clicked), GINT_TO_POINTER(r * 100 + all * 10 + o));
                gtk_grid_attach(GTK_GRID(g), bt, o + 1, r + 1, 1, 1);
            }
        }
        gtk_box_append(GTK_BOX(b), g);
    }
    return b;
}

/* ---------------------------------------------------------------- Adv.Edit */
static GtkWidget *remap_inst, *remap_dest, *paste[3], *mask[7];
static int remap_from = 1, remap_to = 1;

static void remap_field(GtkWidget *w, int v, gpointer d) { (void)w; if (d) remap_to = v; else remap_from = v; }

static void remap_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    int scope = GPOINTER_TO_INT(d);
    MymRange r = {(MymScope)scope, E->track, ed_current_pattern(E, E->track), E->blk_first, E->blk_last, 0};
    if (scope == SCOPE_BLOCK && !E->blk_mask) { ed_status(E, "Mark a block first"); return; }
    ed_checkpoint(E);
    int n = mym_remap(E->song, &r, remap_from, remap_to);
    ed_changed(E);
    ed_status(E, "Instrument %02X remapped to %02X in %d row%s", remap_from, remap_to, n, n == 1 ? "" : "s");
}

static void copy_clicked(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    ed_checkpoint(E);
    mym_copy_instrument(E->song, remap_from, remap_to);
    ed_changed(E);
    inst_panel_refresh(E);
    ed_status(E, "Instrument %02X copied to %02X", remap_from, remap_to);
}

static void expand_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    int p = ed_current_pattern(E, E->track);
    if (p >= MYM_REAL_PATTERNS) return;
    ed_checkpoint(E);
    if (d) mym_shrink(E->song, p); else mym_expand(E->song, p);
    ed_changed(E);
}

static void paste_toggled(GtkCheckButton *c, gpointer d)
{
    if (filling || !gtk_check_button_get_active(c)) return;
    E->song->state[ST_PASTEMODE] = (uint8_t)GPOINTER_TO_INT(d);
}

static void mask_toggled(GtkToggleButton *t, gpointer d)
{
    if (filling) return;
    int bit = 0x80 >> GPOINTER_TO_INT(d);       /* (bit 7 the note ... bit 1 the second effect's value) */
    if (gtk_toggle_button_get_active(t)) E->song->state[ST_COLMASK] |= (uint8_t)bit;
    else E->song->state[ST_COLMASK] &= (uint8_t)~bit;
}

/* "all": every column, or none if they all were (state +A: $FF / $01) */
static void mask_all(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    E->song->state[ST_COLMASK] = E->song->state[ST_COLMASK] == 0xFF ? 0x01 : 0xFF;
    ed_refresh_panels(E);
}

static GtkWidget *advedit_panel(void)
{
    GtkWidget *b = hbox(10);
    GtkWidget *left = vbox(4);
    gtk_box_append(GTK_BOX(left), small_label("INSTR. REMAP"));
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 4);
    gtk_grid_attach(GTK_GRID(g), small_label("Inst"), 0, 0, 1, 1);
    remap_inst = hexfield_new(2, 1, 32, remap_field, NULL);
    gtk_grid_attach(GTK_GRID(g), remap_inst, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g), small_label("Dest"), 0, 1, 1, 1);
    remap_dest = hexfield_new(2, 1, 32, remap_field, (gpointer)1);
    gtk_grid_attach(GTK_GRID(g), remap_dest, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g), flat_button("Copy", "Copy instrument Inst to Dest", G_CALLBACK(copy_clicked), NULL), 2, 0, 1, 2);
    gtk_box_append(GTK_BOX(left), g);
    static const char *SC[4] = {"Track", "Pattern", "Song", "Block"};
    for (int i = 0; i < 4; i++)
        gtk_box_append(GTK_BOX(left), flat_button(SC[i], "Remap Inst to Dest here", G_CALLBACK(remap_clicked), GINT_TO_POINTER(i)));
    gtk_box_append(GTK_BOX(b), left);
    GtkWidget *right = vbox(4);
    GtkWidget *es = hbox(0);
    gtk_widget_add_css_class(es, "linked");
    gtk_box_append(GTK_BOX(es), flat_button("Expand", "Double the track's pattern's length (its second half is lost)", G_CALLBACK(expand_clicked), NULL));
    gtk_box_append(GTK_BOX(es), flat_button("Shrink", "Halve it", G_CALLBACK(expand_clicked), (gpointer)1));
    gtk_box_append(GTK_BOX(right), es);
    gtk_box_append(GTK_BOX(right), small_label("PASTE MODE:"));
    static const char *PM[3] = {"Overwrite", "Overlay", "Underlay"};
    for (int i = 0; i < 3; i++) {
        paste[i] = gtk_check_button_new_with_label(PM[i]);
        if (i)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(paste[i]), GTK_CHECK_BUTTON(paste[0]));
        g_signal_connect(paste[i], "toggled", G_CALLBACK(paste_toggled), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(right), paste[i]);
    }
    GtkWidget *mk = hbox(0);
    gtk_widget_add_css_class(mk, "linked");
    static const char *MK[7] = {"N", "I", "V", "E", "e", "F", "f"};
    static const char *MT[7] = {"Note", "Instrument", "Volume", "Effect 1", "its value", "Effect 2", "its value"};
    for (int i = 0; i < 7; i++) {
        mask[i] = gtk_toggle_button_new_with_label(MK[i]);
        gtk_widget_set_tooltip_text(mask[i], MT[i]);
        g_signal_connect(mask[i], "toggled", G_CALLBACK(mask_toggled), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(mk), mask[i]);
    }
    gtk_box_append(GTK_BOX(mk), flat_button("all", "Every column, or none", G_CALLBACK(mask_all), NULL));
    gtk_box_append(GTK_BOX(right), mk);
    gtk_box_append(GTK_BOX(b), right);
    return b;
}

/* ---------------------------------------------------------------- Disk Op. */
typedef enum { F_SNDH, F_VOICES, F_SONG, F_INST } FileKind;
static const char *KIND_NAME[4] = {"SNDH", "Voice set", "Song data", "Instrument"};
static const char *KIND_EXT[4] = {"snd", "myv", "mys", "myi"};

static void disk_status(const char *fmt, const char *a, const char *b)
{
    char *t = g_strdup_printf(fmt, a, b ? b : "");
    gtk_label_set_text(GTK_LABEL(E->diskstatus), t);
    ed_status(E, "%s", t);
    g_free(t);
}

static void ice_toggled(GtkCheckButton *c, gpointer d) { (void)d; E->ice = gtk_check_button_get_active(c); }
static void time_toggled(GtkCheckButton *c, gpointer d) { (void)d; E->timed = gtk_check_button_get_active(c); }

static void saved(GObject *src, GAsyncResult *res, gpointer d)
{
    FileKind k = GPOINTER_TO_INT(d);
    GFile *f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return;
    file_dialog_used(f);
    char *path = g_file_get_path(f);
    char *base = g_path_get_basename(path);
    Buf b = {0};
    switch (k) {
    case F_SNDH: mym_save_sndh(E->song, replay_sndh167, replay_sndh167_len, TRUE, E->timed ? (unsigned)E->play_seconds : 0, &b); break;
    case F_VOICES: mym_save_myv(E->song, &b); break;
    case F_SONG: mym_save_mys(E->song, &b); break;
    case F_INST: mym_save_myi(E->song, E->song->state[ST_CURINST] ? E->song->state[ST_CURINST] : 1, &b); break;
    }
    if (E->ice) {                                     /* packed as maxYMiser packs (ice.c) */
        size_t n;
        uint8_t *packed = ice_pack(b.data, b.len, &n);
        buf_free(&b);
        b.data = packed;
        b.len = b.cap = n;
    }
    if (mym_write_file(path, &b)) {
        disk_status("Disk op: saved %s%s", base, NULL);
        if (k == F_SNDH) {
            E->dirty = FALSE;
            g_free(E->path);
            E->path = g_strdup(path);
            ed_changed(E);
            E->dirty = FALSE;
            gtk_window_set_title(GTK_WINDOW(E->window), base);
        }
    } else
        disk_status("Disk op: couldn't save %s%s", base, NULL);
    buf_free(&b);
    g_free(base);
    g_free(path);
    g_object_unref(f);
}

static void save_clicked(GtkButton *bt, gpointer d)
{
    (void)bt;
    FileKind k = GPOINTER_TO_INT(d);
    char *title = g_strdup_printf("Save the %s", KIND_NAME[k]);
    char *songdir = E->path ? g_path_get_dirname(E->path) : NULL;
    GtkFileDialog *fd = file_dialog_new(title, songdir);
    g_free(songdir);
    char *name = NULL;
    if (E->path) {
        char *base = g_path_get_basename(E->path);
        char *dot = strrchr(base, '.');
        if (dot) *dot = 0;
        name = g_strdup_printf("%s.%s", base, KIND_EXT[k]);
        g_free(base);
    } else
        name = g_strdup_printf("UNTITLED.%s", KIND_EXT[k]);
    for (char *c = name; *c; c++) *c = g_ascii_toupper(*c);           /* (8.3, upper case, as on the ST) */
    gtk_file_dialog_set_initial_name(fd, name);
    gtk_file_dialog_save(fd, GTK_WINDOW(E->window), NULL, saved, d);
    g_free(name);
    g_free(title);
    g_object_unref(fd);
}

static void loaded(GObject *src, GAsyncResult *res, gpointer d)
{
    FileKind k = GPOINTER_TO_INT(d);
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return;
    file_dialog_used(f);
    char *path = g_file_get_path(f);
    char *base = g_path_get_basename(path);
    if (k == F_SNDH) {
        ed_load(E, path);
        gtk_label_set_text(GTK_LABEL(E->diskstatus), gtk_label_get_text(GTK_LABEL(E->status)));
    } else {
        gsize n = 0;
        char *bytes = NULL;
        if (!g_file_load_contents(f, NULL, &bytes, &n, NULL, NULL)) {
            disk_status("Disk op: couldn't read %s%s", base, NULL);
        } else {
            const uint8_t *data = (const uint8_t *)bytes;
            uint8_t *unpacked = NULL;
            if (n >= 4 && !memcmp(bytes, "ICE!", 4)) {
                size_t raw;
                unpacked = ice_depack(data, n, &raw);
                if (unpacked) { data = unpacked; n = raw; }
            }
            ed_checkpoint(E);
            const char *err = k == F_VOICES ? mym_load_myv(E->song, data, n)
                            : k == F_SONG ? mym_load_mys(E->song, data, n)
                            : mym_load_myi(E->song, E->song->state[ST_CURINST] ? E->song->state[ST_CURINST] : 1, data, n);
            if (err) {
                g_ptr_array_remove_index(E->undo, E->undo->len - 1);
                disk_status("Disk op: %s: %s", base, err);
            } else {
                if (k == F_SONG) ed_set_songpos(E, 0);
                ed_changed(E);
                inst_panel_refresh(E);
                const char *w = mym_load_warning();
                if (w[0]) disk_status("Disk op: loaded %s (%s)", base, w);
                else disk_status("Disk op: loaded %s%s", base, NULL);
            }
            free(unpacked);
            g_free(bytes);
        }
    }
    g_free(base);
    g_free(path);
    g_object_unref(f);
}

static void load_clicked(GtkButton *bt, gpointer d)
{
    (void)bt;
    FileKind k = GPOINTER_TO_INT(d);
    char *title = g_strdup_printf("Load a %s", KIND_NAME[k]);
    GtkFileDialog *fd = file_dialog_new(title, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, KIND_NAME[k]);
    const char *pats[4][4] = {{"*.snd", "*.SND", "*.sndh", "*.SNDH"}, {"*.myv", "*.MYV", NULL, NULL},
                              {"*.mys", "*.MYS", NULL, NULL}, {"*.myi", "*.MYI", NULL, NULL}};
    for (int i = 0; i < 4 && pats[k][i]; i++)
        gtk_file_filter_add_pattern(flt, pats[k][i]);
    GListStore *store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, flt);
    gtk_file_dialog_set_filters(fd, G_LIST_MODEL(store));
    gtk_file_dialog_open(fd, GTK_WINDOW(E->window), NULL, loaded, d);
    g_object_unref(store);
    g_object_unref(flt);
    g_free(title);
    g_object_unref(fd);
}

void panels_disk(Editor *e, gboolean save)
{
    (void)e;
    if (save) save_clicked(NULL, GINT_TO_POINTER(F_SNDH));
    else load_clicked(NULL, GINT_TO_POINTER(F_SNDH));
}

static GtkWidget *diskop_panel(void)
{
    GtkWidget *b = vbox(6);
    GtkWidget *cols = hbox(16);
    static const char *L[4] = {"SNDH", "VoiceSet", "SongData", "Instrument"};
    static const char *ST[4] = {"Song and voices, playable by any SNDH player",
                                "The instruments, sequences and samples (.MYV)",
                                "The song: patterns and song list (.MYS)", "The current instrument (.MYI)"};
    for (int save = 1; save >= 0; save--) {
        GtkWidget *c = vbox(4);
        gtk_box_append(GTK_BOX(c), section_title(save ? "Save" : "Load"));
        for (int k = 0; k < 4; k++) {
            GtkWidget *bt = flat_button(L[k], ST[k], save ? G_CALLBACK(save_clicked) : G_CALLBACK(load_clicked), GINT_TO_POINTER(k));
            gtk_box_append(GTK_BOX(c), bt);
        }
        if (save) {
            GtkWidget *opts = hbox(8);
            GtkWidget *t = gtk_check_button_new_with_label("Time");
            gtk_widget_set_tooltip_text(t, "Save the play clock (Normal's Time: play the song to its end, then stop) as "
                                           "the SNDH's length");
            g_signal_connect(t, "toggled", G_CALLBACK(time_toggled), NULL);
            GtkWidget *ice = gtk_check_button_new_with_label("ICE");
            gtk_widget_set_tooltip_text(ice, "Pack the next files saved with ICE, as maxYMiser does (smaller; any "
                                             "SNDH player unpacks them)");
            g_signal_connect(ice, "toggled", G_CALLBACK(ice_toggled), NULL);
            gtk_box_append(GTK_BOX(opts), t);
            gtk_box_append(GTK_BOX(opts), ice);
            gtk_box_append(GTK_BOX(c), opts);
        }
        gtk_widget_set_hexpand(c, TRUE);
        gtk_box_append(GTK_BOX(cols), c);
    }
    gtk_box_append(GTK_BOX(b), cols);
    E->diskstatus = gtk_label_new("Disk op:");
    gtk_label_set_xalign(GTK_LABEL(E->diskstatus), 0);
    gtk_label_set_ellipsize(GTK_LABEL(E->diskstatus), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(E->diskstatus, "monospace");
    gtk_box_append(GTK_BOX(b), E->diskstatus);
    return b;
}

/* ---------------------------------------------------------------- S.E.Ext. */
static int sample_slot(void) { return inst_panel_sample(); }

static GtkWidget *sample_start;

/* the sample editor's buttons (docs/re/samples.md): 0 quieter, 1 louder, 2 sign, 3 YMise, 10 + MymTune */
static void sample_op(GtkButton *b, gpointer d)
{
    (void)b;
    int op = GPOINTER_TO_INT(d), i = sample_slot();
    ed_checkpoint(E);
    if (op == 0 || op == 1) mym_sample_amplify(E->song, i, op == 1);
    else if (op == 2) mym_sample_sign(E->song, i);
    else if (op == 3) mym_sample_ymise(E->song, i);
    else mym_sample_tune(E->song, i, (MymTune)(op - 10));
    ed_changed(E);
    inst_panel_refresh(E);                   /* (DIGIDRUMS' Len) */
    ed_status(E, "Sample %d: %u bytes", i + 1, mym_sample_len(E->song, i));
}

/* Start: where the sample begins in its buffer; no data moves (samples.md 10) */
static void start_changed(GtkWidget *w, int v, gpointer d)
{
    (void)d;
    if (filling) return;
    int i = sample_slot();
    if (!mym_sample_len(E->song, i)) {       /* (not editable on an empty sample) */
        hexfield_set(w, (int)E->song->samplestart[i]);
        return;
    }
    ed_checkpoint(E);
    E->song->samplestart[i] = (uint32_t)v;
    ed_changed(E);
}

/* the sequence generator (docs/re/squish-seqgen.md 2, 3): Minimum, Maximum, Oscillations; on the current
 * sequence (the sequence editor's Sequ) */
static int gen_min, gen_max, gen_osc;
static void gen_field(GtkWidget *w, int v, gpointer d)
{
    (void)w;
    int k = GPOINTER_TO_INT(d);
    if (k == 0) gen_min = v; else if (k == 1) gen_max = v; else gen_osc = v;
}

static void gen_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    int code = GPOINTER_TO_INT(d);              /* modify*2 + down */
    int q = E->song->state[ST_CURSEQ];
    ed_checkpoint(E);
    if (!mym_seq_generate(E->song, q, (uint16_t)gen_min, (uint16_t)gen_max, gen_osc, code >= 2, code & 1)) {
        g_ptr_array_remove_index(E->undo, E->undo->len - 1);
        ed_status(E, "Sequence %02X is too short for that (%s)", q, gen_osc ? "two steps per oscillation" : "two steps");
        return;
    }
    ed_changed(E);
    ed_status(E, "Sequence %02X %s", q, code >= 2 ? "modified" : "generated");
}

static void morph_clicked(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    int c = E->song->state[ST_CURSEQ], t = E->song->state[ST_DESTSEQ];
    ed_checkpoint(E);
    int n = mym_seq_morph(E->song, c, t);
    if (!n) {
        g_ptr_array_remove_index(E->undo, E->undo->len - 1);
        ed_status(E, "Morph needs Sequ and Dest the same length, with a sequence between them");
        return;
    }
    ed_changed(E);
    ed_status(E, "Morphed %d sequence%s between %02X and %02X", n, n == 1 ? "" : "s", MIN(c, t), MAX(c, t));
}

static GtkWidget *seext_panel(void)
{
    GtkWidget *b = hbox(12);
    GtkWidget *left = vbox(4);
    gtk_box_append(GTK_BOX(left), small_label("SEQUENCE EDITOR EXTENSION"));
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 4);
    static const char *F[3] = {"Minimum", "Maximum", "Oscillations"};
    for (int i = 0; i < 3; i++) {
        gtk_grid_attach(GTK_GRID(g), small_label(F[i]), 0, i, 1, 1);
        GtkWidget *h = i < 2 ? hexfield_new(4, 0, 0xFFFF, gen_field, GINT_TO_POINTER(i))
                             : hexfield_new(1, 0, 0xF, gen_field, GINT_TO_POINTER(i));
        static const char *TIP[3] = {"The low value", "The high value", "Triangles over the sequence's length (0: one ramp)"};
        gtk_widget_set_tooltip_text(h, TIP[i]);
        gtk_grid_attach(GTK_GRID(g), h, 1, i, 1, 1);
    }
    gtk_box_append(GTK_BOX(left), g);
    GtkWidget *gm = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(gm), 2);
    gtk_grid_attach(GTK_GRID(gm), small_label("Gen"), 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gm), small_label("Mod"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gm), small_label("Up"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(gm), small_label("Down"), 0, 2, 1, 1);
    for (int r = 1; r <= 2; r++)
        for (int c = 1; c <= 2; c++) {
            GtkWidget *bt = gtk_button_new();
            gtk_widget_set_size_request(bt, 34, 18);
            static const char *TIP[2][2] = {{"Generate, Minimum to Maximum", "Generate, Maximum to Minimum"},
                                           {"Add to the sequence, Minimum to Maximum", "Add to the sequence, Maximum to Minimum"}};
            gtk_widget_set_tooltip_text(bt, TIP[c - 1][r - 1]);
            g_signal_connect(bt, "clicked", G_CALLBACK(gen_clicked), GINT_TO_POINTER((c - 1) * 2 + (r - 1)));
            gtk_grid_attach(GTK_GRID(gm), bt, c, r, 1, 1);
        }
    gtk_box_append(GTK_BOX(left), gm);
    gtk_box_append(GTK_BOX(left), flat_button("MORPH", "Fill the sequences between Sequ and Dest, step by step from one to the other",
                                              G_CALLBACK(morph_clicked), NULL));
    gtk_box_append(GTK_BOX(b), left);

    GtkWidget *right = vbox(4);
    gtk_box_append(GTK_BOX(right), small_label("SAMP EDIT EXT"));
    GtkWidget *vol = hbox(0);
    gtk_widget_add_css_class(vol, "linked");
    gtk_box_append(GTK_BOX(vol), small_label("Vol "));
    gtk_box_append(GTK_BOX(vol), flat_button("-", "Quieter: the DIGIDRUMS sample / sqrt 2 (3 dB; maxYMiser's manual says 1.5)", G_CALLBACK(sample_op), GINT_TO_POINTER(0)));
    gtk_box_append(GTK_BOX(vol), flat_button("+", "Louder: x sqrt 2 (3 dB), clipped", G_CALLBACK(sample_op), GINT_TO_POINTER(1)));
    gtk_box_append(GTK_BOX(right), vol);
    for (int sign = 0; sign < 2; sign++) {
        GtkWidget *row = hbox(0);
        gtk_widget_add_css_class(row, "linked");
        gtk_box_append(GTK_BOX(row), small_label(sign ? "- " : "+ "));
        static const char *T[3] = {"Fin", "Sem", "Oct"};
        static const MymTune UP[3] = {TUNE_FINE_UP, TUNE_SEMI_UP, TUNE_OCT_UP};
        static const MymTune DOWN[3] = {TUNE_FINE_DOWN, TUNE_SEMI_DOWN, TUNE_OCT_DOWN};
        static const char *TIP[2][3] = {{"Up an eighth of a semitone (shorter)", "Up a semitone (shorter)", "Up an octave (half the length)"},
                                       {"Down an eighth of a semitone (longer)", "Down a semitone (longer)", "Down an octave (twice the length, interpolated)"}};
        for (int i = 0; i < 3; i++)
            gtk_box_append(GTK_BOX(row), flat_button(T[i], TIP[sign][i], G_CALLBACK(sample_op),
                                                     GINT_TO_POINTER(10 + (sign ? DOWN[i] : UP[i]))));
        gtk_box_append(GTK_BOX(right), row);
    }
    gtk_box_append(GTK_BOX(right), flat_button("YMise", "Make the sample sound as a YM digidrum plays it (its 16 levels)", G_CALLBACK(sample_op), GINT_TO_POINTER(3)));
    gtk_box_append(GTK_BOX(right), flat_button("Sign/Unsign", "Convert the sample between signed and unsigned", G_CALLBACK(sample_op), GINT_TO_POINTER(2)));
    GtkWidget *st = hbox(4);
    gtk_box_append(GTK_BOX(st), small_label("Start"));
    sample_start = hexfield_new(4, 0, 0xFFFF, start_changed, NULL);
    gtk_widget_set_tooltip_text(sample_start, "Where the sample starts in its buffer: raising it trims the start (no data moves)");
    gtk_box_append(GTK_BOX(st), sample_start);
    gtk_box_append(GTK_BOX(right), st);
    gtk_box_append(GTK_BOX(b), right);
    return b;
}

/* ---------------------------------------------------------------- the stack and its tabs */
static GtkWidget *panel_tab[9];
static const char *panel_name[9];
static gboolean switching;

void panels_show(Editor *e, const char *name)
{
    gtk_stack_set_visible_child_name(GTK_STACK(e->panels), name);
    switching = TRUE;
    for (int i = 0; i < 9; i++)
        if (panel_tab[i] && !g_strcmp0(panel_name[i], name))
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(panel_tab[i]), TRUE);
    switching = FALSE;
    ed_refresh_controls(e);
}

static void tab_toggled(GtkToggleButton *t, gpointer d)
{
    (void)d;
    if (switching || !gtk_toggle_button_get_active(t)) return;
    panels_show(E, g_object_get_data(G_OBJECT(t), "panel"));
}

static void rec_clicked(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    ed_set_edit(E, !E->edit);
    gtk_widget_grab_focus(E->pattern);
}

static void stop_clicked(GtkButton *b, gpointer d) { (void)b; (void)d; ed_stop(E); ed_set_edit(E, FALSE); }

static void play_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    ed_play(E, FALSE, GPOINTER_TO_INT(d));
    gtk_widget_grab_focus(E->pattern);
}

void ed_refresh_panels(Editor *e)
{
    MymSong *s = e->song;
    filling = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(title_entry), s->title);
    gtk_editable_set_text(GTK_EDITABLE(artist_entry), s->artist);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(cfg_scroll), s->state[ST_SCROLL] != 0);
    for (int i = 0; i < 3; i++)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(cfg_timer[i]), (s->state[ST_TIMERS] & (4 >> i)) != 0);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(cfg_dma), MIN(s->state[ST_DMAMODE], 4));
    hexfield_set(cfg_dmavol, s->state[ST_DMAVOL]);
    for (int i = 0; i < 5; i++) {
        hexfield_set(cfg_midiinst[i], s->state[MIDI_INST[i]]);
        hexfield_set(cfg_midichan[i], s->state[MIDI_CHAN[i]]);
    }
    gtk_check_button_set_active(GTK_CHECK_BUTTON(cfg_ctrl), (s->state[0x1F] & 4) != 0);
    hexfield_set(cfg_lat, s->state[0x39]);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(cfg_clock), !(s->state[0x1F] & 1) ? 0 : (s->state[0x1F] & 2) ? 2 : 1);
    gtk_editable_set_text(GTK_EDITABLE(cfg_year), e->year);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(cfg_reload), e->cnf.reload != 0);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(paste[MIN(s->state[ST_PASTEMODE], 2)]), TRUE);
    for (int i = 0; i < 7; i++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(mask[i]), (s->state[ST_COLMASK] >> (7 - i)) & 1);
    hexfield_set(remap_inst, remap_from);
    hexfield_set(sample_start, (int)s->samplestart[sample_slot()]);
    hexfield_set(remap_dest, remap_to);
    gtk_button_set_label(GTK_BUTTON(modebtn), s->state[ST_JAM] ? "Jam mode · Song play" : "Norm mode · Song play");
    for (int t = 0; t < MYM_TRACKS; t++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->mutes[t]), (s->state[ST_MUTES] >> t) & 1);
    filling = FALSE;
}

/* The panel area: a tab for each panel over it (they were maxYMiser's button grid), the transport in the header
 * bar (transport_new) */
GtkWidget *panels_new(Editor *e)
{
    E = e;
    GtkWidget *box = vbox(4);
    e->panels = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(e->panels), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    struct { const char *name, *title, *tip; GtkWidget *(*make)(void); } P[] = {
        {"normal", "Song", "The song list, speed, rate, mutes, the play clock (Ctrl+X)", normal_panel},
        {"config", "Config", "Scroll, timers, STe DMA, MIDI, the year (Ctrl+C)", config_panel},
        {"transps", "Transpose", "Transpose and volume changes (Ctrl+T)", transps_panel},
        {"advedit", "Adv. Edit", "Instrument copy and remap, expand/shrink, paste mode and column mask (Ctrl+A)", advedit_panel},
        {"seext", "Seq/Sample", "The sequence generator, Morph and the sample editor (Ctrl+E)", seext_panel},
        {"zap", "Zap/Pack", "Clear the song or the instruments; squish (Ctrl+Z is undo here)", zap_panel},
        {"diskop", "Disk", "Load and save SNDH, songs, voice sets, instruments (Ctrl+D)", diskop_panel},
        {"help", "Help", "Keys, effects, the YM and DMA, MIDI (Ctrl+H)", help_panel},
        {"about", "About", "The song's title and artist; credits (Ctrl+B)", about_panel},
    };
    GtkWidget *tabs = hbox(0);
    gtk_widget_add_css_class(tabs, "linked");
    gtk_widget_add_css_class(tabs, "panel-tabs");
    GtkWidget *first = NULL;
    for (size_t i = 0; i < G_N_ELEMENTS(P); i++) {
        gtk_stack_add_named(GTK_STACK(e->panels), panel_frame(NULL, P[i].make()), P[i].name);
        GtkWidget *t = gtk_toggle_button_new_with_label(P[i].title);
        gtk_widget_set_tooltip_text(t, P[i].tip);
        gtk_widget_set_hexpand(t, TRUE);
        if (first) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(t), GTK_TOGGLE_BUTTON(first));
        else first = t;
        g_object_set_data(G_OBJECT(t), "panel", (gpointer)P[i].name);
        g_signal_connect(t, "toggled", G_CALLBACK(tab_toggled), NULL);
        gtk_box_append(GTK_BOX(tabs), t);
        panel_tab[i] = t;
        panel_name[i] = P[i].name;
    }
    gtk_box_append(GTK_BOX(box), tabs);
    gtk_widget_set_vexpand(e->panels, TRUE);
    gtk_box_append(GTK_BOX(box), e->panels);
    gtk_stack_set_visible_child_name(GTK_STACK(e->panels), "normal");   /* (the rest isn't built yet) */
    switching = TRUE;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(first), TRUE);
    switching = FALSE;
    return box;
}

/* the transport, in the header bar: play the song, play the patterns, stop, record */
GtkWidget *transport_new(Editor *e)
{
    E = e;
    GtkWidget *box = hbox(0);
    gtk_widget_add_css_class(box, "linked");
    struct { const char *icon, *label, *tip; GCallback cb; gpointer d; } B[] = {
        {"media-playback-start-symbolic", "Song", "Play the song from the song position (Return; Ctrl+Return from the top)",
         G_CALLBACK(play_clicked), GINT_TO_POINTER(0)},
        {"media-playlist-repeat-symbolic", "Pattern", "Play the patterns shown, looping (the # key; Shift: from the row)",
         G_CALLBACK(play_clicked), GINT_TO_POINTER(1)},
        {"media-playback-stop-symbolic", "Stop", "Stop (and stop recording) (Space)", G_CALLBACK(stop_clicked), NULL},
        {"media-record-symbolic", "Record", "Record: the keys write notes at the cursor (Space when stopped; Right Shift: record and play)",
         G_CALLBACK(rec_clicked), NULL},
    };
    for (size_t i = 0; i < G_N_ELEMENTS(B); i++) {
        GtkWidget *b = gtk_button_new();
        GtkWidget *c = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), B[i].icon);
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), B[i].label);
        gtk_button_set_child(GTK_BUTTON(b), c);
        gtk_widget_set_tooltip_text(b, B[i].tip);
        g_signal_connect(b, "clicked", B[i].cb, B[i].d);
        gtk_box_append(GTK_BOX(box), b);
        if (i == 3) e->rec_song = e->rec_pattern = b;
    }
    return box;
}
