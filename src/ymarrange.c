/* ymonkey: the arrangement. One lane per voice (A, B, C, and the STe drums when the song uses them), one column
 * per song position, laid out in time from the song speed and S effects (arrange.h), so a position that plays
 * faster is narrower. A clip is the pattern a lane plays there: drag it to move it (Ctrl: a linked copy),
 * double-click to play from it, right-click for more. Above the lanes: the speed, the replay rate and the STe
 * switch; the ruler shows the positions and where the song repeats from. */
#include <string.h>

#include "engine/player.h"
#include "starter.h"
#include "ym.h"

#define RULERH 26
#define LANEH 66
#define HEADERW 120
#define MINW 34.0
#define DRAGSTART 6

const double ym_palette[8][3] = {
    { 0.55, 0.75, 0.98 }, { 0.56, 0.86, 0.62 }, { 0.98, 0.78, 0.45 }, { 0.93, 0.56, 0.60 },
    { 0.76, 0.64, 0.95 }, { 0.48, 0.86, 0.86 }, { 0.95, 0.66, 0.85 }, { 0.80, 0.84, 0.52 },
};

static GtkWidget *timeline, *headers, *menu;
static GtkScrolledWindow *scroller;
static GtkSpinButton *speedspin;
static GtkDropDown *ratedrop;
static GtkSwitch *steswitch;
static GtkLabel *bpmlabel;
static GSimpleActionGroup *group;
static bool filling;

static double pps = 20;                      /* pixels a second */
static double px[MYM_SONGLEN + 1], pw[MYM_SONGLEN + 1];
static int npos;                             /* positions laid out (the song's, plus one to drop into) */
static int seltrack = 0, selpos = 0, menutrack, menupos;
static int playpos = -1, playrow = -1;

/* dragging */
static int dragtrack = -1, dragpos, droptrack, droppos;
static bool dragging;
static double dragx, dragy;

static int rates[] = { 50, 60, 100, 200 };

static void layout(void)
{
    double times[2 * MYM_SONGLEN];
    arr_times(ym_song, times, MYM_SONGLEN);
    int n = arr_length(ym_song);
    double x = 0;
    for (int p = 0; p < n; p++) {
        px[p] = x;
        pw[p] = MAX(MINW, times[p * 2 + 1] * pps);
        x += pw[p];
    }
    npos = n;
    if (n < MYM_SONGLEN) {                    /* room for one more */
        px[n] = x;
        pw[n] = MAX(MINW, 64.0 * MAX(1, arr_speed_at(ym_song, n)) / 50.0 * pps);
        x += pw[n];
        npos = n + 1;
    }
    gtk_widget_set_size_request(timeline, (int)x + 40, RULERH + LANEH * ym_lanes() + 4);
    gtk_widget_set_size_request(headers, HEADERW, RULERH + LANEH * ym_lanes() + 4);
}

static int pos_at(double x)
{
    for (int p = 0; p < npos; p++)
        if (x >= px[p] && x < px[p] + pw[p]) return p;
    return x < 0 ? 0 : npos - 1;
}

static int lane_at(double y)
{
    if (y < RULERH) return -1;
    int t = (int)((y - RULERH) / LANEH);
    return t < ym_lanes() ? t : -1;
}

static int cell(int t, int pos) { return pos < arr_length(ym_song) ? ym_song->songlist[pos][t] : MYM_PAT_EMPTY; }

/* ---------------------------------------------------------------- drawing */
static void round_rect(cairo_t *cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

static void text(cairo_t *cr, PangoLayout *pl, double x, double y, const char *s)
{
    pango_layout_set_text(pl, s, -1);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, pl);
}

/* the clip's notes in miniature (the DMA lane: a tick per hit) */
static void draw_notes(cairo_t *cr, int t, int p, int pos, double x, double y, double w, double h)
{
    static Roll r;
    int rows = arr_rows(ym_song, pos);
    if (t == 3) roll_read_dma(ym_song, p, &r);
    else roll_read(ym_song, p, &r);
    if (!r.nnotes) return;
    int lo = 127, hi = 0;
    for (int i = 0; i < r.nnotes; i++) {
        lo = MIN(lo, r.notes[i].row[ROW_NOTE]);
        hi = MAX(hi, r.notes[i].row[ROW_NOTE]);
    }
    if (hi - lo < 12) { lo -= (12 - (hi - lo)) / 2; hi = lo + 12; }
    double rowpx = w / rows;
    for (int i = 0; i < r.nnotes; i++) {
        const RollNote *n = &r.notes[i];
        if (n->start >= rows) continue;
        double ny = y + h - 4 - (double)(n->row[ROW_NOTE] - lo) / (hi - lo) * (h - 8);
        double nw = MIN(n->len, rows - n->start) * rowpx;
        cairo_rectangle(cr, x + n->start * rowpx, ny - 1.5, MAX(nw - 1, 1.5), 3);
    }
    cairo_fill(cr);
}

static void draw_timeline(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area; (void)data; (void)height;
    GdkRGBA fg;
    gtk_widget_get_color(timeline, &fg);
    PangoLayout *pl = gtk_widget_create_pango_layout(timeline, "");
    PangoFontDescription *small = pango_font_description_from_string("Sans 8");
    pango_layout_set_font_description(pl, small);
    int lanes = ym_lanes(), len = arr_length(ym_song);

    for (int t = 0; t < lanes; t++) {
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, t & 1 ? 0.03 : 0.06);
        cairo_rectangle(cr, 0, RULERH + t * LANEH, width, LANEH);
        cairo_fill(cr);
    }
    /* the ruler: position numbers (from 1), lines between positions, the repeat and the end */
    for (int p = 0; p < npos; p++) {
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, p < len ? 0.18 : 0.08);
        cairo_rectangle(cr, px[p], 0, 1, RULERH + LANEH * lanes);
        cairo_fill(cr);
        if (p < len) {
            char b[16];
            g_snprintf(b, sizeof b, "%d", p + 1);
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, arr_skipped(ym_song, p) ? 0.35 : 0.75);
            text(cr, pl, px[p] + 4, 5, b);
        }
    }
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.7);
    double lx = px[ym_song->repeat < len ? ym_song->repeat : 0];
    cairo_move_to(cr, lx + 1, RULERH - 2);
    cairo_line_to(cr, lx + 9, RULERH - 2);
    cairo_line_to(cr, lx + 1, RULERH - 10);
    cairo_close_path(cr);
    cairo_fill(cr);
    double ex = len < npos ? px[len] : px[npos - 1] + pw[npos - 1];
    cairo_rectangle(cr, ex - 1, 2, 2, RULERH + LANEH * lanes - 2);
    cairo_fill(cr);

    for (int t = 0; t < lanes; t++)
        for (int p = 0; p < len; p++) {
            int c = cell(t, p);
            double x = px[p] + 2, y = RULERH + t * LANEH + 4, w = pw[p] - 4, h = LANEH - 8;
            bool sel = t == seltrack && p == selpos;
            bool lifted = dragging && t == dragtrack && p == dragpos;
            double alpha = lifted ? 0.35 : 1;
            if (c == MYM_PAT_EMPTY || (c >= MYM_REAL_PATTERNS && c != MYM_PAT_NOTEOFF && c != MYM_PAT_LOOP)) {
                if (sel) {
                    round_rect(cr, x, y, w, h, 5);
                    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.5);
                    double dash[] = { 4, 3 };
                    cairo_set_dash(cr, dash, 2, 0);
                    cairo_set_line_width(cr, 1.5);
                    cairo_stroke(cr);
                    cairo_set_dash(cr, NULL, 0, 0);
                }
                continue;
            }
            if (c == MYM_PAT_NOTEOFF || c == MYM_PAT_LOOP) {
                round_rect(cr, x, y, w, h, 5);
                cairo_set_source_rgba(cr, 0.5, 0.5, 0.55, 0.35 * alpha);
                cairo_fill(cr);
                cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.7);
                text(cr, pl, x + 5, y + 4, c == MYM_PAT_NOTEOFF ? "Stop" : "Jam loop");
            } else {
                const double *col = ym_palette[c % 8];
                round_rect(cr, x, y, w, h, 5);
                cairo_set_source_rgba(cr, col[0], col[1], col[2], alpha);
                cairo_fill(cr);
                cairo_save(cr);
                cairo_rectangle(cr, x, y, w, h);
                cairo_clip(cr);
                cairo_set_source_rgba(cr, 0.1, 0.1, 0.15, 0.55 * alpha);
                draw_notes(cr, t, c, p, x + 2, y + 14, w - 4, h - 16);
                char b[24];
                int uses = arr_uses(ym_song, c);
                g_snprintf(b, sizeof b, uses > 1 ? "%d ⧉%d" : "%d", c, uses);
                cairo_set_source_rgba(cr, 0.1, 0.1, 0.15, 0.9 * alpha);
                text(cr, pl, x + 5, y + 1, b);
                cairo_restore(cr);
            }
            if (sel) {
                round_rect(cr, x - 1, y - 1, w + 2, h + 2, 6);
                cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.9);
                cairo_set_line_width(cr, 2);
                cairo_stroke(cr);
            }
        }
    /* where a dragged clip would go */
    if (dragging && droptrack >= 0) {
        double x = px[droppos] + 2, y = RULERH + droptrack * LANEH + 4;
        round_rect(cr, x, y, pw[droppos] - 4, LANEH - 8, 5);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.8);
        double dash[] = { 5, 3 };
        cairo_set_dash(cr, dash, 2, 0);
        cairo_set_line_width(cr, 2);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0);
    }
    /* the playhead */
    if (playpos >= 0 && playpos < len) {
        double times[2 * MYM_SONGLEN];
        arr_times(ym_song, times, MYM_SONGLEN);
        double l = times[playpos * 2 + 1];
        double f = l > 0 ? arr_row_time(ym_song, playpos, playrow, 0) / l : 0;
        double x = px[playpos] + f * pw[playpos];
        cairo_set_source_rgba(cr, 0.9, 0.3, 0.25, 0.9);
        cairo_rectangle(cr, x - 1, 0, 2, RULERH + LANEH * lanes);
        cairo_fill(cr);
    }
    pango_font_description_free(small);
    g_object_unref(pl);
}

static void draw_headers(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area; (void)data; (void)height;
    GdkRGBA fg;
    gtk_widget_get_color(headers, &fg);
    PangoLayout *pl = gtk_widget_create_pango_layout(headers, "");
    for (int t = 0; t < ym_lanes(); t++) {
        double y = RULERH + t * LANEH;
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, t & 1 ? 0.03 : 0.06);
        cairo_rectangle(cr, 0, y, width, LANEH);
        cairo_fill(cr);
        bool muted = ym_song->state[ST_MUTES] >> t & 1;
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, muted ? 0.35 : 0.9);
        text(cr, pl, 10, y + 12, ym_lane_name(t));
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.5);
        PangoFontDescription *small = pango_font_description_from_string("Sans 8");
        pango_layout_set_font_description(pl, small);
        text(cr, pl, 10, y + 34, muted ? "Muted: click to hear" : "Click to mute");
        pango_layout_set_font_description(pl, NULL);
        pango_font_description_free(small);
    }
    g_object_unref(pl);
}

/* ---------------------------------------------------------------- selection */
static void describe(int t, int pos)
{
    int c = cell(t, pos);
    if (c == MYM_PAT_EMPTY || c >= MYM_REAL_PATTERNS) {
        if (c == MYM_PAT_NOTEOFF) ym_status("A stop: the voice is silenced at the start of this position.");
        else if (c == MYM_PAT_LOOP) ym_status("A jam loop (from mymgtk's live mode): normal play skips this position.");
        else ym_status("%s is silent at position %d. Double-click to start a clip here.", ym_lane_name(t), pos + 1);
        return;
    }
    int uses = arr_uses(ym_song, c);
    if (uses > 1)
        ym_status("Pattern %d, played %d times: editing its notes changes every copy (right-click → Make Unique "
                  "to edit just this one).", c, uses);
    else
        ym_status("Pattern %d. Its notes are below; double-click the clip to play from here.", c);
}

void arrange_select(int track, int pos)
{
    if (track >= ym_lanes()) track = 0;
    seltrack = track;
    selpos = pos;
    roll_view_show(track, pos);
    if (timeline) gtk_widget_queue_draw(timeline);
}

bool arrange_selection(int *track, int *pos)
{
    if (track) *track = seltrack;
    if (pos) *pos = selpos;
    return seltrack >= 0;
}

void arrange_tempo_refresh(void)
{
    filling = true;
    int speed = ym_song->state[ST_SPEED] ? ym_song->state[ST_SPEED] : 6, tc = ym_song->state[ST_TCHZ];
    gtk_spin_button_set_value(speedspin, speed);
    guint sel = 0;
    for (guint i = 0; i < G_N_ELEMENTS(rates); i++) if (rates[i] == tc) sel = i;
    gtk_drop_down_set_selected(ratedrop, sel);
    gtk_switch_set_active(steswitch, ym_ste());
    char b[32];
    g_snprintf(b, sizeof b, "%d BPM", (int)(tc * 60.0 / (speed * 4) + 0.5));
    gtk_label_set_text(bpmlabel, b);
    filling = false;
}

void arrange_view_refresh(void)
{
    if (seltrack >= ym_lanes()) seltrack = 0;
    if (selpos >= arr_length(ym_song)) selpos = arr_length(ym_song) - 1;
    layout();
    arrange_tempo_refresh();
    gtk_widget_queue_draw(timeline);
    gtk_widget_queue_draw(headers);
}

void arrange_view_tick(int pos, int row, bool playing)
{
    int p = playing ? pos : -1, r = playing ? row : -1;
    if (p == playpos && r == playrow) return;
    playpos = p;
    playrow = r;
    gtk_widget_queue_draw(timeline);
    /* keep the playhead in view */
    if (p >= 0 && p < npos) {
        GtkAdjustment *a = gtk_scrolled_window_get_hadjustment(scroller);
        double v = gtk_adjustment_get_value(a), page = gtk_adjustment_get_page_size(a);
        if (px[p] < v || px[p] + pw[p] > v + page) gtk_adjustment_set_value(a, px[p] - 20);
    }
}

/* ---------------------------------------------------------------- edits */
static void describe(int t, int pos);

static void edit_place(int t1, int p1, int t2, int p2, bool copy)
{
    ym_begin();
    if (!arr_place(ym_song, t1, p1, t2, p2, copy, true)) {
        ym_cancel();
        ym_toast(arr_compatible(t1, t2) ? "There's no room for that" : "Drum clips only go in the drums lane");
        return;
    }
    ym_edited();
    arrange_select(t2, p2);
    describe(t2, p2);
}

static void new_clip(int t, int pos)
{
    ym_begin();
    if (!arr_set_new(ym_song, t, pos)) {
        ym_cancel();
        ym_toast("The song has no free patterns left");
        return;
    }
    ym_edited();
    arrange_select(t, pos);
    ym_status("A new, empty clip: draw notes into it below.");
}

static void clip_action(GSimpleAction *a, GVariant *param, gpointer data)
{
    (void)param; (void)data;
    const char *n = g_action_get_name(G_ACTION(a));
    int t = menutrack, p = menupos;
    if (!strcmp(n, "new")) { new_clip(t, p); return; }
    if (!strcmp(n, "play")) { ym_play_from(p); return; }
    if (!strcmp(n, "loop")) { ym_play_position(p); return; }
    ym_begin();
    bool ok = true;
    int r = 0;
    if (!strcmp(n, "dup-linked")) { ok = arr_place(ym_song, t, p, t, p + 1, true, true); if (ok) arrange_select(t, p + 1); }
    else if (!strcmp(n, "dup-new")) { ok = arr_place(ym_song, t, p, t, p + 1, true, false); if (ok) arrange_select(t, p + 1); }
    else if (!strcmp(n, "unique")) ok = arr_make_unique(ym_song, t, p);
    else if (!strcmp(n, "clear")) arr_clear(ym_song, t, p);
    else if (!strcmp(n, "stop")) { if (p < arr_length(ym_song)) ym_song->songlist[p][t] = MYM_PAT_NOTEOFF; }
    else if (g_str_has_prefix(n, "tr")) {
        bool every = g_str_has_suffix(n, "-all");
        int d = strstr(n, "up") ? 1 : -1;
        if (strstr(n, "oct")) d *= 12;
        r = arr_transpose(ym_song, t, p, d, every);
        ok = r >= 0;
    } else if (!strcmp(n, "pos-insert")) ok = arr_insert_pos(ym_song, p);
    else if (!strcmp(n, "pos-dup")) ok = arr_copy_pos(ym_song, p, p + 1, true);
    else if (!strcmp(n, "pos-copy")) ok = arr_copy_pos(ym_song, p, p + 1, false);
    else if (!strcmp(n, "pos-delete")) ok = arr_delete_pos(ym_song, p);
    else if (!strcmp(n, "pos-loop")) arr_set_loop(ym_song, p);
    else if (!strcmp(n, "pos-left")) ok = p > 0 && arr_move_pos(ym_song, p, p - 1);
    else if (!strcmp(n, "pos-right")) ok = arr_move_pos(ym_song, p, p + 1);
    if (!ok) {
        ym_cancel();
        ym_toast(!strcmp(n, "pos-delete") ? "A song keeps at least one position" : "There's no room for that");
        return;
    }
    ym_edited();
    describe(seltrack, selpos);
}

static void add_item(GMenu *m, const char *label, const char *action)
{
    g_menu_append(m, label, action);
}

static void popup(double x, double y, int t, int pos, bool ruler)
{
    menutrack = t;
    menupos = pos;
    GMenu *m = g_menu_new();
    if (ruler || t < 0) {
        GMenu *s = g_menu_new();
        add_item(s, "Insert an Empty Position Before", "clip.pos-insert");
        add_item(s, "Repeat This Position (Linked)", "clip.pos-dup");
        add_item(s, "Copy This Position (New Patterns)", "clip.pos-copy");
        g_menu_append_section(m, NULL, G_MENU_MODEL(s));
        g_object_unref(s);
        s = g_menu_new();
        add_item(s, "Move Left", "clip.pos-left");
        add_item(s, "Move Right", "clip.pos-right");
        add_item(s, "Repeat the Song from Here", "clip.pos-loop");
        add_item(s, "Delete This Position", "clip.pos-delete");
        g_menu_append_section(m, NULL, G_MENU_MODEL(s));
        g_object_unref(s);
    } else {
        int c = cell(t, pos);
        GMenu *s = g_menu_new();
        if (c < MYM_REAL_PATTERNS) {
            add_item(s, "Play from Here", "clip.play");
            add_item(s, "Loop This Position", "clip.loop");
            add_item(s, "Repeat Next (Linked)", "clip.dup-linked");
            add_item(s, "Copy Next (New Pattern)", "clip.dup-new");
            if (arr_uses(ym_song, c) > 1) add_item(s, "Make Unique", "clip.unique");
            g_menu_append_section(m, NULL, G_MENU_MODEL(s));
            g_object_unref(s);
            if (t < 3) {
                s = g_menu_new();
                bool shared = arr_uses(ym_song, c) > 1;
                add_item(s, shared ? "Up a Semitone (This Clip)" : "Up a Semitone", "clip.tr-up");
                add_item(s, shared ? "Down a Semitone (This Clip)" : "Down a Semitone", "clip.tr-down");
                add_item(s, shared ? "Up an Octave (This Clip)" : "Up an Octave", "clip.tr-oct-up");
                add_item(s, shared ? "Down an Octave (This Clip)" : "Down an Octave", "clip.tr-oct-down");
                if (shared) {
                    add_item(s, "Up a Semitone (Every Copy)", "clip.tr-up-all");
                    add_item(s, "Down a Semitone (Every Copy)", "clip.tr-down-all");
                }
                g_menu_append_section(m, "Transpose", G_MENU_MODEL(s));
                g_object_unref(s);
            }
            s = g_menu_new();
            add_item(s, "Silence (Stop the Voice Here)", "clip.stop");
            add_item(s, "Remove", "clip.clear");
        } else {
            add_item(s, "New Clip", "clip.new");
            if (c != MYM_PAT_EMPTY) add_item(s, "Remove", "clip.clear");
            else add_item(s, "Silence (Stop the Voice Here)", "clip.stop");
        }
        g_menu_append_section(m, NULL, G_MENU_MODEL(s));
        g_object_unref(s);
    }
    gtk_popover_menu_set_menu_model(GTK_POPOVER_MENU(menu), G_MENU_MODEL(m));
    g_object_unref(m);
    GdkRectangle r = { (int)x, (int)y, 1, 1 };
    gtk_popover_set_pointing_to(GTK_POPOVER(menu), &r);
    gtk_popover_popup(GTK_POPOVER(menu));
}

/* ---------------------------------------------------------------- input */
static void on_press(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)data;
    int button = (int)gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    gtk_widget_grab_focus(timeline);
    int t = lane_at(y), pos = pos_at(x);
    if (button == 3) {
        if (t >= 0 && pos < arr_length(ym_song)) arrange_select(t, pos);
        if (pos < arr_length(ym_song) || t >= 0) popup(x, y, t, MIN(pos, arr_length(ym_song) - 1), t < 0);
        return;
    }
    if (t < 0) return;
    if (n == 2) {
        int c = cell(t, pos);
        if (c < MYM_REAL_PATTERNS) ym_play_from(pos);
        else new_clip(t, pos);
    }
}

static void on_drag_begin(GtkGestureDrag *g, double x, double y, gpointer data)
{
    (void)g; (void)data;
    int t = lane_at(y), pos = pos_at(x);
    dragging = false;
    dragtrack = -1;
    if (t < 0) return;
    dragx = x;
    dragy = y;
    if (pos < arr_length(ym_song)) {
        arrange_select(t, pos);
        describe(t, pos);
        if (cell(t, pos) != MYM_PAT_EMPTY) { dragtrack = t; dragpos = pos; }
    } else
        arrange_select(t, MAX(0, arr_length(ym_song) - 1));
}

static void on_drag_update(GtkGestureDrag *g, double dx, double dy, gpointer data)
{
    (void)g; (void)data;
    if (dragtrack < 0) return;
    if (!dragging && dx * dx + dy * dy < DRAGSTART * DRAGSTART) return;
    dragging = true;
    droptrack = lane_at(dragy + dy);
    droppos = pos_at(dragx + dx);
    if (droptrack >= 0 && !arr_compatible(dragtrack, droptrack)) droptrack = -1;
    gtk_widget_queue_draw(timeline);
}

static void on_drag_end(GtkGestureDrag *g, double dx, double dy, gpointer data)
{
    (void)dx; (void)dy; (void)data;
    if (!dragging) { dragtrack = -1; return; }
    dragging = false;
    GdkModifierType mods = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g));
    int t = dragtrack;
    dragtrack = -1;
    if (droptrack >= 0) edit_place(t, dragpos, droptrack, droppos, (mods & GDK_CONTROL_MASK) != 0);
    gtk_widget_queue_draw(timeline);
}

static gboolean on_key(GtkEventControllerKey *k, guint key, guint code, GdkModifierType mods, gpointer data)
{
    (void)k; (void)code; (void)data;
    menutrack = seltrack;
    menupos = selpos;
    if (key == GDK_KEY_Delete || key == GDK_KEY_BackSpace) {
        g_action_group_activate_action(G_ACTION_GROUP(group), "clear", NULL);
        return TRUE;
    }
    if ((mods & GDK_CONTROL_MASK) && key == GDK_KEY_d) {
        g_action_group_activate_action(G_ACTION_GROUP(group), "dup-linked", NULL);
        return TRUE;
    }
    if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) {
        if (cell(seltrack, selpos) >= MYM_REAL_PATTERNS) new_clip(seltrack, selpos);
        return TRUE;
    }
    int dt = 0, dp = 0;
    if (key == GDK_KEY_Left) dp = -1;
    else if (key == GDK_KEY_Right) dp = 1;
    else if (key == GDK_KEY_Up) dt = -1;
    else if (key == GDK_KEY_Down) dt = 1;
    else return FALSE;
    int t = CLAMP(seltrack + dt, 0, ym_lanes() - 1), p = CLAMP(selpos + dp, 0, arr_length(ym_song) - 1);
    arrange_select(t, p);
    describe(t, p);
    return TRUE;
}

static void on_header_press(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)g; (void)n; (void)x; (void)data;
    int t = lane_at(y);
    if (t < 0) return;
    ym_song->state[ST_MUTES] ^= (uint8_t)(1 << t);     /* (not an edit: saving clears it, as maxYMiser does) */
    if (ym_sound()) player_sync(ym_song);
    gtk_widget_queue_draw(headers);
}

static gboolean on_scroll(GtkEventControllerScroll *c, double dx, double dy, gpointer data)
{
    (void)dx; (void)data;
    if (!(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(c)) & GDK_CONTROL_MASK)) return FALSE;
    pps = CLAMP(pps * (dy < 0 ? 1.25 : 0.8), 4, 120);
    arrange_view_refresh();
    return TRUE;
}

static void zoom(GtkButton *b, gpointer in)
{
    (void)b;
    pps = CLAMP(pps * (in ? 1.25 : 0.8), 4, 120);
    arrange_view_refresh();
}

static void on_speed(GtkSpinButton *s, gpointer d)
{
    (void)d;
    if (filling) return;
    int v = (int)gtk_spin_button_get_value(s);
    if (v == ym_song->state[ST_SPEED]) return;
    ym_begin();
    ym_song->state[ST_SPEED] = (uint8_t)v;
    ym_edited();
}

static void on_rate(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (filling) return;
    guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (i >= G_N_ELEMENTS(rates) || rates[i] == ym_song->state[ST_TCHZ]) return;
    ym_begin();
    ym_song->state[ST_TCHZ] = (uint8_t)rates[i];
    ym_edited();
}

static void on_ste(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (filling) return;
    bool on = gtk_switch_get_active(GTK_SWITCH(o));
    if (on == ym_ste()) return;
    ym_begin();
    ym_song->state[ST_DMAMODE] = on ? 1 : 0;
    int cleared = 0;
    if (on) {
        starter_ste_kit(ym_song);              /* (a kit in the empty sample slots) */
        /* a plain-ST song's DMA column was never played, and often holds a YM pattern (maxYMiser fills unused
         * columns with pattern 0): the drums lane starts empty rather than play it as samples. Drum clips of
         * its own (patterns no voice plays) are kept. */
        bool ym[256] = { 0 };
        int n = arr_length(ym_song);
        for (int i = 0; i < n; i++)
            for (int t = 0; t < MYM_YM_TRACKS; t++) ym[ym_song->songlist[i][t]] = true;
        for (int i = 0; i < n; i++) {
            int p = ym_song->songlist[i][3];
            if (p < MYM_REAL_PATTERNS && ym[p]) { ym_song->songlist[i][3] = MYM_PAT_EMPTY; cleared++; }
        }
    }
    ym_edited();
    if (cleared)
        ym_status("The STe drums lane plays samples through the STe's DMA sound: the song now needs an STe. "
                  "Its fourth column held voice patterns, never played on a plain ST, so the lane starts empty.");
    else
        ym_status(on ? "The STe drums lane plays samples through the STe's DMA sound: the song now needs an STe."
                     : "Plain ST: the drums lane is hidden (its clips are kept).");
}

GtkWidget *arrange_view_new(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(bar, 10);
    gtk_widget_set_margin_end(bar, 10);
    gtk_widget_set_margin_top(bar, 6);
    gtk_widget_set_margin_bottom(bar, 6);
    gtk_box_append(GTK_BOX(bar), gtk_label_new("Speed"));
    speedspin = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(2, 31, 1));
    gtk_widget_set_tooltip_text(GTK_WIDGET(speedspin), "Ticks a row: lower is faster");
    g_signal_connect(speedspin, "value-changed", G_CALLBACK(on_speed), NULL);
    gtk_box_append(GTK_BOX(bar), GTK_WIDGET(speedspin));
    bpmlabel = GTK_LABEL(gtk_label_new(""));
    gtk_widget_add_css_class(GTK_WIDGET(bpmlabel), "dim-label");
    gtk_widget_set_tooltip_text(GTK_WIDGET(bpmlabel), "Beats a minute, with four rows a beat");
    gtk_box_append(GTK_BOX(bar), GTK_WIDGET(bpmlabel));
    gtk_box_append(GTK_BOX(bar), gtk_label_new("Rate"));
    ratedrop = GTK_DROP_DOWN(gtk_drop_down_new_from_strings((const char *[]){ "50 Hz", "60 Hz", "100 Hz", "200 Hz", NULL }));
    gtk_widget_set_tooltip_text(GTK_WIDGET(ratedrop),
                                "How often a second the music player runs: 50 Hz is the usual; faster makes sequences and "
                                "effects smoother but uses more of the ST's time");
    g_signal_connect(ratedrop, "notify::selected", G_CALLBACK(on_rate), NULL);
    gtk_box_append(GTK_BOX(bar), GTK_WIDGET(ratedrop));
    GtkWidget *sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(sp, TRUE);
    gtk_box_append(GTK_BOX(bar), sp);
    gtk_box_append(GTK_BOX(bar), gtk_label_new("STe drums"));
    steswitch = GTK_SWITCH(gtk_switch_new());
    gtk_widget_set_valign(GTK_WIDGET(steswitch), GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(GTK_WIDGET(steswitch), "A fourth lane of sampled drums, for the STe's DMA sound");
    g_signal_connect(steswitch, "notify::active", G_CALLBACK(on_ste), NULL);
    gtk_box_append(GTK_BOX(bar), GTK_WIDGET(steswitch));
    GtkWidget *zb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(zb, "linked");
    GtkWidget *zo = gtk_button_new_from_icon_name("zoom-out-symbolic"), *zi = gtk_button_new_from_icon_name("zoom-in-symbolic");
    gtk_widget_set_tooltip_text(zo, "Zoom out (Ctrl+scroll)");
    gtk_widget_set_tooltip_text(zi, "Zoom in (Ctrl+scroll)");
    g_signal_connect(zo, "clicked", G_CALLBACK(zoom), NULL);
    g_signal_connect(zi, "clicked", G_CALLBACK(zoom), GINT_TO_POINTER(1));
    gtk_box_append(GTK_BOX(zb), zo);
    gtk_box_append(GTK_BOX(zb), zi);
    gtk_box_append(GTK_BOX(bar), zb);
    gtk_box_append(GTK_BOX(box), bar);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    headers = gtk_drawing_area_new();
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(headers), draw_headers, NULL, NULL);
    GtkGesture *hc = gtk_gesture_click_new();
    g_signal_connect(hc, "pressed", G_CALLBACK(on_header_press), NULL);
    gtk_widget_add_controller(headers, GTK_EVENT_CONTROLLER(hc));
    gtk_box_append(GTK_BOX(row), headers);
    gtk_box_append(GTK_BOX(row), gtk_separator_new(GTK_ORIENTATION_VERTICAL));

    timeline = gtk_drawing_area_new();
    gtk_widget_set_focusable(timeline, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(timeline), draw_timeline, NULL, NULL);
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
    g_signal_connect(click, "pressed", G_CALLBACK(on_press), NULL);
    gtk_widget_add_controller(timeline, GTK_EVENT_CONTROLLER(click));
    GtkGesture *drag = gtk_gesture_drag_new();
    g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), NULL);
    g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), NULL);
    g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), NULL);
    gtk_widget_add_controller(timeline, GTK_EVENT_CONTROLLER(drag));
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key), NULL);
    gtk_widget_add_controller(timeline, keys);
    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(scroll, "scroll", G_CALLBACK(on_scroll), NULL);
    gtk_widget_add_controller(timeline, scroll);
    scroller = GTK_SCROLLED_WINDOW(gtk_scrolled_window_new());
    gtk_scrolled_window_set_policy(scroller, GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_child(scroller, timeline);
    gtk_widget_set_hexpand(GTK_WIDGET(scroller), TRUE);
    gtk_box_append(GTK_BOX(row), GTK_WIDGET(scroller));
    GtkWidget *vs = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(vs), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(vs), row);
    gtk_widget_set_vexpand(vs, TRUE);
    gtk_box_append(GTK_BOX(box), vs);

    menu = gtk_popover_menu_new_from_model(NULL);
    gtk_widget_set_parent(menu, timeline);
    gtk_popover_set_has_arrow(GTK_POPOVER(menu), FALSE);
    group = g_simple_action_group_new();
    static const char *names[] = { "new", "play", "loop", "dup-linked", "dup-new", "unique", "clear", "stop", "tr-up",
                                   "tr-down", "tr-oct-up", "tr-oct-down", "tr-up-all", "tr-down-all", "pos-insert",
                                   "pos-dup", "pos-copy", "pos-delete", "pos-loop", "pos-left", "pos-right" };
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) {
        GSimpleAction *a = g_simple_action_new(names[i], NULL);
        g_signal_connect(a, "activate", G_CALLBACK(clip_action), NULL);
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(a));
        g_object_unref(a);
    }
    gtk_widget_insert_action_group(timeline, "clip", G_ACTION_GROUP(group));
    return box;
}
