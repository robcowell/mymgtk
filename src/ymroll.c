/* ymonkey: the piano roll of the selected clip. Its pattern as notes (roll.h): click to add one (drag to set
 * its length), drag a note to move it, drag its right edge to resize it, right-click or Delete to remove it.
 * Each edit writes the pattern back, which changes every clip that plays it. The keys on the left and the
 * computer keyboard (two rows, as in trackers) or a MIDI controller play notes; with step entry on they're
 * written at the step cursor. The drums lane shows a row per sample instead of pitches. */
#include <string.h>

#include "midi.h"
#include "ym.h"

#define KEYW 64
#define RULERH 18
#define EDGE 5
#define LO_NOTE 24                    /* C-1 */
#define HI_NOTE 107                   /* B-7 */
#define NPITCH (HI_NOTE - LO_NOTE + 1)
#define DMA_NOTE 60                   /* a sample plays at its own rate on C-4 */

static GtkWidget *stack, *grid, *infolabel, *emptylabel;
static GtkDropDown *instdrop, *lengthdrop, *effectdrop, *voldrop;
static GtkStringList *instlist;
static GtkSpinButton *octavespin;
static GtkToggleButton *stepbutton;
static GtkScrolledWindow *scroller;
static bool syncing;

static int rolltrack = -1, rollpos = -1, rollpatt = -1, rollrows = MYM_ROWS;
static Roll roll;
static int selnote = -1;
static int colpx = 16;
static int curinst = 1;
static const int lengths[] = { 1, 2, 4, 8, 16 };
static int notelen = 4;
static int cursorrow;
static int playrow = -1;

static bool drums(void) { return rolltrack == 3; }
static int pitchh(void) { return drums() ? 24 : 11; }
static int npitch(void) { return drums() ? MYM_SAMPLES : NPITCH; }

/* the effect menu: none, the glides, the chords, and anything else a note has (set in mymgtk) */
#define FX_ITEMS (1 + GLIDE_KINDS + CHORD_KINDS + 1)
static void fx_item(int i, RollFx *fx, int *kind)
{
    if (i == 0) { *fx = RFX_NONE; *kind = 0; }
    else if (i <= GLIDE_KINDS) { *fx = RFX_GLIDE; *kind = i - 1; }
    else if (i <= GLIDE_KINDS + CHORD_KINDS) { *fx = RFX_CHORD; *kind = i - 1 - GLIDE_KINDS; }
    else { *fx = RFX_OTHER; *kind = -1; }
}
static int fx_index(const RollNote *n)
{
    int kind;
    RollFx f = roll_fx(n, &kind);
    if (f == RFX_NONE) return 0;
    if (f == RFX_GLIDE && kind >= 0) return 1 + kind;
    if (f == RFX_CHORD && kind >= 0) return 1 + GLIDE_KINDS + kind;
    return FX_ITEMS - 1;
}

/* the volume menu: the volume column (an attenuation; 0: as the instrument plays) */
static const uint8_t vols[] = { 0, MYM_VOL_ZERO, 2, 4, 6, 9 };
static int vol_index(uint8_t v)
{
    for (size_t i = 0; i < G_N_ELEMENTS(vols); i++) if (vols[i] == v) return (int)i;
    return 0;
}

/* ---------------------------------------------------------------- geometry */
static int pitch_of(int note) { return drums() ? note : HI_NOTE - note; }       /* (drums: the sample, 0-7) */
static double y_of(int pitch) { return RULERH + pitch * pitchh(); }
static int note_pitch(const RollNote *n) { return drums() ? (n->row[DROW_SAMPLE1] ? n->row[DROW_SAMPLE1] - 1 : 0) : pitch_of(n->row[ROW_NOTE]); }

static int row_at(double x)
{
    int r = (int)((x - KEYW) / colpx);
    return CLAMP(r, 0, MYM_ROWS - 1);
}

static int pitch_at(double y)
{
    int p = (int)((y - RULERH) / pitchh());
    return CLAMP(p, 0, npitch() - 1);
}

static bool in_keys(double x) { return x - gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(scroller)) < KEYW; }
static bool in_ruler(double y) { return y - gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(scroller)) < RULERH; }

static int hit_note(double x, double y, bool *edge)
{
    int p = pitch_at(y);
    for (int i = 0; i < roll.nnotes; i++) {
        const RollNote *n = &roll.notes[i];
        if (note_pitch(n) != p) continue;
        double x0 = KEYW + n->start * colpx, x1 = x0 + n->len * colpx;
        if (x >= x0 && x < x1) {
            if (edge) *edge = !drums() && x >= x1 - EDGE;
            return i;
        }
    }
    return -1;
}

static void set_size(void)
{
    gtk_widget_set_size_request(grid, KEYW + MYM_ROWS * colpx + 8, RULERH + npitch() * pitchh() + 4);
}

/* (samples 1-4 are the kit the STe switch makes: starter.c) */
static const char *const drum_names[MYM_SAMPLES] = { "1 Kick", "2 Snare", "3 Closed hat", "4 Open hat", "Sample 5",
                                                    "Sample 6", "Sample 7", "Sample 8" };

static void pitch_name(int pitch, char *buf, size_t n)
{
    if (drums()) { g_strlcpy(buf, drum_names[pitch], n); return; }
    char t[4];
    mym_note_text(HI_NOTE - pitch, t);
    g_strlcpy(buf, t, n);
}

/* ---------------------------------------------------------------- sound */
static int jamtrack(void) { return rolltrack >= 0 && rolltrack < 3 ? rolltrack : drums() ? 3 : 0; }

static void preview_pitch(int pitch, int inst)
{
    if (drums()) ym_jam(DMA_NOTE, pitch + 1, 3);
    else ym_jam(HI_NOTE - pitch, inst ? inst : curinst, jamtrack());
}

static void preview_stop(void) { ym_jam_off(jamtrack()); }

/* ---------------------------------------------------------------- the toolbar */
static void describe(void)
{
    if (rollpatt < 0) return;
    char buf[256];
    int uses = arr_uses(ym_song, rollpatt);
    const char *shared = uses > 1 ? " · its pattern plays more than once: edits change every copy" : "";
    if (selnote < 0 || selnote >= roll.nnotes) {
        g_snprintf(buf, sizeof buf, "%s, position %d: %d notes%s", ym_lane_name(rolltrack), rollpos + 1, roll.nnotes, shared);
    } else {
        const RollNote *n = &roll.notes[selnote];
        char p[16];
        pitch_name(note_pitch(n), p, sizeof p);
        if (drums())
            g_snprintf(buf, sizeof buf, "%s on row %d%s", p, n->start + 1, shared);
        else
            g_snprintf(buf, sizeof buf, "%s on row %d, %d rows long, instrument %d%s", p, n->start + 1, n->len,
                       roll_instrument(&roll, selnote), shared);
    }
    gtk_label_set_text(GTK_LABEL(infolabel), buf);
}

static void sync_toolbar(void)
{
    syncing = true;
    bool sel = selnote >= 0 && selnote < roll.nnotes;
    if (sel && !drums()) {
        int i = roll_instrument(&roll, selnote);
        if (i) curinst = i;
        gtk_drop_down_set_selected(effectdrop, (guint)fx_index(&roll.notes[selnote]));
        gtk_drop_down_set_selected(voldrop, (guint)vol_index(roll.notes[selnote].row[ROW_VOL]));
    }
    if (curinst >= 1 && curinst <= MYM_INSTRUMENTS) gtk_drop_down_set_selected(instdrop, (guint)(curinst - 1));
    gtk_widget_set_sensitive(GTK_WIDGET(instdrop), !drums());
    gtk_widget_set_sensitive(GTK_WIDGET(effectdrop), !drums() && sel);
    gtk_widget_set_sensitive(GTK_WIDGET(voldrop), !drums() && sel);
    syncing = false;
}

void roll_view_instruments_changed(void)
{
    syncing = true;
    guint n = g_list_model_get_n_items(G_LIST_MODEL(instlist));
    const char *names[MYM_INSTRUMENTS + 1];
    char *own[MYM_INSTRUMENTS];
    for (int i = 0; i < MYM_INSTRUMENTS; i++) {
        const uint8_t *in = mym_inst(ym_song, i + 1);
        char name[IN_NAMELEN + 1];
        memcpy(name, in, IN_NAMELEN);
        name[IN_NAMELEN] = 0;
        own[i] = g_strdup_printf("%d  %s", i + 1, name[0] ? name : "(empty)");
        names[i] = own[i];
    }
    names[MYM_INSTRUMENTS] = NULL;
    gtk_string_list_splice(instlist, 0, n, names);
    for (int i = 0; i < MYM_INSTRUMENTS; i++) g_free(own[i]);
    syncing = false;
    sync_toolbar();
}

void roll_view_set_instrument(int inst)
{
    if (inst < 1 || inst > MYM_INSTRUMENTS) return;
    curinst = inst;
    sync_toolbar();
}

int roll_view_instrument(void) { return curinst; }

/* ---------------------------------------------------------------- showing a clip */
static void read_roll(void)
{
    if (rollpatt < 0) { roll.nnotes = 0; return; }
    if (drums()) roll_read_dma(ym_song, rollpatt, &roll);
    else roll_read(ym_song, rollpatt, &roll);
    if (selnote >= roll.nnotes) selnote = -1;
}

static gboolean scroll_to_notes(gpointer data)
{
    (void)data;
    if (drums() || rollpatt < 0) return G_SOURCE_REMOVE;
    int lo = HI_NOTE, hi = LO_NOTE;
    for (int i = 0; i < roll.nnotes; i++) {
        lo = MIN(lo, roll.notes[i].row[ROW_NOTE]);
        hi = MAX(hi, roll.notes[i].row[ROW_NOTE]);
    }
    if (!roll.nnotes) lo = hi = 12 * (int)gtk_spin_button_get_value(octavespin) + 18;
    GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(scroller);
    double mid = y_of(pitch_of((lo + hi) / 2)) - gtk_adjustment_get_page_size(a) / 2;
    gtk_adjustment_set_value(a, mid);
    return G_SOURCE_REMOVE;
}

void roll_view_show(int track, int pos)
{
    bool same = track == rolltrack && pos == rollpos;
    rolltrack = track;
    rollpos = pos;
    int c = track >= 0 && pos >= 0 && pos < arr_length(ym_song) ? ym_song->songlist[pos][track] : MYM_PAT_EMPTY;
    rollpatt = c < MYM_REAL_PATTERNS ? c : -1;
    if (!same) { selnote = -1; cursorrow = 0; }
    if (rollpatt < 0) {
        gtk_label_set_text(GTK_LABEL(emptylabel), track < 0 ? "Choose a clip above to see its notes."
                                                            : "No clip here: double-click the lane above, or press "
                                                              "Enter there, to start one.");
        gtk_stack_set_visible_child_name(GTK_STACK(stack), "empty");
        return;
    }
    rollrows = arr_rows(ym_song, pos);
    read_roll();
    set_size();
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "roll");
    sync_toolbar();
    describe();
    gtk_widget_queue_draw(grid);
    if (!same) g_idle_add(scroll_to_notes, NULL);
}

void roll_view_refresh(void)
{
    if (rolltrack >= ym_lanes()) rolltrack = -1;
    int t = rolltrack, p = rollpos;
    rolltrack = t;
    roll_view_show(t, p);
}

void roll_view_tick(int pos, int row, bool playing)
{
    int r = playing && pos == rollpos ? row : -1;
    if (r == playrow) return;
    playrow = r;
    gtk_widget_queue_draw(grid);
}

/* the roll back into the pattern: an undo step */
static void commit(void)
{
    if (rollpatt < 0) return;
    int keep = selnote >= 0 && selnote < roll.nnotes ? roll.notes[selnote].start : -1;
    ym_begin();
    if (drums()) roll_write_dma(ym_song, rollpatt, &roll);
    else roll_write(ym_song, rollpatt, &roll);
    ym_edited();                             /* (reads the roll back) */
    selnote = keep >= 0 ? roll_note_at(&roll, keep, -1) : -1;
    if (selnote >= 0 && roll.notes[selnote].start != keep) selnote = -1;
    sync_toolbar();
    describe();
    gtk_widget_queue_draw(grid);
}

/* ---------------------------------------------------------------- drawing */
static bool is_black(int note) { int k = note % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

static void draw_grid(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area; (void)data; (void)height;
    if (rollpatt < 0) return;
    GdkRGBA fg;
    gtk_widget_get_color(grid, &fg);
    double sx = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(scroller));
    double sy = gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(scroller));
    int np = npitch(), ph = pitchh();
    PangoLayout *pl = gtk_widget_create_pango_layout(grid, "");
    PangoFontDescription *small = pango_font_description_from_string("Sans 7");
    pango_layout_set_font_description(pl, small);

    /* pitch bands, rows, beats and bars; rows past a B break dimmed */
    for (int p = 0; p < np; p++) {
        bool black = !drums() && is_black(HI_NOTE - p);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, black ? 0.07 : (p & 1) && drums() ? 0.05 : 0.02);
        cairo_rectangle(cr, KEYW, y_of(p), width, ph);
        cairo_fill(cr);
        if (!drums() && (HI_NOTE - p) % 12 == 0) {
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.12);
            cairo_rectangle(cr, KEYW, y_of(p) + ph - 1, width, 1);
            cairo_fill(cr);
        }
    }
    for (int r = 0; r <= MYM_ROWS; r++) {
        double a = r % 16 == 0 ? 0.30 : r % 4 == 0 ? 0.15 : 0.05;
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, a);
        cairo_rectangle(cr, KEYW + r * colpx, RULERH, 1, np * ph);
        cairo_fill(cr);
    }
    if (rollrows < MYM_ROWS) {
        cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
        cairo_rectangle(cr, KEYW + rollrows * colpx, RULERH, (MYM_ROWS - rollrows) * colpx, np * ph);
        cairo_fill(cr);
    }
    /* notes */
    for (int i = 0; i < roll.nnotes; i++) {
        const RollNote *n = &roll.notes[i];
        int inst = drums() ? n->row[DROW_SAMPLE1] : roll_instrument(&roll, i);
        const double *col = ym_palette[inst % 8];
        double x = KEYW + n->start * colpx, y = y_of(note_pitch(n));
        double w = n->len * colpx - 1;
        cairo_set_source_rgba(cr, col[0], col[1], col[2], n->start >= rollrows ? 0.4 : 1);
        cairo_rectangle(cr, x + 1, y + 1, MAX(w - 1, 3), ph - 2);
        cairo_fill(cr);
        if (i == selnote) {
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.95);
            cairo_set_line_width(cr, 2);
            cairo_rectangle(cr, x + 1, y + 1, MAX(w - 1, 3), ph - 2);
            cairo_stroke(cr);
        }
        int kind;
        RollFx fx = drums() ? RFX_NONE : roll_fx(n, &kind);
        if (fx != RFX_NONE && w > 10) {
            cairo_set_source_rgba(cr, 0.1, 0.1, 0.15, 0.9);
            cairo_move_to(cr, x + 3, y);
            pango_layout_set_text(pl, fx == RFX_GLIDE ? "↗" : fx == RFX_CHORD ? "♫" : "•", -1);
            pango_cairo_show_layout(cr, pl);
        }
    }
    /* the step cursor and the playhead */
    if (gtk_toggle_button_get_active(stepbutton)) {
        cairo_set_source_rgba(cr, 0.3, 0.55, 1.0, 0.9);
        cairo_rectangle(cr, KEYW + cursorrow * colpx - 1, RULERH, 2, np * ph);
        cairo_fill(cr);
    }
    if (playrow >= 0) {
        cairo_set_source_rgba(cr, 0.9, 0.3, 0.25, 0.9);
        cairo_rectangle(cr, KEYW + playrow * colpx, RULERH, 2, np * ph);
        cairo_fill(cr);
    }
    /* the ruler (fixed at the top): bars and beats */
    cairo_set_source_rgba(cr, 0.13, 0.13, 0.15, 1);
    GdkRGBA bg;
    (void)bg;
    cairo_rectangle(cr, KEYW + sx, sy, width, RULERH);
    cairo_set_source_rgba(cr, fg.red * 0.15 + 0.12, fg.green * 0.15 + 0.12, fg.blue * 0.15 + 0.13, 1);
    cairo_fill(cr);
    for (int r = 0; r < MYM_ROWS; r += 4) {
        char b[8];
        g_snprintf(b, sizeof b, r % 16 ? "%d.%d" : "%d", r / 16 + 1, r % 16 / 4 + 1);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, r % 16 ? 0.4 : 0.8);
        cairo_move_to(cr, KEYW + r * colpx + 2, sy + 2);
        pango_layout_set_text(pl, b, -1);
        pango_cairo_show_layout(cr, pl);
    }
    if (gtk_toggle_button_get_active(stepbutton)) {
        cairo_set_source_rgba(cr, 0.3, 0.55, 1.0, 0.9);
        double cx = KEYW + cursorrow * colpx;
        cairo_move_to(cr, cx - 5, sy + RULERH - 7);
        cairo_line_to(cr, cx + 5, sy + RULERH - 7);
        cairo_line_to(cr, cx, sy + RULERH);
        cairo_close_path(cr);
        cairo_fill(cr);
    }
    /* the keys (fixed at the left) */
    for (int p = 0; p < np; p++) {
        bool black = !drums() && is_black(HI_NOTE - p);
        double y = y_of(p);
        if (black) cairo_set_source_rgba(cr, 0.15, 0.15, 0.17, 1);
        else cairo_set_source_rgba(cr, 0.92, 0.92, 0.9, 1);
        cairo_rectangle(cr, sx, y, KEYW - 2, ph - 1);
        cairo_fill(cr);
        if (drums() || (HI_NOTE - p) % 12 == 0) {
            char b[16];
            pitch_name(p, b, sizeof b);
            cairo_set_source_rgba(cr, 0.2, 0.2, 0.25, 1);
            cairo_move_to(cr, sx + 4, y + (ph - 10) / 2.0);
            pango_layout_set_text(pl, b, -1);
            pango_cairo_show_layout(cr, pl);
        }
    }
    cairo_set_source_rgba(cr, 0.2, 0.2, 0.22, 1);
    cairo_rectangle(cr, sx, sy, KEYW, RULERH);
    cairo_fill(cr);
    pango_font_description_free(small);
    g_object_unref(pl);
}

/* ---------------------------------------------------------------- the mouse */
enum { DRAG_NONE, DRAG_NEW, DRAG_MOVE, DRAG_RESIZE };
static int dragmode;
static bool dragmoved;
static RollNote dragorig;
static int dragrow0, dragpitch0;

static void set_note_pitch(RollNote *n, int pitch)
{
    if (drums()) {
        n->row[DROW_SAMPLE1] = (uint8_t)(pitch + 1);
        if (!n->row[DROW_NOTE1]) n->row[DROW_NOTE1] = DMA_NOTE;
    } else
        n->row[ROW_NOTE] = (uint8_t)(HI_NOTE - pitch);
}

static void on_drag_begin(GtkGestureDrag *g, double x, double y, gpointer data)
{
    (void)data;
    int button = (int)gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    gtk_widget_grab_focus(grid);
    dragmode = DRAG_NONE;
    dragmoved = false;
    if (rollpatt < 0) return;
    if (in_ruler(y)) {
        if (!in_keys(x)) {
            cursorrow = MIN(row_at(x + colpx / 2.0), rollrows);
            gtk_widget_queue_draw(grid);
        }
        return;
    }
    if (in_keys(x)) {
        preview_pitch(pitch_at(y), curinst);
        return;
    }
    bool edge = false;
    int i = hit_note(x, y, &edge);
    if (button == GDK_BUTTON_SECONDARY) {
        if (i >= 0) {
            roll_remove(&roll, i);
            selnote = -1;
            commit();
        }
        return;
    }
    if (i >= 0) {
        selnote = i;
        dragmode = edge ? DRAG_RESIZE : DRAG_MOVE;
        preview_pitch(note_pitch(&roll.notes[i]), roll_instrument(&roll, i));
    } else {
        int row = row_at(x);
        if (row >= rollrows) return;
        int len = drums() ? 1 : notelen;
        int pitch = pitch_at(y);
        i = drums() ? roll_add(&roll, row, 1, DMA_NOTE, pitch + 1) : roll_add(&roll, row, len, HI_NOTE - pitch, curinst);
        if (i < 0) return;
        if (drums()) roll.notes[i].row[DROW_SAMPLE1] = (uint8_t)(pitch + 1);
        if (!drums() && roll.notes[i].start + roll.notes[i].len > rollrows) roll.notes[i].len = rollrows - roll.notes[i].start;
        selnote = i;
        dragmode = DRAG_NEW;
        preview_pitch(pitch, curinst);
    }
    dragorig = roll.notes[selnote];
    dragrow0 = row_at(x);
    dragpitch0 = pitch_at(y);
    sync_toolbar();
    describe();
    gtk_widget_queue_draw(grid);
}

static void on_drag_update(GtkGestureDrag *g, double dx, double dy, gpointer data)
{
    (void)data;
    if (dragmode == DRAG_NONE || selnote < 0) return;
    double sx, sy;
    gtk_gesture_drag_get_start_point(g, &sx, &sy);
    RollNote *n = &roll.notes[selnote];
    int drow = row_at(sx + dx) - dragrow0, dpitch = pitch_at(sy + dy) - dragpitch0;
    if (dragmode == DRAG_MOVE) {
        int start = CLAMP(dragorig.start + drow, 0, rollrows - 1);
        int pitch = CLAMP(note_pitch(&dragorig) + dpitch, 0, npitch() - 1);
        if (start != n->start || pitch != note_pitch(n)) {
            if (pitch != note_pitch(n)) preview_pitch(pitch, roll_instrument(&roll, selnote));
            dragmoved = true;
        }
        n->start = start;
        set_note_pitch(n, pitch);
        n->len = drums() ? 1 : MIN(dragorig.len, rollrows - start);
    } else {
        int len = drums() ? 1 : CLAMP(dragorig.len + drow, 1, rollrows - n->start);
        if (len != n->len) dragmoved = true;
        n->len = len;
    }
    describe();
    gtk_widget_queue_draw(grid);
}

static void on_drag_end(GtkGestureDrag *g, double dx, double dy, gpointer data)
{
    (void)g; (void)dx; (void)dy; (void)data;
    int mode = dragmode;
    preview_stop();
    dragmode = DRAG_NONE;
    if (mode == DRAG_NEW || ((mode == DRAG_MOVE || mode == DRAG_RESIZE) && dragmoved)) {
        if (mode != DRAG_MOVE && selnote >= 0 && !drums()) notelen = roll.notes[selnote].len;
        if (mode == DRAG_MOVE && selnote >= 0) {
            /* a moved note replaces one starting on its new row */
            RollNote moved = roll.notes[selnote];
            roll_remove(&roll, selnote);
            for (int i = 0; i < roll.nnotes; i++)
                if (roll.notes[i].start == moved.start) { roll_remove(&roll, i); break; }
            roll.notes[roll.nnotes++] = moved;
            roll_sort(&roll);
            selnote = roll_note_at(&roll, moved.start, -1);
        }
        commit();
    }
    if (selnote >= 0 && selnote < roll.nnotes) {
        cursorrow = MIN(roll.notes[selnote].start + roll.notes[selnote].len, rollrows);
        gtk_widget_queue_draw(grid);
    }
}

/* ---------------------------------------------------------------- playing notes */
static unsigned held[16];
static int nheld;

/* a note played (MYM note number), from a key (id) or MIDI */
static void note_on(unsigned id, int note)
{
    for (int i = 0; i < nheld; i++) if (held[i] == id) return;     /* (key repeat) */
    if (nheld < (int)G_N_ELEMENTS(held)) held[nheld++] = id;
    if (drums()) {
        int s = CLAMP(note - 60, 0, MYM_SAMPLES - 1);      /* C-4 upwards: the samples */
        ym_jam(DMA_NOTE, s + 1, 3);
        note = s;
    } else
        ym_jam(note, curinst, jamtrack());
    if (rollpatt < 0 || !gtk_toggle_button_get_active(stepbutton) || nheld > 1) return;
    if (cursorrow >= rollrows) {
        ym_toast("The step cursor is at the end of the clip: click the ruler to move it");
        return;
    }
    int len = drums() ? 1 : MIN(notelen, rollrows - cursorrow);
    int i = drums() ? roll_add(&roll, cursorrow, 1, DMA_NOTE, note + 1) : roll_add(&roll, cursorrow, len, note, curinst);
    if (i < 0) return;
    selnote = i;
    cursorrow += len;
    commit();
}

static void note_off(unsigned id)
{
    for (int i = 0; i < nheld; i++)
        if (held[i] == id) {
            held[i] = held[--nheld];
            if (!nheld) preview_stop();
            break;
        }
}

void roll_view_release_all(void)
{
    if (nheld) preview_stop();
    nheld = 0;
}

void roll_view_midi_note(int note, int velocity)
{
    unsigned id = 0x10000u + (unsigned)note;
    if (velocity) { if (note >= 12 && note <= 127) note_on(id, note); }
    else note_off(id);
}

/* the note keys: two rows, as in trackers (Z = C of the octave, Q = the octave above) */
static int note_key(unsigned key)
{
    static const char low[] = "zsxdcvgbhnjm,l.;/", high[] = "q2w3er5t6y7ui9o0p";
    const char *p;
    int oct = (int)gtk_spin_button_get_value(octavespin);
    if (!key || key > 127) return -1;
    if ((p = strchr(low, (int)key))) return 12 * (oct + 1) + (int)(p - low);
    if ((p = strchr(high, (int)key))) return 12 * (oct + 2) + (int)(p - high);
    return -1;
}

/* the key without Shift, so note keys work the same with Shift held and on any layout level */
static unsigned raw_key(GtkEventControllerKey *c, guint keyval, guint keycode)
{
    GdkEvent *ev = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(c));
    guint layout = ev ? gdk_key_event_get_layout(ev) : 0;
    GdkKeymapKey *keys;
    guint *vals;
    int n;
    if (gdk_display_map_keycode(gtk_widget_get_display(grid), keycode, &keys, &vals, &n)) {
        for (int i = 0; i < n; i++)
            if ((guint)keys[i].group == layout && keys[i].level == 0) { keyval = vals[i]; break; }
        g_free(keys);
        g_free(vals);
    }
    keyval = gdk_keyval_to_lower(keyval);
    return keyval < 256 ? keyval : 0;
}

static void on_key_released(GtkEventControllerKey *c, guint keyval, guint keycode, GdkModifierType s, gpointer d)
{
    (void)s; (void)d;
    unsigned raw = raw_key(c, keyval, keycode);
    if (raw) note_off(raw);
}

static gboolean on_key(GtkEventControllerKey *c, guint keyval, guint keycode, GdkModifierType state, gpointer d)
{
    (void)d;
    bool shift = state & GDK_SHIFT_MASK, ctrl = state & GDK_CONTROL_MASK;
    if (!(state & (GDK_CONTROL_MASK | GDK_ALT_MASK))) {
        unsigned raw = raw_key(c, keyval, keycode);
        int note = raw ? note_key(raw) : -1;
        if (note >= 0) {
            if (note <= MYM_NOTE_MAX) note_on(raw, note);
            return TRUE;
        }
    }
    switch (keyval) {
    case GDK_KEY_space:
        if (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SHIFT_MASK)) return FALSE;
        if (ym_playing()) ym_stop();
        else ym_play_from(0);
        return TRUE;
    case GDK_KEY_Page_Up:
    case GDK_KEY_Page_Down:
        gtk_spin_button_set_value(octavespin, gtk_spin_button_get_value(octavespin) + (keyval == GDK_KEY_Page_Up ? 1 : -1));
        return TRUE;
    case GDK_KEY_Escape:
        if (selnote < 0) return FALSE;
        selnote = -1;
        sync_toolbar();
        describe();
        gtk_widget_queue_draw(grid);
        return TRUE;
    }
    if (selnote < 0 || selnote >= roll.nnotes) {
        if (keyval == GDK_KEY_Left && cursorrow > 0) cursorrow--;
        else if (keyval == GDK_KEY_Right && cursorrow < rollrows) cursorrow++;
        else if (keyval == GDK_KEY_Home) cursorrow = 0;
        else return FALSE;
        gtk_widget_queue_draw(grid);
        return TRUE;
    }
    RollNote *n = &roll.notes[selnote];
    switch (keyval) {
    case GDK_KEY_Delete:
    case GDK_KEY_BackSpace:
        roll_remove(&roll, selnote);
        selnote = -1;
        commit();
        return TRUE;
    case GDK_KEY_Up:
    case GDK_KEY_Down: {
        int p = note_pitch(n) + (keyval == GDK_KEY_Up ? -1 : 1) * (shift && !drums() ? 12 : 1);
        if (p < 0 || p >= npitch()) return TRUE;
        set_note_pitch(n, p);
        preview_pitch(p, roll_instrument(&roll, selnote));
        commit();
        preview_stop();
        return TRUE;
    }
    case GDK_KEY_Left:
    case GDK_KEY_Right: {
        int dd = keyval == GDK_KEY_Right ? 1 : -1;
        if (ctrl && !drums()) {
            if (n->len + dd < 1 || n->start + n->len + dd > rollrows) return TRUE;
            n->len += dd;
        } else {
            int to = n->start + dd;
            if (to < 0 || to >= rollrows || roll_note_at(&roll, to, -1) >= 0) return TRUE;
            n->start = to;
            if (n->start + n->len > rollrows) n->len = rollrows - n->start;
        }
        commit();
        return TRUE;
    }
    }
    return FALSE;
}

static gboolean on_scroll(GtkEventControllerScroll *c, double dx, double dy, gpointer d)
{
    (void)dx; (void)d;
    if (!(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(c)) & GDK_CONTROL_MASK)) return FALSE;
    colpx = CLAMP(colpx + (dy < 0 ? 2 : -2), 6, 40);
    set_size();
    gtk_widget_queue_draw(grid);
    return TRUE;
}

static void on_scrolled(GtkAdjustment *a, gpointer d) { (void)a; (void)d; gtk_widget_queue_draw(grid); }

/* ---------------------------------------------------------------- the toolbar's controls */
static void on_inst(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (syncing) return;
    curinst = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(o)) + 1;
    sound_view_select(curinst);
    if (selnote >= 0 && selnote < roll.nnotes && !drums() && roll.notes[selnote].row[ROW_INST] != curinst) {
        roll.notes[selnote].row[ROW_INST] = (uint8_t)curinst;
        commit();
    }
}

static void on_effect(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (syncing || selnote < 0 || selnote >= roll.nnotes) return;
    RollFx fx;
    int kind;
    fx_item((int)gtk_drop_down_get_selected(GTK_DROP_DOWN(o)), &fx, &kind);
    if (fx == RFX_OTHER) return;
    roll_set_fx(&roll.notes[selnote], fx, kind);
    commit();
}

static void on_vol(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (syncing || selnote < 0 || selnote >= roll.nnotes) return;
    roll.notes[selnote].row[ROW_VOL] = vols[gtk_drop_down_get_selected(GTK_DROP_DOWN(o))];
    commit();
}

static void on_length(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    notelen = lengths[gtk_drop_down_get_selected(GTK_DROP_DOWN(o))];
}

static void on_step(GtkToggleButton *b, gpointer d)
{
    (void)b; (void)d;
    gtk_widget_queue_draw(grid);
    gtk_widget_grab_focus(grid);
}

static void new_clip_clicked(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    if (rolltrack < 0 || rollpos < 0) return;
    ym_begin();
    if (!arr_set_new(ym_song, rolltrack, rollpos)) { ym_cancel(); ym_toast("The song has no free patterns left"); return; }
    ym_edited();
    arrange_select(rolltrack, rollpos);
}

static GtkWidget *labelled(GtkWidget *box, const char *label, GtkWidget *w)
{
    GtkWidget *l = gtk_label_new(label);
    gtk_widget_add_css_class(l, "dim-label");
    gtk_box_append(GTK_BOX(box), l);
    gtk_box_append(GTK_BOX(box), w);
    return w;
}

GtkWidget *roll_view_new(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(bar, 10);
    gtk_widget_set_margin_end(bar, 10);
    gtk_widget_set_margin_top(bar, 6);
    gtk_widget_set_margin_bottom(bar, 6);
    instlist = gtk_string_list_new(NULL);
    instdrop = GTK_DROP_DOWN(gtk_drop_down_new(G_LIST_MODEL(instlist), NULL));
    gtk_widget_set_tooltip_text(GTK_WIDGET(instdrop), "The instrument new notes play with (and the selected note's)");
    g_signal_connect(instdrop, "notify::selected", G_CALLBACK(on_inst), NULL);
    labelled(bar, "Instrument", GTK_WIDGET(instdrop));
    lengthdrop = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
        (const char *[]){ "1 row (1/16)", "2 rows (1/8)", "4 rows (a beat)", "8 rows (half a bar)", "16 rows (a bar)", NULL }));
    gtk_drop_down_set_selected(lengthdrop, 2);
    gtk_widget_set_tooltip_text(GTK_WIDGET(lengthdrop), "How long new notes are (drag a note's right edge to change one)");
    g_signal_connect(lengthdrop, "notify::selected", G_CALLBACK(on_length), NULL);
    labelled(bar, "Length", GTK_WIDGET(lengthdrop));
    {
        const char *items[FX_ITEMS + 1];
        char *own[FX_ITEMS];
        int k = 0;
        own[k] = g_strdup("No effect");
        for (int i = 0; i < GLIDE_KINDS; i++) own[++k] = g_strdup_printf("Glide in, %s", roll_glide_names[i]);
        for (int i = 0; i < CHORD_KINDS; i++) own[++k] = g_strdup_printf("%s chord", roll_chord_names[i]);
        own[++k] = g_strdup("Other (from mymgtk)");
        for (int i = 0; i < FX_ITEMS; i++) items[i] = own[i];
        items[FX_ITEMS] = NULL;
        effectdrop = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(items));
        for (int i = 0; i < FX_ITEMS; i++) g_free(own[i]);
    }
    gtk_widget_set_tooltip_text(GTK_WIDGET(effectdrop),
                                "The selected note's effect: a glide from the note before, or a chord (the voice "
                                "flicks between the chord's notes, as the YM plays one note at a time)");
    g_signal_connect(effectdrop, "notify::selected", G_CALLBACK(on_effect), NULL);
    labelled(bar, "Effect", GTK_WIDGET(effectdrop));
    voldrop = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(
        (const char *[]){ "As the instrument", "Full", "A little softer", "Softer", "Quiet", "Very quiet", NULL }));
    gtk_widget_set_tooltip_text(GTK_WIDGET(voldrop), "The selected note's volume");
    g_signal_connect(voldrop, "notify::selected", G_CALLBACK(on_vol), NULL);
    labelled(bar, "Volume", GTK_WIDGET(voldrop));
    gtk_box_append(GTK_BOX(box), bar);

    bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(bar, 10);
    gtk_widget_set_margin_end(bar, 10);
    gtk_widget_set_margin_bottom(bar, 6);
    octavespin = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(1, 7, 1));
    gtk_spin_button_set_value(octavespin, 4);
    gtk_widget_set_tooltip_text(GTK_WIDGET(octavespin), "The octave the keyboard plays (Page Up / Page Down)");
    labelled(bar, "Keyboard octave", GTK_WIDGET(octavespin));
    stepbutton = GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label("Step Entry"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(stepbutton),
                                "Notes you play are written at the blue cursor, which moves on by the note length "
                                "(click the ruler to move it)");
    g_signal_connect(stepbutton, "toggled", G_CALLBACK(on_step), NULL);
    gtk_box_append(GTK_BOX(bar), GTK_WIDGET(stepbutton));
    infolabel = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(infolabel), 0);
    gtk_label_set_ellipsize(GTK_LABEL(infolabel), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(infolabel, TRUE);
    gtk_widget_add_css_class(infolabel, "dim-label");
    gtk_box_append(GTK_BOX(bar), infolabel);
    gtk_box_append(GTK_BOX(box), bar);

    grid = gtk_drawing_area_new();
    gtk_widget_set_focusable(grid, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(grid), draw_grid, NULL, NULL);
    GtkGesture *drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), 0);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), NULL);
    g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), NULL);
    g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), NULL);
    gtk_widget_add_controller(grid, GTK_EVENT_CONTROLLER(drag));
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key), NULL);
    g_signal_connect(keys, "key-released", G_CALLBACK(on_key_released), NULL);
    gtk_widget_add_controller(grid, keys);
    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(scroll, "scroll", G_CALLBACK(on_scroll), NULL);
    gtk_widget_add_controller(grid, scroll);
    scroller = GTK_SCROLLED_WINDOW(gtk_scrolled_window_new());
    gtk_scrolled_window_set_child(scroller, grid);
    gtk_widget_set_vexpand(GTK_WIDGET(scroller), TRUE);
    g_signal_connect(gtk_scrolled_window_get_hadjustment(scroller), "value-changed", G_CALLBACK(on_scrolled), NULL);
    g_signal_connect(gtk_scrolled_window_get_vadjustment(scroller), "value-changed", G_CALLBACK(on_scrolled), NULL);

    GtkWidget *rollpage = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(rollpage), box);
    gtk_box_append(GTK_BOX(rollpage), GTK_WIDGET(scroller));

    GtkWidget *empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
    emptylabel = gtk_label_new("");
    gtk_widget_add_css_class(emptylabel, "dim-label");
    gtk_box_append(GTK_BOX(empty), emptylabel);
    GtkWidget *nb = gtk_button_new_with_label("New Clip");
    gtk_widget_set_halign(nb, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(nb, "pill");
    g_signal_connect(nb, "clicked", G_CALLBACK(new_clip_clicked), NULL);
    gtk_box_append(GTK_BOX(empty), nb);

    stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(stack), empty, "empty");
    gtk_stack_add_named(GTK_STACK(stack), rollpage, "roll");
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "empty");
    set_size();
    return stack;
}
