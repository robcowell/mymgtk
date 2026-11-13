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

/* a caption over a section's controls, with a dim line under it saying what they act on */
static GtkWidget *section(GtkWidget *box, const char *title, const char *what)
{
    GtkWidget *v = vbox(4);
    gtk_box_append(GTK_BOX(v), small_label(title));
    if (what) {
        GtkWidget *l = gtk_label_new(what);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 36);
        gtk_widget_add_css_class(l, "dim-label");
        gtk_widget_add_css_class(l, "caption");
        gtk_box_append(GTK_BOX(v), l);
    }
    gtk_box_append(GTK_BOX(box), v);
    return v;
}

/* buttons side by side, joined */
static GtkWidget *linked(void)
{
    GtkWidget *h = hbox(0);
    gtk_widget_add_css_class(h, "linked");
    gtk_widget_set_halign(h, GTK_ALIGN_START);
    return h;
}

/* a "label: control" row in a grid */
static void grid_row(GtkWidget *g, int row, const char *label, GtkWidget *w)
{
    GtkWidget *l = small_label(label);
    gtk_label_set_xalign(GTK_LABEL(l), 1);
    gtk_grid_attach(GTK_GRID(g), l, 0, row, 1, 1);
    gtk_widget_set_halign(w, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(g), w, 1, row, 1, 1);
}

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
    "BLOCKS AND CLIPBOARD (how a paste works, and which columns: Adv. Edit)\n"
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
    gtk_grid_attach(GTK_GRID(lr), small_label("Length"), 0, 0, 1, 1);
    E->length = hexfield_new(2, 1, 255, song_field, GINT_TO_POINTER(0x100));
    gtk_widget_set_tooltip_text(E->length, "How many song positions play");
    gtk_grid_attach(GTK_GRID(lr), E->length, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(lr), small_label("Repeat from"), 0, 1, 1, 1);
    E->repeat = hexfield_new(2, 0, 255, song_field, GINT_TO_POINTER(0x101));
    gtk_widget_set_tooltip_text(E->repeat, "The song position it goes back to after the last");
    gtk_grid_attach(GTK_GRID(lr), E->repeat, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(left), lr);
    gtk_box_append(GTK_BOX(top), left);

    GtkWidget *right = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(right), 6);
    gtk_grid_set_row_spacing(GTK_GRID(right), 3);
    gtk_grid_attach(GTK_GRID(right), small_label("Speed"), 0, 0, 1, 1);
    E->speed = hexfield_new(2, 1, 255, song_field, GINT_TO_POINTER(ST_SPEED));
    gtk_widget_set_tooltip_text(E->speed, "Ticks per row (a row is a 1/16th note): lower is faster");
    gtk_grid_attach(GTK_GRID(right), E->speed, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("BPM"), 0, 1, 1, 1);
    E->bpm = small_label("");
    gtk_grid_attach(GTK_GRID(right), E->bpm, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Replay rate (Hz)"), 0, 2, 1, 1);
    E->tc = hexfield_new(3, 50, 200, song_field, GINT_TO_POINTER(ST_TCHZ));
    hexfield_set_decimal(E->tc);
    gtk_widget_set_tooltip_text(E->tc, "Ticks a second (maxYMiser's Interrupt TC), made from the 200 Hz system timer: 50 is the usual");
    gtk_grid_attach(GTK_GRID(right), E->tc, 1, 2, 1, 1);
    modebtn = gtk_button_new_with_label("");
    gtk_widget_set_tooltip_text(modebtn, "Normal: the song plays through. Jam: each channel loops its pattern and you switch patterns live (F10 / Shift+F10)");
    g_signal_connect(modebtn, "clicked", G_CALLBACK(mode_clicked), NULL);
    gtk_grid_attach(GTK_GRID(right), modebtn, 0, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Play time"), 0, 4, 1, 1);
    E->time = small_label("0:00");
    gtk_widget_set_tooltip_text(E->time, "Time since Play; Disk can save it as the SNDH's length");
    gtk_grid_attach(GTK_GRID(right), E->time, 1, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Sync code"), 0, 5, 1, 1);
    E->zync = small_label("00");
    gtk_widget_set_tooltip_text(E->zync, "The value the Z effect last set (maxYMiser's Zync: a demo reads it to sync to the music)");
    gtk_grid_attach(GTK_GRID(right), E->zync, 1, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Note volume"), 0, 6, 1, 1);
    E->editvol = hexfield_new(1, -1, 15, song_field, GINT_TO_POINTER(ST_EDITVOL));
    gtk_widget_set_tooltip_text(E->editvol, "The volume written with each note you type (-1: none)");
    gtk_grid_attach(GTK_GRID(right), E->editvol, 1, 6, 1, 1);
    gtk_grid_attach(GTK_GRID(right), small_label("Step after note"), 0, 7, 1, 1);
    E->add = hexfield_new(2, 0, 16, song_field, GINT_TO_POINTER(ST_ADD));
    gtk_widget_set_tooltip_text(E->add, "Rows the cursor moves down after each note you type (` and Shift+`)");
    gtk_grid_attach(GTK_GRID(right), E->add, 1, 7, 1, 1);
    gtk_box_append(GTK_BOX(top), right);
    gtk_widget_set_vexpand(top, TRUE);
    gtk_box_append(GTK_BOX(b), top);

    GtkWidget *mrow = hbox(8);
    gtk_box_append(GTK_BOX(mrow), small_label("MUTE"));
    GtkWidget *mutes = hbox(0);
    gtk_widget_add_css_class(mutes, "linked");
    gtk_widget_set_hexpand(mutes, TRUE);
    static const char *M[MYM_TRACKS] = {"Chan 1", "Chan 2", "Chan 3", "STe DMA"};
    for (int t = 0; t < MYM_TRACKS; t++) {
        E->mutes[t] = gtk_toggle_button_new_with_label(M[t]);
        gtk_widget_set_tooltip_text(E->mutes[t], "Mute this channel (it still sounds the notes you play); clicking its name over the pattern does the same");
        gtk_widget_set_hexpand(E->mutes[t], TRUE);
        g_signal_connect(E->mutes[t], "toggled", G_CALLBACK(mute_toggled), GINT_TO_POINTER(t));
        gtk_box_append(GTK_BOX(mutes), E->mutes[t]);
    }
    gtk_box_append(GTK_BOX(mrow), mutes);
    gtk_box_append(GTK_BOX(b), mrow);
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
    GtkWidget *b = hbox(16);
    gtk_widget_set_margin_top(b, 4);
    GtkWidget *left = vbox(10);

    GtkWidget *ed = section(left, "EDITING", NULL);
    cfg_scroll = gtk_check_button_new_with_label("The pattern follows playback");
    gtk_widget_set_tooltip_text(cfg_scroll, "maxYMiser's Scroll (Shift+S)");
    g_signal_connect(cfg_scroll, "toggled", G_CALLBACK(cfg_check), GINT_TO_POINTER(ST_SCROLL));
    gtk_box_append(GTK_BOX(ed), cfg_scroll);

    GtkWidget *tm = section(left, "TIMER EFFECTS", "SID voices, sync buzzer, PWM and YM digidrums take one of the "
                            "ST's MFP timers (A, B, D) a channel. Untick one to keep its timer free (for a demo, say).");
    GtkWidget *tb = hbox(10);
    static const char *TN[3] = {"Chan 1 (A)", "Chan 2 (B)", "Chan 3 (D)"};
    for (int i = 0; i < 3; i++) {
        cfg_timer[i] = gtk_check_button_new_with_label(TN[i]);
        g_signal_connect(cfg_timer[i], "toggled", G_CALLBACK(cfg_check), GINT_TO_POINTER(0x200 + i));
        gtk_box_append(GTK_BOX(tb), cfg_timer[i]);
    }
    gtk_box_append(GTK_BOX(tm), tb);

    GtkWidget *dm = section(left, "STE DMA SOUND", NULL);
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    gtk_grid_set_row_spacing(GTK_GRID(g), 4);
    const char *modes[] = {"Off", "1 channel", "2 channels", "STe rates", "MIDI out", NULL};
    cfg_dma = gtk_drop_down_new_from_strings(modes);
    gtk_widget_set_tooltip_text(cfg_dma, "Off: an ST tune. 1 or 2 channels: the DMA track plays samples. STe rates: "
                                "one channel at the STe's own rates. MIDI out: the DMA track sends MIDI notes");
    g_signal_connect(cfg_dma, "notify::selected", G_CALLBACK(cfg_dma_changed), NULL);
    grid_row(g, 0, "The DMA track", cfg_dma);
    cfg_dmavol = hexfield_new(1, 0, 3, cfg_field, GINT_TO_POINTER(ST_DMAVOL));
    gtk_widget_set_tooltip_text(cfg_dmavol, "How many DMA volume levels the replayer keeps (0-3): fewer save memory "
                                "and CPU; a note louder than the levels kept is silent");
    grid_row(g, 1, "Volume levels", cfg_dmavol);
    gtk_box_append(GTK_BOX(dm), g);

    gtk_box_append(GTK_BOX(b), left);
    GtkWidget *third = vbox(10);
    GtkWidget *fl = section(third, "FILES", NULL);
    g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    gtk_grid_set_row_spacing(GTK_GRID(g), 4);
    cfg_year = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(cfg_year), 4);
    gtk_editable_set_width_chars(GTK_EDITABLE(cfg_year), 5);
    g_signal_connect(cfg_year, "changed", G_CALLBACK(cfg_year_changed), NULL);
    grid_row(g, 0, "Year in saved SNDH", cfg_year);
    gtk_box_append(GTK_BOX(fl), g);

    GtkWidget *right = vbox(10);
    GtkWidget *mi = section(right, "MIDI IN", "What a MIDI keyboard plays on each channel (the ports: the header "
                            "bar's MIDI menu)");
    GtkWidget *midi = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(midi), 6);
    gtk_grid_set_row_spacing(GTK_GRID(midi), 4);
    static const char *CH[5] = {"Chan 1", "Chan 2", "Chan 3", "DMA 1", "DMA 2"};
    GtkWidget *l = small_label("Instrument");
    gtk_label_set_xalign(GTK_LABEL(l), 1);
    gtk_grid_attach(GTK_GRID(midi), l, 0, 1, 1, 1);
    l = small_label("MIDI channel");
    gtk_label_set_xalign(GTK_LABEL(l), 1);
    gtk_grid_attach(GTK_GRID(midi), l, 0, 2, 1, 1);
    for (int i = 0; i < 5; i++) {
        l = small_label(CH[i]);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_grid_attach(GTK_GRID(midi), l, i + 1, 0, 1, 1);
        cfg_midiinst[i] = hexfield_new(2, 0, 255, cfg_field, GINT_TO_POINTER(MIDI_INST[i]));
        cfg_midichan[i] = hexfield_new(1, 0, 15, cfg_field, GINT_TO_POINTER(MIDI_CHAN[i]));
        gtk_widget_set_halign(cfg_midiinst[i], GTK_ALIGN_START);
        gtk_widget_set_halign(cfg_midichan[i], GTK_ALIGN_START);
        gtk_widget_set_tooltip_text(cfg_midiinst[i], i < 3 ? "The instrument MIDI notes play on this channel: 01-20, DD a drum kit (each key an instrument), 00 off"
                                                           : "The sample MIDI notes play on this channel: 01-08, DD a drum kit, 00 off");
        gtk_widget_set_tooltip_text(cfg_midichan[i], "The MIDI channel it listens to (0-F: channels 1-16)");
        gtk_grid_attach(GTK_GRID(midi), cfg_midiinst[i], i + 1, 1, 1, 1);
        gtk_grid_attach(GTK_GRID(midi), cfg_midichan[i], i + 1, 2, 1, 1);
    }
    gtk_box_append(GTK_BOX(mi), midi);
    cfg_ctrl = gtk_check_button_new_with_label("Respond to MIDI controllers");
    gtk_widget_set_tooltip_text(cfg_ctrl, "Mutes, speed and song position from controllers (docs/midi.md)");
    g_signal_connect(cfg_ctrl, "toggled", G_CALLBACK(cfg_check), GINT_TO_POINTER(0x1F));
    gtk_box_append(GTK_BOX(mi), cfg_ctrl);
    GtkWidget *ms = section(right, "MIDI SYNC", NULL);
    g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    gtk_grid_set_row_spacing(GTK_GRID(g), 4);
    const char *clocks[] = {"Internal", "MIDI clock", "Sync24", NULL};
    cfg_clock = gtk_drop_down_new_from_strings(clocks);
    gtk_widget_set_tooltip_text(cfg_clock, "What drives playback: the song's own rate, or a MIDI clock (one tick a clock; start, stop, continue, song position)");
    g_signal_connect(cfg_clock, "notify::selected", G_CALLBACK(cfg_clock_changed), NULL);
    grid_row(g, 0, "Clock", cfg_clock);
    cfg_lat = hexfield_new(2, 0, 255, cfg_field, GINT_TO_POINTER(0x39));
    gtk_widget_set_tooltip_text(cfg_lat, "Ticks run at once when a MIDI start or continue arrives, to catch up");
    grid_row(g, 1, "Latency (ticks)", cfg_lat);
    gtk_box_append(GTK_BOX(ms), g);

    gtk_box_append(GTK_BOX(b), right);
    GtkWidget *df = section(third, "DEFAULTS", "The settings on this tab, for every new song and each time mymgtk starts");
    GtkWidget *save = flat_button("Save as defaults", "Saved as MYM.CNF in ~/.config/mymgtk (maxYMiser's own format)",
                                  G_CALLBACK(cnf_save), NULL);
    gtk_widget_set_halign(save, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(df), save);
    cfg_reload = gtk_check_button_new_with_label("Use them for songs loaded too");
    gtk_widget_set_tooltip_text(cfg_reload, "Instead of the settings saved in the song (maxYMiser's Reload)");
    g_signal_connect(cfg_reload, "toggled", G_CALLBACK(cnf_reload), NULL);
    gtk_box_append(GTK_BOX(df), cfg_reload);
    gtk_box_append(GTK_BOX(b), third);
    return b;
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
    GtkWidget *b = vbox(10);
    gtk_widget_set_margin_top(b, 4);
    GtkWidget *cl = section(b, "CLEAR", "Asks first; Undo brings it back");
    GtkWidget *h = linked();
    static const char *Z[3] = {"Song and instruments", "Song only", "Instruments only"};
    static const char *ZT[3] = {"Patterns, song list and instruments: a new song",
                                "The patterns and song list; the instruments stay", "The instruments, sequences and samples; the song stays"};
    for (int i = 0; i < 3; i++) gtk_box_append(GTK_BOX(h), flat_button(Z[i], ZT[i], G_CALLBACK(zap), GINT_TO_POINTER(i)));
    gtk_box_append(GTK_BOX(cl), h);
    GtkWidget *sq = section(b, "TIDY UP", "Merge duplicates and close the gaps, renumbering what's left (maxYMiser's "
                            "Squish). The song sounds the same.");
    h = linked();
    static const char *P[3] = {"Patterns and sequences", "Patterns only", "Sequences only"};
    static const char *TIP[3] = {"The patterns, then the sequences",
                                 "Merge identical patterns, make empty and note-off ones presets, close the gaps",
                                 "Merge identical sequences and close the gaps"};
    for (int i = 0; i < 3; i++) gtk_box_append(GTK_BOX(h), flat_button(P[i], TIP[i], G_CALLBACK(squish), GINT_TO_POINTER(i)));
    gtk_box_append(GTK_BOX(sq), h);
    GtkWidget *iu = section(b, "IN USE", NULL);
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    last_patt = small_label("--");
    last_seq = small_label("--");
    grid_row(g, 0, "Highest pattern", last_patt);
    grid_row(g, 1, "Highest sequence", last_seq);
    gtk_box_append(GTK_BOX(iu), g);
    return b;
}

/* ---------------------------------------------------------------- Transps. */
/* Transps. (maxYMiser's sub_22d6a, as the F-keys): semitones and octaves on the cursor's track, all tracks'
 * patterns, the song or the block; Current: notes played with the current instrument (by the last number seen) */
static int tr_scope = 1, tr_all = 1;     /* where (track, pattern, song, block) and which notes (all or the instrument's) */

static void tr_scope_toggled(GtkToggleButton *t, gpointer d) { if (gtk_toggle_button_get_active(t)) tr_scope = GPOINTER_TO_INT(d); }
static void tr_all_toggled(GtkToggleButton *t, gpointer d) { if (gtk_toggle_button_get_active(t)) tr_all = GPOINTER_TO_INT(d); }

static void transpose_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    int code = tr_scope * 100 + tr_all * 10 + GPOINTER_TO_INT(d);   /* scope*100 + all*10 + op */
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

/* a row of joined toggle buttons, one of them on */
static GtkWidget *choice(const char *const *labels, const char *const *tips, int n, int on, GCallback cb)
{
    GtkWidget *h = linked();
    GtkWidget *first = NULL;
    for (int i = 0; i < n; i++) {
        GtkWidget *t = gtk_toggle_button_new_with_label(labels[i]);
        if (tips) gtk_widget_set_tooltip_text(t, tips[i]);
        if (first) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(t), GTK_TOGGLE_BUTTON(first));
        else first = t;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t), i == on);
        g_signal_connect(t, "toggled", cb, GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(h), t);
    }
    return h;
}

static GtkWidget *transps_panel(void)
{
    GtkWidget *b = vbox(10);
    gtk_widget_set_margin_top(b, 4);
    GtkWidget *w = section(b, "WHERE", NULL);
    static const char *SC[4] = {"Track", "Pattern", "Song", "Block"};
    static const char *ST[4] = {"The track under the cursor", "The patterns shown (all the channels)",
                                "Every pattern in the song", "The marked block (Alt+Down in the pattern)"};
    gtk_box_append(GTK_BOX(w), choice(SC, ST, 4, tr_scope, G_CALLBACK(tr_scope_toggled)));
    GtkWidget *wh = section(b, "WHICH NOTES", NULL);
    static const char *AL[2] = {"The current instrument's", "All"};
    static const char *AT[2] = {"Only notes played with the current instrument (on the DMA track: the current DIGIDRUMS sample)",
                                "Every note"};
    gtk_box_append(GTK_BOX(wh), choice(AL, AT, 2, tr_all ? 1 : 0, G_CALLBACK(tr_all_toggled)));
    /* (the choice's index is the "all" flag: 0 the instrument's, 1 all) */
    GtkWidget *d = section(b, "DO", "The F1/F2 (semitones) and F7/F8 keys do the same with Shift, Ctrl or Alt");
    GtkWidget *h = hbox(12);
    GtkWidget *pt = linked();
    static const char *OPS[6] = {"Semitone ↑", "Semitone ↓", "Octave ↑", "Octave ↓", "Louder", "Quieter"};
    static const char *TIPS[6] = {"A semitone up", "A semitone down", "An octave up", "An octave down",
                                  "One volume step louder", "One volume step quieter"};
    for (int o = 0; o < 4; o++)
        gtk_box_append(GTK_BOX(pt), flat_button(OPS[o], TIPS[o], G_CALLBACK(transpose_clicked), GINT_TO_POINTER(o)));
    GtkWidget *vl = linked();
    for (int o = 4; o < 6; o++)
        gtk_box_append(GTK_BOX(vl), flat_button(OPS[o], TIPS[o], G_CALLBACK(transpose_clicked), GINT_TO_POINTER(o)));
    gtk_box_append(GTK_BOX(h), pt);
    gtk_box_append(GTK_BOX(h), vl);
    gtk_box_append(GTK_BOX(d), h);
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
    GtkWidget *b = hbox(24);
    gtk_widget_set_margin_top(b, 4);

    /* instruments: copy one, or swap one for another in the notes */
    GtkWidget *left = vbox(10);
    GtkWidget *ins = section(left, "INSTRUMENTS", NULL);
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 6);
    gtk_grid_attach(GTK_GRID(g), small_label("From"), 0, 0, 1, 1);
    remap_inst = hexfield_new(2, 1, 32, remap_field, NULL);
    gtk_grid_attach(GTK_GRID(g), remap_inst, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g), small_label("To"), 2, 0, 1, 1);
    remap_dest = hexfield_new(2, 1, 32, remap_field, (gpointer)1);
    gtk_grid_attach(GTK_GRID(g), remap_dest, 3, 0, 1, 1);
    gtk_box_append(GTK_BOX(ins), g);
    GtkWidget *cp = flat_button("Copy instrument From → To", "Instrument To becomes a copy of instrument From",
                                G_CALLBACK(copy_clicked), NULL);
    gtk_widget_set_halign(cp, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(ins), cp);
    GtkWidget *rm = section(left, "IN THE NOTES, REPLACE From → To IN THE", NULL);
    GtkWidget *sc = hbox(0);
    gtk_widget_add_css_class(sc, "linked");
    static const char *SC[4] = {"Track", "Pattern", "Song", "Block"};
    static const char *ST[4] = {"The track under the cursor", "The patterns shown (all the channels)",
                                "Every pattern in the song", "The marked block"};
    for (int i = 0; i < 4; i++)
        gtk_box_append(GTK_BOX(sc), flat_button(SC[i], ST[i], G_CALLBACK(remap_clicked), GINT_TO_POINTER(i)));
    gtk_box_append(GTK_BOX(rm), sc);
    GtkWidget *len = section(left, "ROW SPACING", "The pattern under the cursor, at double or half speed");
    GtkWidget *es = hbox(0);
    gtk_widget_add_css_class(es, "linked");
    gtk_widget_set_halign(es, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(es), flat_button("Expand", "A blank row after every row: the first half spreads over the whole pattern (the second half is lost)", G_CALLBACK(expand_clicked), NULL));
    gtk_box_append(GTK_BOX(es), flat_button("Shrink", "Every second row dropped: the pattern squeezed into its first half (the rest left blank)", G_CALLBACK(expand_clicked), (gpointer)1));
    gtk_box_append(GTK_BOX(len), es);
    gtk_box_append(GTK_BOX(b), left);

    /* pasting: how a paste meets what's there, and which columns cut and paste touch */
    GtkWidget *right = vbox(10);
    GtkWidget *pm = section(right, "WHEN PASTING", NULL);
    static const char *PM[3] = {"Overwrite", "Overlay", "Underlay"};
    static const char *PD[3] = {"replace what's there",
                                "lay the clipboard over it: a row with a note replaces the row, "
                                "otherwise only what the clipboard has is written",
                                "slip the clipboard under it: rows with a note are kept, "
                                "otherwise only the empty fields are filled"};
    g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    for (int i = 0; i < 3; i++) {
        paste[i] = gtk_check_button_new_with_label(PM[i]);
        gtk_widget_set_valign(paste[i], GTK_ALIGN_START);
        if (i)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(paste[i]), GTK_CHECK_BUTTON(paste[0]));
        g_signal_connect(paste[i], "toggled", G_CALLBACK(paste_toggled), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(g), paste[i], 0, i, 1, 1);
        GtkWidget *l = gtk_label_new(PD[i]);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 52);
        gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(l, "dim-label");
        gtk_widget_add_css_class(l, "caption");
        gtk_grid_attach(GTK_GRID(g), l, 1, i, 1, 1);
    }
    gtk_box_append(GTK_BOX(pm), g);
    GtkWidget *cols = section(right, "COLUMNS THAT CUT AND PASTE TOUCH",
                              "Lit columns are cleared by a cut and written by a paste (a copy always takes the "
                              "lot). On the DMA track the first three are note, sample and volume.");
    GtkWidget *mk = hbox(0);
    gtk_widget_add_css_class(mk, "linked");
    gtk_widget_set_halign(mk, GTK_ALIGN_START);
    static const char *MK[7] = {"Note", "Instr", "Vol", "Fx1", "Fx1 value", "Fx2", "Fx2 value"};
    static const char *MT[7] = {"The note", "The instrument (DMA: the sample)", "The volume",
                                "The first effect's letter", "The first effect's value",
                                "The second effect's letter", "The second effect's value"};
    for (int i = 0; i < 7; i++) {
        mask[i] = gtk_toggle_button_new_with_label(MK[i]);
        gtk_widget_set_tooltip_text(mask[i], MT[i]);
        g_signal_connect(mask[i], "toggled", G_CALLBACK(mask_toggled), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(mk), mask[i]);
    }
    gtk_box_append(GTK_BOX(mk), flat_button("All / none", "Every column, or none if they all were", G_CALLBACK(mask_all), NULL));
    gtk_box_append(GTK_BOX(cols), mk);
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
    static const char *L[4] = {"SNDH tune (.snd)", "Voice set (.myv)", "Song data (.mys)", "Instrument (.myi)"};
    static const char *ST[4] = {"The whole tune: what any SNDH player plays, and what maxYMiser and mymgtk open",
                                "All the instruments, sequences and samples, without the song",
                                "The patterns and song list, without the instruments", "The current instrument alone"};
    for (int save = 1; save >= 0; save--) {
        GtkWidget *c = vbox(4);
        gtk_box_append(GTK_BOX(c), section_title(save ? "Save" : "Load"));
        for (int k = 0; k < 4; k++) {
            GtkWidget *bt = flat_button(L[k], ST[k], save ? G_CALLBACK(save_clicked) : G_CALLBACK(load_clicked), GINT_TO_POINTER(k));
            gtk_box_append(GTK_BOX(c), bt);
        }
        if (save) {
            GtkWidget *opts = vbox(2);
            GtkWidget *t = gtk_check_button_new_with_label("Save the play time as its length");
            gtk_widget_set_tooltip_text(t, "The SNDH gets the Song tab's play time as its length: play the song to its end, stop, then save");
            g_signal_connect(t, "toggled", G_CALLBACK(time_toggled), NULL);
            GtkWidget *ice = gtk_check_button_new_with_label("Pack (ICE)");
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
    E->diskstatus = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(E->diskstatus), 0);
    gtk_label_set_ellipsize(GTK_LABEL(E->diskstatus), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(E->diskstatus, "monospace");
    gtk_box_append(GTK_BOX(b), E->diskstatus);
    return b;
}

/* ---------------------------------------------------------------- S.E.Ext. */
static int sample_slot(void) { return inst_panel_sample(); }

static GtkWidget *sample_start;

/* the sample editor's buttons (docs/re/samples.md): 0 quieter, 1 louder, 2 sign, 3 YMise, 4 trim, 5 reverse
 * (mymgtk's), 10 + MymTune */
static void sample_op(GtkButton *b, gpointer d)
{
    (void)b;
    int op = GPOINTER_TO_INT(d), i = sample_slot();
    ed_checkpoint(E);
    if (op == 0 || op == 1) mym_sample_amplify(E->song, i, op == 1);
    else if (op == 2) mym_sample_sign(E->song, i);
    else if (op == 3) mym_sample_ymise(E->song, i);
    else if (op == 4) mym_sample_trim(E->song, i);
    else if (op == 5) mym_sample_reverse(E->song, i);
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
 * sequence (the sequence editor's Sequence) */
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
        ed_status(E, "Morph needs Sequence and Target the same length, with a sequence between them");
        return;
    }
    ed_changed(E);
    ed_status(E, "Morphed %d sequence%s between %02X and %02X", n, n == 1 ? "" : "s", MIN(c, t), MAX(c, t));
}

static GtkWidget *seext_panel(void)
{
    GtkWidget *b = hbox(24);
    gtk_widget_set_margin_top(b, 4);
    GtkWidget *left = vbox(10);
    GtkWidget *gs = section(left, "SEQUENCE GENERATOR", "A ramp or waves between two values, written into the "
                            "sequence open in the SEQUENCE EDITOR");
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    gtk_grid_set_row_spacing(GTK_GRID(g), 4);
    static const char *F[3] = {"From", "To", "Waves"};
    static const char *TIP[3] = {"The low value", "The high value", "Up-and-down waves over the sequence's length (0: one ramp)"};
    for (int i = 0; i < 3; i++) {
        GtkWidget *h = i < 2 ? hexfield_new(4, 0, 0xFFFF, gen_field, GINT_TO_POINTER(i))
                             : hexfield_new(1, 0, 0xF, gen_field, GINT_TO_POINTER(i));
        gtk_widget_set_tooltip_text(h, TIP[i]);
        grid_row(g, i, F[i], h);
    }
    gtk_box_append(GTK_BOX(gs), g);
    GtkWidget *mk = linked();
    static const char *GL[4] = {"Write ↗", "Write ↘", "Add ↗", "Add ↘"};
    static const char *GT[4] = {"Replace the sequence: From rising to To", "Replace the sequence: To falling to From",
                                "Add to what the sequence holds: rising", "Add to what the sequence holds: falling"};
    for (int i = 0; i < 4; i++)               /* (code: add*2 + falling) */
        gtk_box_append(GTK_BOX(mk), flat_button(GL[i], GT[i], G_CALLBACK(gen_clicked), GINT_TO_POINTER(i)));
    gtk_box_append(GTK_BOX(gs), mk);
    GtkWidget *mo = section(left, "MORPH", "Fill the sequences numbered between Sequence and Target (in the SEQUENCE "
                            "EDITOR) with steps from one to the other");
    GtkWidget *m = flat_button("Morph Sequence → Target", "They must be the same length", G_CALLBACK(morph_clicked), NULL);
    gtk_widget_set_halign(m, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(mo), m);
    gtk_box_append(GTK_BOX(b), left);

    GtkWidget *right = vbox(10);
    GtkWidget *sm = section(right, "SAMPLE", "The DIGIDRUMS sample selected (under the instrument)");
    g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    gtk_grid_set_row_spacing(GTK_GRID(g), 4);
    GtkWidget *vol = linked();
    gtk_box_append(GTK_BOX(vol), flat_button("Quieter", "Divided by √2 (3 dB; maxYMiser's manual says 1.5)", G_CALLBACK(sample_op), GINT_TO_POINTER(0)));
    gtk_box_append(GTK_BOX(vol), flat_button("Louder", "Times √2 (3 dB), clipped", G_CALLBACK(sample_op), GINT_TO_POINTER(1)));
    grid_row(g, 0, "Volume", vol);
    static const char *T[3] = {"Fine", "Semitone", "Octave"};
    static const MymTune UP[3] = {TUNE_FINE_UP, TUNE_SEMI_UP, TUNE_OCT_UP};
    static const MymTune DOWN[3] = {TUNE_FINE_DOWN, TUNE_SEMI_DOWN, TUNE_OCT_DOWN};
    static const char *TT[2][3] = {{"Up an eighth of a semitone (shorter)", "Up a semitone (shorter)", "Up an octave (half the length)"},
                                   {"Down an eighth of a semitone (longer)", "Down a semitone (longer)", "Down an octave (twice the length, interpolated)"}};
    for (int down = 0; down < 2; down++) {
        GtkWidget *row = linked();
        for (int i = 0; i < 3; i++) {
            char t[24];
            g_snprintf(t, sizeof t, "%s %s", T[i], down ? "↓" : "↑");
            gtk_box_append(GTK_BOX(row), flat_button(t, TT[down][i], G_CALLBACK(sample_op),
                                                     GINT_TO_POINTER(10 + (down ? DOWN[i] : UP[i]))));
        }
        grid_row(g, 1 + down, down ? "" : "Pitch", row);
    }
    GtkWidget *other = linked();
    gtk_box_append(GTK_BOX(other), flat_button("Like a YM digidrum", "Reduce it to the 16 levels a YM digidrum plays (maxYMiser's YMise)", G_CALLBACK(sample_op), GINT_TO_POINTER(3)));
    gtk_box_append(GTK_BOX(other), flat_button("Signed ↔ unsigned", "Convert between signed and unsigned 8-bit (for a sample loaded in the other form)", G_CALLBACK(sample_op), GINT_TO_POINTER(2)));
    grid_row(g, 3, "Convert", other);
    GtkWidget *ed = linked();
    gtk_box_append(GTK_BOX(ed), flat_button("Trim silence", "Cut the near-silent bytes (within ±2 of 0) from its start and end", G_CALLBACK(sample_op), GINT_TO_POINTER(4)));
    gtk_box_append(GTK_BOX(ed), flat_button("Reverse", "Back to front", G_CALLBACK(sample_op), GINT_TO_POINTER(5)));
    grid_row(g, 4, "Edit", ed);
    sample_start = hexfield_new(4, 0, 0xFFFF, start_changed, NULL);
    gtk_widget_set_tooltip_text(sample_start, "Where the sample starts in its buffer: raising it trims the start (no data moves)");
    grid_row(g, 5, "Start", sample_start);
    gtk_box_append(GTK_BOX(sm), g);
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
    gtk_button_set_label(GTK_BUTTON(modebtn), s->state[ST_JAM] ? "Jam mode" : "Normal mode");
    for (int t = 0; t < MYM_TRACKS; t++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->mutes[t]), (s->state[ST_MUTES] >> t) & 1);
    zap_update(NULL, NULL);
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
        {"config", "Config", "Playback following, timer effects, STe DMA sound, MIDI, defaults (Ctrl+C)", config_panel},
        {"transps", "Transpose", "Notes up or down, louder or quieter (Ctrl+T)", transps_panel},
        {"advedit", "Adv. Edit", "Copy and replace instruments, row spacing, how pasting works (Ctrl+A)", advedit_panel},
        {"seext", "Seq/Sample", "Generate and morph sequences; change the DIGIDRUMS sample (Ctrl+E)", seext_panel},
        {"zap", "Zap/Pack", "Clear the song or the instruments; tidy up patterns and sequences", zap_panel},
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
