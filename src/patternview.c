/* The channels: maxYMiser's three YM tracks side by side (and the STe DMA track when STe DMA is on), each
 * headed "CHAN n" and the pattern it shows, 64 rows drawn with Pango in a monospace font, edited with
 * maxYMiser's (FastTracker 2's) keys. Cells read as maxYMiser shows them: "C-4 05 - S07 000". */
#include <stdlib.h>
#include <string.h>

#include "edit.h"
#include "engine/player.h"
#include "palette.h"
#include "ui.h"
#include "widgets.h"

#define GUTTER 3            /* row numbers */
#define GAP 2               /* between tracks */
#define HEAD 2              /* the header lines: CHAN n and its pattern; the fields' names */

typedef struct {
    Editor *e;
    PangoFontDescription *font;
    int cw, ch;             /* a character's width and height */
} View;

static View *view_of(Editor *e) { return g_object_get_data(G_OBJECT(e->pattern), "view"); }

/* ---------------------------------------------------------------- layout */
static const int YX[YC_COUNT] = {0, 4, 5, 7, 9, 10, 11, 13, 14, 15};
static const int YW[YC_COUNT] = {3, 1, 1, 1, 1, 1, 1, 1, 1, 1};
static const int DX[DC_COUNT] = {0, 4, 6, 8, 12, 14};
static const int DW[DC_COUNT] = {3, 1, 1, 3, 1, 1};

int track_columns(int t) { return t < MYM_YM_TRACKS ? YC_COUNT : DC_COUNT; }
int column_x(int t, int c) { return t < MYM_YM_TRACKS ? YX[c] : DX[c]; }
int column_w(int t, int c) { return t < MYM_YM_TRACKS ? YW[c] : DW[c]; }
static void toggle_mutes(Editor *e, uint8_t mask);

int track_chars(int t) { return t < MYM_YM_TRACKS ? 16 : 15; }

static int track_x(int t)
{
    int x = GUTTER + GAP;
    for (int i = 0; i < t; i++)
        x += track_chars(i) + GAP;
    return x;
}

int ed_current_pattern(Editor *e, int track) { return e->song->state[ST_CURPATT + track]; }

/* ---------------------------------------------------------------- colours
 * The channels have their own palette, dark as a tracker's (and as maxYMiser's blue screen), in light and dark
 * themes alike: each field its colour, empty fields dimmed, bands on beats and bars, the cursor's row as a bar
 * (red while recording), the row playing in amber. */
#define fill palette_fill

/* a row of a track as maxYMiser shows it, "C-4 05 - S07 000" ("---" no note, a blank instrument, "-" no volume,
 * "000" no effect), as Pango markup with each field in its colour */
static void row_markup(const uint8_t *r, int track, char *out, size_t size)
{
    char n[4], n2[4];
#define NOTE_COL(x) ((x) == MYM_NOTE_OFF ? F_OFF : (x) ? F_NOTE : F_DIM)
    if (track < MYM_YM_TRACKS) {
        mym_note_text(r[ROW_NOTE], n);
        char inst[3] = "--", vol[2] = "-", f1[4] = "000", f2[4] = "000";
        if (r[ROW_INST]) g_snprintf(inst, 3, "%02X", r[ROW_INST]);
        if (r[ROW_VOL]) g_snprintf(vol, 2, "%X", r[ROW_VOL] & 0x0F);
        if (r[ROW_FX1]) g_snprintf(f1, 4, "%c%02X", mym_fx_char(r[ROW_FX1]), r[ROW_FX1V]);
        if (r[ROW_FX2]) g_snprintf(f2, 4, "%c%02X", mym_fx_char(r[ROW_FX2]), r[ROW_FX2V]);
        g_snprintf(out, size,
                   "<span foreground='%s'>%s</span> <span foreground='%s'>%s</span> <span foreground='%s'>%s</span> "
                   "<span foreground='%s'>%c</span><span foreground='%s'>%s</span> "
                   "<span foreground='%s'>%c</span><span foreground='%s'>%s</span>",
                   NOTE_COL(r[ROW_NOTE]), n, r[ROW_INST] ? F_INST : F_DIM, inst, r[ROW_VOL] ? F_VOL : F_DIM, vol,
                   r[ROW_FX1] ? F_FX : F_DIM, f1[0], r[ROW_FX1] ? F_FXV : F_DIM, f1 + 1,
                   r[ROW_FX2] ? F_FX : F_DIM, f2[0], r[ROW_FX2] ? F_FXV : F_DIM, f2 + 1);
    } else {
        mym_note_text(r[DROW_NOTE1], n);
        mym_note_text(r[DROW_NOTE2], n2);
        char s1 = r[DROW_SAMPLE1] ? '0' + (r[DROW_SAMPLE1] & 0xF) : '-';
        char s2 = r[DROW_SAMPLE2] ? '0' + (r[DROW_SAMPLE2] & 0xF) : '-';
        char v1 = r[DROW_VOL1] ? "0123456789ABCDEF"[r[DROW_VOL1] & 0xF] : '-';
        char v2 = r[DROW_VOL2] ? "0123456789ABCDEF"[r[DROW_VOL2] & 0xF] : '-';
        g_snprintf(out, size,
                   "<span foreground='%s'>%s</span> <span foreground='%s'>%c</span> <span foreground='%s'>%c</span> "
                   "<span foreground='%s'>%s</span> <span foreground='%s'>%c</span> <span foreground='%s'>%c</span>",
                   NOTE_COL(r[DROW_NOTE1]), n, r[DROW_SAMPLE1] ? F_INST : F_DIM, s1, r[DROW_VOL1] ? F_VOL : F_DIM, v1,
                   NOTE_COL(r[DROW_NOTE2]), n2, r[DROW_SAMPLE2] ? F_INST : F_DIM, s2, r[DROW_VOL2] ? F_VOL : F_DIM, v2);
    }
#undef NOTE_COL
}

/* ---------------------------------------------------------------- drawing */
static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    (void)area;
    View *v = data;
    Editor *e = v->e;
    MymSong *s = e->song;
    PangoLayout *lay = gtk_widget_create_pango_layout(GTK_WIDGET(area), NULL);
    pango_layout_set_font_description(lay, v->font);
    int ntracks = ed_shown_tracks(e), cw = v->cw, ch = v->ch;
    fill(cr, C_BG, 1, 0, 0, w, h);
    fill(cr, C_GUTTER, 1, 0, 0, (GUTTER + GAP / 2.0) * cw, h);
    /* the headers: CHAN n and the pattern it shows (red when the channel is muted) */
    for (int t = 0; t < ntracks; t++) {
        int p = ed_current_pattern(e, t);
        gboolean muted = t < 3 ? (s->state[ST_MUTES] >> t) & 1 : (s->state[ST_MUTES] & 0x18) == 0x18;
        const char *name = t == 0 ? "CHAN 1" : t == 1 ? "CHAN 2" : t == 2 ? "CHAN 3" : "STe DMA";
        char num[3];
        if (p < MYM_REAL_PATTERNS) g_snprintf(num, 3, "%02X", p);
        else g_strlcpy(num, p == MYM_PAT_NOTEOFF ? "==" : p == MYM_PAT_LOOP ? "<>" : "--", 3);
        gboolean here = t == e->track;           /* the cursor's channel: its header lit */
        fill(cr, here ? C_CURSOR_ROW : muted ? C_HEAD_MUTED : C_HEAD, 1, track_x(t) * cw - GAP / 2.0 * cw, 0,
             (track_chars(t) + GAP) * cw, ch);
        char head[160];
        g_snprintf(head, sizeof head, "<span foreground='%s' weight='bold'>%-*s</span><span foreground='%s'>%s</span>",
                   here ? "#FFFFFF" : F_TEXT, track_chars(t) - 2, name, muted ? F_OFF : here ? "#FFE3A8" : F_VOL, num);
        pango_layout_set_markup(lay, head, -1);
        cairo_move_to(cr, track_x(t) * cw, 0);
        pango_cairo_show_layout(cr, lay);
        /* under it, each field's name over its column, in the field's colour (a key to the colours too) */
        fill(cr, C_GUTTER, 1, track_x(t) * cw - GAP / 2.0 * cw, ch, (track_chars(t) + GAP) * cw, ch);
        static const char *YM_NAMES[] = {"Nt", "In", "V", "Fx1", "Fx2"}, *YM_COLS[] = {F_NOTE, F_INST, F_VOL, F_FX, F_FX};
        static const int YM_AT[] = {YC_NOTE, YC_INST1, YC_VOL, YC_FX1, YC_FX2};
        static const char *D_NAMES[] = {"Nt", "S", "V", "Nt", "S", "V"}, *D_COLS[] = {F_NOTE, F_INST, F_VOL, F_NOTE, F_INST, F_VOL};
        static const int D_AT[] = {DC_NOTE1, DC_SMP1, DC_VOL1, DC_NOTE2, DC_SMP2, DC_VOL2};
        int nf = t < 3 ? 5 : 6;
        /* the field the cursor is in: its name bright */
        int cur = !here ? -1 : t < 3 ? (e->col == YC_NOTE ? 0 : e->col <= YC_INST2 ? 1 : e->col == YC_VOL ? 2 :
                                         e->col <= YC_FX1V2 ? 3 : 4) : e->col;
        for (int k = 0; k < nf; k++) {
            char lab[96];
            g_snprintf(lab, sizeof lab, "<span foreground='%s' alpha='%s' weight='%s'>%s</span>",
                       t < 3 ? YM_COLS[k] : D_COLS[k], k == cur ? "100%" : "60%", k == cur ? "bold" : "normal",
                       t < 3 ? YM_NAMES[k] : D_NAMES[k]);
            pango_layout_set_markup(lay, lab, -1);
            int lw, lh;
            pango_layout_get_pixel_size(lay, &lw, &lh);
            cairo_move_to(cr, (track_x(t) + column_x(t, t < 3 ? YM_AT[k] : D_AT[k])) * cw, ch + (ch - lh) / 2.0);
            pango_cairo_show_layout(cr, lay);
        }
    }
    pango_layout_set_attributes(lay, NULL);
    cairo_translate(cr, 0, HEAD * ch);
    h -= HEAD * ch;
    int visible = h / ch;
    int top = e->row - visible / 2;              /* the cursor row stays in the middle */
    int cury = (e->row - top) * ch;
    for (int i = 0; i < visible + 1; i++) {
        int row = top + i;
        if (row < 0 || row >= MYM_ROWS)
            continue;
        int y = i * ch;
        double x0 = (GUTTER + GAP / 2.0) * cw;
        if (row % 16 == 0) fill(cr, C_BAR, 1, x0, y, w - x0, ch);
        else if (row % 4 == 0) fill(cr, C_BEAT, 1, x0, y, w - x0, ch);
        if (row == e->row)                       /* the cursor's row: blue, red while recording */
            fill(cr, e->edit ? C_RECORD_ROW : C_CURSOR_ROW, 0.85, 0, y, w, ch);
        if (e->playing && row == e->play_row && e->play_pos == e->songpos)
            fill(cr, C_PLAY_ROW, row == e->row ? 0.45 : 0.32, 0, y, w, ch);
        char num[4];
        g_snprintf(num, 4, "%02X", row);
        const Rgb *nc = row == e->row ? &C_WHITE : row % 4 == 0 ? &C_ROWNUM_BEAT : &C_ROWNUM;
        cairo_set_source_rgb(cr, nc->r, nc->g, nc->b);
        pango_layout_set_attributes(lay, NULL);      /* (set_text alone keeps the last markup's colours) */
        pango_layout_set_text(lay, num, -1);
        cairo_move_to(cr, cw * 0.5, y);
        pango_cairo_show_layout(cr, lay);
        for (int t = 0; t < ntracks; t++) {
            int p = ed_current_pattern(e, t);
            int x = track_x(t) * cw;
            gboolean muted = t < 3 ? (s->state[ST_MUTES] >> t) & 1 : (s->state[ST_MUTES] & 0x18) == 0x18;
            int bits = t < 3 ? 1 << t : 0x18;          /* (the block: its tracks, first..last; 4.4) */
            if ((e->blk_mask & bits) && row >= e->blk_first && row <= e->blk_last)
                fill(cr, C_BLOCK, 0.30, x - 2, y, track_chars(t) * cw + 4, ch);
            if (p >= MYM_REAL_PATTERNS)
                continue;
            char text[640];
            row_markup(mym_row(s, p, row), t, text, sizeof text);
            pango_layout_set_markup(lay, text, -1);
            cairo_move_to(cr, x, y);
            if (muted) {                         /* (a muted channel: its notes faded) */
                cairo_push_group(cr);
                pango_cairo_show_layout(cr, lay);
                cairo_pop_group_to_source(cr);
                cairo_paint_with_alpha(cr, 0.35);
            } else
                pango_cairo_show_layout(cr, lay);
        }
    }
    /* the cursor cell */
    int cx = (track_x(e->track) + column_x(e->track, e->col)) * cw;
    int cwid = column_w(e->track, e->col) * cw;
    cairo_set_source_rgba(cr, 1, 1, 1, 0.22);
    cairo_rectangle(cr, cx - 1, cury, cwid + 2, ch);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.95);
    cairo_set_line_width(cr, 1.5);
    cairo_rectangle(cr, cx - 1, cury + 0.5, cwid + 2, ch - 1);
    cairo_stroke(cr);
    /* track separators */
    cairo_set_source_rgb(cr, C_SEP.r, C_SEP.g, C_SEP.b);
    cairo_set_line_width(cr, 1);
    for (int t = 0; t < ntracks; t++) {
        double x = (track_x(t) - GAP / 2.0) * cw + 0.5;
        cairo_move_to(cr, x, -HEAD * ch);
        cairo_line_to(cr, x, h);
        cairo_stroke(cr);
    }
    g_object_unref(lay);
}

static void describe_cursor(Editor *e);

void pattern_view_redraw(Editor *e)
{
    describe_cursor(e);
    if (e->track >= ed_shown_tracks(e)) {
        e->track = 0;
        e->col = 0;
    }
    gtk_widget_queue_draw(e->pattern);
}

/* ---------------------------------------------------------------- keys (docs/re/keys.md)
 * The keys are maxYMiser's. The letter, digit and punctuation keys are taken by their place on the keyboard
 * (the hardware key code: a PC's are the ST's scancodes, plus 8), so notes lie as on the ST whatever the
 * layout. Help and Undo, which a PC hasn't got, are Page Up and Page Down. */
enum {
    SC_ESC = 0x01, SC_BACKSPACE = 0x0E, SC_TAB = 0x0F, SC_RETURN = 0x1C, SC_GRAVE = 0x29, SC_HASH = 0x2B,
    SC_RSHIFT = 0x36, SC_SPACE = 0x39, SC_CAPS = 0x3A,
    SC_Q = 0x10, SC_W = 0x11, SC_E = 0x12, SC_R = 0x13, SC_T = 0x14, SC_S = 0x1F, SC_N = 0x31,
};

static int scancode(guint code) { return code >= 8 ? (int)code - 8 : 0; }

/* the note keys: the semitone above the octave's C (2.1), -1 if not one */
static int note_key(int sc)
{
    static const struct { uint8_t sc, semi; } K[] = {
        {0x2C, 0}, {0x1F, 1}, {0x2D, 2}, {0x20, 3}, {0x2E, 4}, {0x2F, 5}, {0x22, 6}, {0x30, 7}, {0x23, 8},
        {0x31, 9}, {0x24, 10}, {0x32, 11}, {0x33, 12}, {0x26, 13}, {0x34, 14}, {0x27, 15}, {0x35, 16},
        {0x10, 12}, {0x03, 13}, {0x11, 14}, {0x04, 15}, {0x12, 16}, {0x13, 17}, {0x06, 18}, {0x14, 19},
        {0x07, 20}, {0x15, 21}, {0x08, 22}, {0x16, 23}, {0x17, 24}, {0x0A, 25}, {0x18, 26}, {0x0B, 27},
        {0x19, 28}, {0x1A, 29}, {0x0D, 30}, {0x1B, 31},
    };
    for (size_t i = 0; i < G_N_ELEMENTS(K); i++)
        if (K[i].sc == sc)
            return K[i].semi;
    return -1;
}

static int hex_key(guint kv)
{
    guint c = gdk_keyval_to_upper(kv);
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* maxYMiser's five tracks: A, B, C, the DMA track's first and second channel */
static int track5(Editor *e) { return e->track < 3 ? e->track : e->col >= DC_NOTE2 ? 4 : 3; }
static gboolean in_dma(Editor *e) { return e->track == 3; }
static gboolean scroll_playing(Editor *e) { return e->playing && e->song->state[ST_SCROLL]; }

static void move_row(Editor *e, int d)
{
    e->row = ((e->row + d) % MYM_ROWS + MYM_ROWS) % MYM_ROWS;
}

/* after an edit: down by 'add' (not while playing with scroll on) */
static void step_down(Editor *e)
{
    if (!scroll_playing(e))
        move_row(e, e->song->state[ST_ADD]);
}

static void move_col(Editor *e, int d)
{
    int n = ed_shown_tracks(e);
    e->col += d;
    if (e->col < 0) {
        e->track = (e->track + n - 1) % n;
        e->col = track_columns(e->track) - 1;
    } else if (e->col >= track_columns(e->track)) {
        e->track = (e->track + 1) % n;
        e->col = 0;
    }
}

/* Tab / Shift+Tab: the note columns, one on each DMA channel too (1.2) */
static void tab(Editor *e, gboolean back)
{
    int stops = ed_shown_tracks(e) == 4 ? 5 : 3;
    int t = track5(e);
    gboolean on_note = e->col == 0 || (t == 4 && e->col == DC_NOTE2);
    if (back && !on_note) t = t;
    else t = (t + (back ? stops - 1 : 1)) % stops;
    e->track = t < 3 ? t : 3;
    e->col = t == 4 ? DC_NOTE2 : 0;
}

static void to_track5(Editor *e, int t)
{
    if (t >= 3 && ed_shown_tracks(e) < 4) return;
    e->track = t < 3 ? t : 3;
    e->col = t == 4 ? DC_NOTE2 : 0;
}

static uint8_t *cursor_row(Editor *e)
{
    int p = ed_current_pattern(e, e->track);
    return p < MYM_REAL_PATTERNS ? mym_row(e->song, p, e->row) : NULL;
}

/* a pattern number shown on a track changed (Shift+Left/Right, N): in edit mode the song entry follows (6.2) */
static void shown_patterns_changed(Editor *e)
{
    MymSong *s = e->song;
    if (e->edit) {
        ed_checkpoint(e);
        memcpy(s->songlist[e->songpos], s->state + ST_CURPATT, 4);
        ed_changed(e);
    }
    song_view_redraw(e);
}

/* Shift+Left/Right (6.2): the pattern -1 / +1, stopping at 0 and $EF (from a preset, Left walks down) */
static void change_pattern(Editor *e, int d)
{
    MymSong *s = e->song;
    int t = e->track, p = s->state[ST_CURPATT + t];
    if ((d < 0 && p == 0) || (d > 0 && p >= 0xEF)) return;
    p += d;
    gboolean jam = s->state[ST_JAM] && e->playing;
    if (jam) {                                  /* jam: the next pattern only, in pattern play */
        if (s->state[0x1B]) {
            s->state[0x34 + t] = (uint8_t)p;
            player_poke(0x34 + t, (uint8_t)p);
            ed_status(e, "%s plays pattern %02X next", mym_track_name(t), p);
        }
        return;
    }
    s->state[ST_CURPATT + t] = (uint8_t)p;
    s->state[0x34 + t] = (uint8_t)p;
    if (e->playing) {
        player_poke(ST_CURPATT + t, (uint8_t)p);
        player_poke(0x34 + t, (uint8_t)p);
    }
    shown_patterns_changed(e);
}

/* Ctrl+Left/Right (6.2): the song position; in jam mode while playing, the position after this pattern */
static void change_songpos(Editor *e, int d)
{
    MymSong *s = e->song;
    int p;
    if (d < 0) {
        if (!e->songpos) return;
        p = e->songpos - 1;
    } else {
        p = e->songpos + 1;
        if (p >= (s->length ? s->length : 256)) p = s->repeat;
    }
    if (e->playing && s->state[ST_JAM]) {
        player_poke(ST_SONGPOS, (uint8_t)p);
        player_poke(0x26, (uint8_t)(s->state[0x1B] ? p + 1 : p));
        if (s->state[0x1B])
            for (int t = 0; t < 4; t++) player_poke(0x34 + t, s->songlist[p][t]);
        e->songpos = p;
        s->state[ST_SONGPOS] = (uint8_t)p;
        song_view_redraw(e);
        ed_status(e, "Position %02X comes next", p);
        return;
    }
    ed_set_songpos(e, p);
    memcpy(s->state + 0x34, s->songlist[p], 4);
    if (e->playing) {                           /* (at once) */
        player_poke(ST_SONGPOS, (uint8_t)p);
        player_poke(0x26, (uint8_t)(p + 1));
        for (int t = 0; t < 4; t++) {
            player_poke(ST_CURPATT + t, s->songlist[p][t]);
            player_poke(0x34 + t, s->songlist[p][t]);
        }
    }
}

/* Shift+N: the cursor's track gets the first unused pattern; Ctrl+N: every track, one after another (6.4) */
static void new_patterns(Editor *e, gboolean all)
{
    MymSong *s = e->song;
    int n = all ? ed_shown_tracks(e) : 1;
    for (int i = 0; i < n; i++) {
        int t = all ? i : e->track;
        int p = mym_first_unused_pattern(s);
        if (p < 0) break;
        s->state[ST_CURPATT + t] = (uint8_t)p;
        s->state[0x34 + t] = (uint8_t)p;
    }
    shown_patterns_changed(e);
}

void pattern_view_new_patterns(Editor *e, gboolean all)
{
    new_patterns(e, all);
    pattern_view_redraw(e);
}

/* ---------------------------------------------------------------- entering data (2) */
static void enter_note(Editor *e, int sc)
{
    MymSong *s = e->song;
    int semi = note_key(sc);
    int t = track5(e);
    gboolean notecol = e->track < 3 ? e->col == YC_NOTE : (e->col == DC_NOTE1 || e->col == DC_NOTE2);
    if (semi < 0 || !notecol) return;
    gboolean drums = s->state[ST_OCTAVE] == 8;       /* F9: every key C-4, each its own instrument */
    int note = drums ? 60 : semi + 12 + 12 * s->state[ST_OCTAVE];
    int inst = drums ? (semi & 31) + 1 : t < 3 ? s->state[ST_CURINST] : inst_panel_sample() + 1;
    if (note > MYM_NOTE_MAX) return;
    if (!(e->playing && e->edit && !s->state[ST_SCROLL]))
        ed_jam(e, note, e->track, t == 4, inst);
    uint8_t *r = cursor_row(e);
    if (!e->edit || !r) return;
    ed_checkpoint(e);
    int n = t == 4 ? 3 : 0;
    r[n] = (uint8_t)note;
    r[n + 1] = (uint8_t)(t < 3 || drums ? inst : inst);    /* (always: 0 with no instrument) */
    if (s->state[ST_EDITVOL]) r[n + 2] = s->state[ST_EDITVOL];
    ed_changed(e);
    step_down(e);
}

/* a hex digit (instrument, volume, effect value, DMA sample/volume) or an effect type (2.2, 2.3) */
static gboolean enter_digit(Editor *e, guint kv, int sc)
{
    uint8_t *r = cursor_row(e);
    if (!e->edit || !r) return FALSE;
    int c = e->col;
    if (e->track < 3 && (c == YC_FX1 || c == YC_FX2)) {
        int type;
        if (sc >= 0x02 && sc <= 0x0A) type = '1' + (sc - 0x02);
        else if (sc == 0x0B) type = 0;
        else {
            guint u = gdk_keyval_to_upper(kv);
            if (u < 'A' || u > 'Z') return FALSE;
            type = (int)u;
        }
        ed_checkpoint(e);
        r[c == YC_FX1 ? ROW_FX1 : ROW_FX2] = (uint8_t)type;
        ed_changed(e);
        step_down(e);
        return TRUE;
    }
    int h = hex_key(kv);
    if (h < 0) return FALSE;
    uint8_t *b;
    if (e->track < 3) {
        switch (c) {
        case YC_INST1: {
            int v = h << 4 | (r[ROW_INST] & 15);
            ed_checkpoint(e);
            r[ROW_INST] = (uint8_t)(v > 0x20 ? 0x20 : v);
            goto done;
        }
        case YC_INST2: {
            int v = (r[ROW_INST] & 0xF0) | h;
            if (v > 0x20) return TRUE;
            ed_checkpoint(e);
            r[ROW_INST] = (uint8_t)v;
            goto done;
        }
        case YC_VOL: ed_checkpoint(e); r[ROW_VOL] = h ? (uint8_t)h : MYM_VOL_ZERO; goto done;
        case YC_FX1V1: case YC_FX1V2: b = &r[ROW_FX1V]; break;
        case YC_FX2V1: case YC_FX2V2: b = &r[ROW_FX2V]; break;
        default: return FALSE;
        }
        ed_checkpoint(e);
        gboolean hi = c == YC_FX1V1 || c == YC_FX2V1;
        *b = hi ? (uint8_t)((*b & 0x0F) | h << 4) : (uint8_t)((*b & 0xF0) | h);
    } else {
        switch (c) {
        case DC_SMP1: case DC_SMP2:
            if (h > 8) return TRUE;
            ed_checkpoint(e);
            r[c == DC_SMP1 ? DROW_SAMPLE1 : DROW_SAMPLE2] = (uint8_t)h;
            break;
        case DC_VOL1: case DC_VOL2:
            if (h > 8) return TRUE;
            ed_checkpoint(e);
            r[c == DC_VOL1 ? DROW_VOL1 : DROW_VOL2] = h ? (uint8_t)h : MYM_VOL_ZERO;
            break;
        default: return FALSE;
        }
    }
done:
    ed_changed(e);
    step_down(e);
    return TRUE;
}

/* Delete and its variants (3.1) */
static void delete_key(Editor *e, gboolean shift, gboolean ctrl, gboolean alt)
{
    uint8_t *r = cursor_row(e);
    if (!e->edit || !r) return;
    ed_checkpoint(e);
    int t = track5(e), c = e->col;
    if (t < 3) {
        if (shift) memset(r, 0, MYM_ROWBYTES);
        else if (ctrl) memset(r + 2, 0, 6);
        else if (alt) { if (c <= YC_FX1V2) r[ROW_FX1] = r[ROW_FX1V] = 0; else r[ROW_FX2] = r[ROW_FX2V] = 0; }
        else if (c == YC_VOL) r[ROW_VOL] = 0;
        else r[ROW_NOTE] = r[ROW_INST] = 0;
    } else {
        int b = t == 4 ? 3 : 0;
        gboolean vol = c == DC_VOL1 || c == DC_VOL2;
        if (shift) memset(r + b, 0, 3);
        else if (ctrl) r[b + 2] = 0;
        else if (alt) ;
        else if (vol) r[b + 2] = 0;
        else r[b] = r[b + 1] = 0;
    }
    ed_changed(e);
    step_down(e);
}

/* Insert / Backspace on the cursor's track; with Ctrl on every track (each pattern once) (3.2-3.4) */
static void shift_key(Editor *e, gboolean insert, gboolean all)
{
    if (!e->edit) return;
    MymSong *s = e->song;
    ed_checkpoint(e);
    if (all) {
        bool done[256] = {0};
        for (int t = 0; t < 4; t++) {
            int p = s->state[ST_CURPATT + t];
            if (done[p] || p >= MYM_REAL_PATTERNS) continue;
            done[p] = true;
            mym_rows_shift(s, p, t < 3 ? t : 5, e->row, insert);
        }
    } else {
        int p = s->state[ST_CURPATT + e->track];
        if (p < MYM_REAL_PATTERNS) mym_rows_shift(s, p, track5(e), e->row, insert);
    }
    ed_changed(e);
    if (!insert) move_row(e, -1);
}

/* CapsLock: note off on a note column (2.5) */
static void note_off(Editor *e)
{
    uint8_t *r = cursor_row(e);
    if (!e->edit || !r) return;
    int t = track5(e);
    if (!(e->col == 0 || (t == 4 && e->col == DC_NOTE2))) return;
    ed_checkpoint(e);
    r[t == 4 ? 3 : 0] = MYM_NOTE_OFF;
    ed_changed(e);
    step_down(e);
}

/* ---------------------------------------------------------------- clipboards (4) */
static uint8_t trackbuf[MYM_ROWS][MYM_ROWBYTES];
static uint8_t pattbuf[4][MYM_ROWS][MYM_ROWBYTES];
static uint8_t blockbuf[5][MYM_ROWS][MYM_ROWBYTES];
static int block_tracks, block_rows;

/* F3 cut, F4 copy, F5 paste; scope 0 track (Shift), 1 pattern (Ctrl), 2 block (Alt) */
static void clipboard(Editor *e, int scope, int op)
{
    MymSong *s = e->song;
    const uint8_t *pats = s->state + ST_CURPATT;
    uint8_t mask = s->state[ST_COLMASK];
    int mode = s->state[ST_PASTEMODE] > 2 ? 0 : s->state[ST_PASTEMODE];
    int t5 = track5(e);
    if (op != 4) ed_checkpoint(e);
    if (scope == 0) {
        if (op != 5) {
            if (pats[e->track] >= MYM_REAL_PATTERNS) return;
            mym_clip_read(s, pats, t5, 0, MYM_ROWS, trackbuf);
            if (op == 3) mym_clip_clear(s, pats, t5, 0, MYM_ROWS, mask);
        } else
            mym_clip_paste(s, pats, t5, 0, MYM_ROWS, (const uint8_t (*)[MYM_ROWBYTES])trackbuf, mask, mode);
    } else if (scope == 1) {
        gboolean dma = s->state[ST_DMAMODE] != 0;
        for (int t = 0; t < (dma ? 4 : 3); t++) {
            if (op != 5) {
                if (t < 3) {
                    mym_clip_read(s, pats, t, 0, MYM_ROWS, pattbuf[t]);
                    if (op == 3) mym_clip_clear(s, pats, t, 0, MYM_ROWS, mask);
                } else {
                    for (int r = 0; r < MYM_ROWS; r++) memcpy(pattbuf[3][r], mym_row(s, pats[3], r), MYM_ROWBYTES);
                    if (op == 3) {
                        mym_clip_clear(s, pats, 3, 0, MYM_ROWS, mask);
                        mym_clip_clear(s, pats, 4, 0, MYM_ROWS, mask);
                    }
                }
            } else if (t < 3)
                mym_clip_paste(s, pats, t, 0, MYM_ROWS, (const uint8_t (*)[MYM_ROWBYTES])pattbuf[t], mask, mode);
            else {
                uint8_t ch2[MYM_ROWS][MYM_ROWBYTES] = {{0}};
                for (int r = 0; r < MYM_ROWS; r++) memcpy(ch2[r], pattbuf[3][r] + 3, 3);
                mym_clip_paste(s, pats, 3, 0, MYM_ROWS, (const uint8_t (*)[MYM_ROWBYTES])pattbuf[3], mask, mode);
                mym_clip_paste(s, pats, 4, 0, MYM_ROWS, (const uint8_t (*)[MYM_ROWBYTES])ch2, mask, mode);
            }
        }
    } else if (op != 5) {
        block_tracks = block_rows = 0;
        if (e->blk_last < e->blk_first || !e->blk_mask) return;
        int n = e->blk_last - e->blk_first + 1;
        for (int t = 0; t < 5; t++) {
            if (!(e->blk_mask & (1 << t))) continue;
            mym_clip_read(s, pats, t, e->blk_first, n, blockbuf[block_tracks++]);
            if (op == 3) mym_clip_clear(s, pats, t, e->blk_first, n, mask);
        }
        block_rows = n;
    } else {
        if (!block_tracks || !block_rows) return;
        for (int k = 0; k < block_tracks && t5 + k < 5; k++)
            mym_clip_paste(s, pats, t5 + k, e->row, block_rows, (const uint8_t (*)[MYM_ROWBYTES])blockbuf[k], mask, mode);
    }
    if (op != 4) ed_changed(e);
    static const char *W[3] = {"track", "pattern", "block"}, *O[3] = {"cut", "copied", "pasted"};
    ed_status(e, "The %s %s", W[scope], O[op - 3]);
}

/* Shift/Ctrl/Alt + F1 F2 (all instruments) or F7 F8 (the current one): a semitone down / up on the track,
 * the pattern (all tracks) or the block (4.6) */
static void transpose_key(Editor *e, int scope, gboolean all, int d)
{
    MymSong *s = e->song;
    int mask = scope == 0 ? 1 << track5(e) : scope == 1 ? 0x1F : e->blk_mask;
    int first = scope == 2 ? e->blk_first : 0, last = scope == 2 ? e->blk_last : MYM_ROWS - 1;
    if (!all) mask &= in_dma(e) ? 0x18 : 0x07;
    ed_checkpoint(e);
    int n = mym_transpose_tracks(s, s->state + ST_CURPATT, mask, first, last, s->state[ST_CURINST],
                                 inst_panel_sample() + 1, all, d);
    if (!n) g_ptr_array_remove_index(e->undo, e->undo->len - 1);
    else ed_changed(e);
    ed_status(e, "%d note%s a semitone %s", n, n == 1 ? "" : "s", d > 0 ? "up" : "down");
}

/* ---------------------------------------------------------------- block marking: Alt + arrows (4.4) */
static void mark(Editor *e, guint kv)
{
    if (scroll_playing(e)) return;
    if (!e->marking) {                          /* a new block, from the cursor */
        e->marking = TRUE;
        e->blk_mask = 1 << track5(e);
        e->blk_first = e->blk_last = e->row;
    }
    int t = track5(e);
    gboolean dma = ed_shown_tracks(e) == 4;
    switch (kv) {
    case GDK_KEY_Down:
        if (e->row == MYM_ROWS - 1) break;
        if (e->blk_last < e->blk_first) e->blk_first--;
        e->row++;
        e->blk_last = e->row;
        break;
    case GDK_KEY_Up:
        if (e->row == 0) { e->blk_last = -1; break; }
        if (e->blk_last < e->blk_first) e->blk_first--;
        e->blk_last--;
        e->row--;
        break;
    case GDK_KEY_Right:
        if (t < 2) { e->track = t + 1; e->blk_mask |= 1 << (t + 1); if (t == 0) e->col = 0; }
        else if (t == 2) { if (dma) { e->track = 3; e->col = DC_NOTE1; e->blk_mask |= 8; } else e->col = 0; }
        else if (t == 3) { e->col = DC_NOTE2; e->blk_mask |= 16; }
        break;
    case GDK_KEY_Left:
        e->blk_mask &= ~(1 << t);
        if (t <= 1) { e->track = 0; e->col = 0; }
        else if (t == 2) e->track = 1;
        else if (t == 3) { e->track = 2; e->col = MIN(e->col, YC_INST2); }
        else e->col -= 3;
        break;
    }
}

/* the line under the channels: what the field under the cursor holds, in words (escaped for markup) */
static void inst_desc(MymSong *s, int n, GString *g)
{
    char name[17] = {0};
    memcpy(name, mym_inst(s, n) + IN_NAME, IN_NAMELEN);
    char *esc = g_markup_escape_text(name, -1);
    g_string_append_printf(g, "<span foreground='" F_INST "'>instrument %02X</span>%s%s", n, name[0] ? " · " : "", esc);
    g_free(esc);
}

static void field_info(Editor *e, GString *g)
{
    MymSong *s = e->song;
    uint8_t *r = cursor_row(e);
    int p = ed_current_pattern(e, e->track);
    g_string_append_printf(g, "<b>%s</b> · pattern %02X · row %02X · ", mym_track_name(e->track), p, e->row);
    if (!r) {
        g_string_append(g, "a preset pattern: choose a pattern number above the channel to edit one");
        return;
    }
    char nt[4];
    if (e->track < MYM_YM_TRACKS) {
        int c = e->col;
        if (c == YC_NOTE) {
            if (r[ROW_NOTE] == MYM_NOTE_OFF) g_string_append(g, "<span foreground='" F_OFF "'>note off</span>");
            else if (r[ROW_NOTE]) {
                mym_note_text(r[ROW_NOTE], nt);
                g_string_append_printf(g, "note <span foreground='" F_NOTE "'>%s</span>", nt);
                if (r[ROW_INST]) { g_string_append(g, " with "); inst_desc(s, r[ROW_INST], g); }
            } else g_string_append(g, "no note: type one (Z..M, Q..P), Caps Lock for a note off");
        } else if (c == YC_INST1 || c == YC_INST2) {
            if (r[ROW_INST]) inst_desc(s, r[ROW_INST], g);
            else g_string_append(g, "no instrument: the last one plays on (01-20 in hex)");
        } else if (c == YC_VOL) {
            if (r[ROW_VOL]) g_string_append_printf(g, "<span foreground='" F_VOL "'>volume %X</span>: attenuation (0 loudest, F quietest)", r[ROW_VOL] & 15);
            else g_string_append(g, "volume unchanged: a digit sets the attenuation (0 loudest)");
        } else {
            int t = c <= YC_FX1V2 ? r[ROW_FX1] : r[ROW_FX2], v = c <= YC_FX1V2 ? r[ROW_FX1V] : r[ROW_FX2V];
            const char *h = t ? mym_fx_help((uint8_t)t) : NULL;
            if (!t) g_string_append(g, "no effect: a letter or digit sets one (Help → FX lists them)");
            else {
                char *esc = g_markup_escape_text(h ? h : "an effect maxYMiser doesn't have", -1);
                g_string_append_printf(g, "<span foreground='" F_FX "'>%c</span><span foreground='" F_FXV "'>%02X</span>: %s",
                                       t, v, esc);
                g_free(esc);
                if (t && strchr("LAVMNFI8", t)) {
                    if (v) g_string_append_printf(g, " · sequence %02X: %d steps", v, mym_seq_length(s, v));
                    else g_string_append(g, " · sequence 00: none");
                }
            }
        }
    } else {
        int base = e->col >= DC_NOTE2 ? 3 : 0, k = e->col - (base ? DC_NOTE2 : DC_NOTE1);
        g_string_append_printf(g, "channel %d · ", base ? 2 : 1);
        if (k == 0) {
            if (r[base] == MYM_NOTE_OFF) g_string_append(g, "<span foreground='" F_OFF "'>note off</span>");
            else if (r[base]) { mym_note_text(r[base], nt); g_string_append_printf(g, "note <span foreground='" F_NOTE "'>%s</span> (C-4 plays a sample at its own rate)", nt); }
            else g_string_append(g, "no note");
        } else if (k == 1) {
            int n = r[base + 1];
            if (n) g_string_append_printf(g, "<span foreground='" F_INST "'>sample %d</span>: %u bytes", n, mym_sample_len(s, n - 1));
            else g_string_append(g, "no sample (1-8)");
        } else {
            if (r[base + 2]) g_string_append_printf(g, "<span foreground='" F_VOL "'>volume %X</span>: 0 loudest; up to the DMA volume levels (Config)", r[base + 2] & 15);
            else g_string_append(g, "volume unchanged");
        }
    }
}

static void describe_cursor(Editor *e)
{
    if (!e->info || !e->pattern) return;
    GString *g = g_string_new(NULL);
    field_info(e, g);
    gtk_label_set_markup(GTK_LABEL(e->info), g->str);
    g_string_free(g, TRUE);
}

void pattern_view_describe(Editor *e) { describe_cursor(e); }

/* the keypad (7.1) and Ctrl/Shift + Up/Down (7.2): instruments, and in the DMA track its sample */
static gboolean keypad(Editor *e, int sc, gboolean ctrl)
{
    MymSong *s = e->song;
    int inst = s->state[ST_CURINST], bank = s->state[ST_INSTBANK] & 3;
    static const struct { uint8_t sc, n; } NUM[] = {{0x4F, 1}, {0x50, 2}, {0x51, 3}, {0x4B, 4}, {0x4C, 5},
                                                   {0x4D, 6}, {0x47, 7}, {0x48, 8}};
    for (size_t i = 0; i < G_N_ELEMENTS(NUM); i++)
        if (NUM[i].sc == sc) {
            if (in_dma(e)) inst_panel_set_sample(NUM[i].n - 1);
            else ed_select_instrument(e, bank * 8 + NUM[i].n);
            return TRUE;
        }
    switch (sc) {
    /* / and *: banks 3 and 4; with Ctrl, banks 1 and 2 (the ST's ( and ), which a PC's keypad hasn't got) */
    case 0x62: s->state[ST_INSTBANK] = ctrl ? 0 : 2; inst_panel_refresh(e); return TRUE;
    case 0x37: s->state[ST_INSTBANK] = ctrl ? 1 : 3; inst_panel_refresh(e); return TRUE;
    case 0x60: s->state[ST_INSTBANK] = (uint8_t)((bank + 1) & 3); inst_panel_refresh(e); return TRUE;   /* Enter */
    case 0x52: if (!in_dma(e)) ed_select_instrument(e, 0); return TRUE;      /* 0 */
    case 0x4A: case 0x4E: {                                                     /* - + */
        int d = sc == 0x4E ? 1 : -1;
        if (in_dma(e)) inst_panel_set_sample((inst_panel_sample() + d) & 7);
        else ed_select_instrument(e, d > 0 ? (inst >= 32 ? 1 : inst + 1) : (inst <= 1 ? 32 : inst - 1));
        return TRUE;
    }
    case 0x53:                                                                  /* . */
        ed_checkpoint(e);
        if (in_dma(e)) mym_sample_clear(s, inst_panel_sample());
        else if (inst) {
            uint8_t *r = mym_inst(s, inst);
            memset(r, 0, MYM_INSTBYTES);
            r[IN_SEQSPEED] = 1;
            r[IN_DIGIRATE] = 0x20;
        }
        ed_changed(e);
        inst_panel_refresh(e);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_key(GtkEventControllerKey *ctl, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)ctl;
    Editor *e = data;
    MymSong *s = e->song;
    gboolean ctrl = (mods & GDK_CONTROL_MASK) != 0, alt = (mods & GDK_ALT_MASK) != 0;
    gboolean shift = (mods & GDK_SHIFT_MASK) != 0;
    int sc = scancode(code);
    if (keypad(e, sc, ctrl)) goto done;
    switch (kv) {
    case GDK_KEY_Up: case GDK_KEY_Down: {
        int d = kv == GDK_KEY_Down ? 1 : -1;
        if (alt) { mark(e, kv); break; }
        if (ctrl || shift) {                    /* previous / next instrument (DMA: sample) */
            int inst = s->state[ST_CURINST];
            if (in_dma(e)) inst_panel_set_sample((inst_panel_sample() + d) & 7);
            else ed_select_instrument(e, d > 0 ? (inst >= 32 ? 1 : inst + 1) : (inst <= 1 ? 32 : inst - 1));
            break;
        }
        if (!scroll_playing(e)) move_row(e, d);
        break;
    }
    case GDK_KEY_Left: case GDK_KEY_Right: {
        int d = kv == GDK_KEY_Right ? 1 : -1;
        if (shift) change_pattern(e, d);
        else if (ctrl) change_songpos(e, d);
        else if (alt) mark(e, kv);
        else move_col(e, d);
        break;
    }
    case GDK_KEY_Page_Up: if (!scroll_playing(e)) move_row(e, -16); break;     /* Help */
    case GDK_KEY_Page_Down: if (!scroll_playing(e)) move_row(e, 16); break;    /* Undo */
    case GDK_KEY_Home: if (!scroll_playing(e)) e->row = 0; break;              /* ClrHome */
    case GDK_KEY_End: if (!scroll_playing(e)) e->row = MYM_ROWS - 1; break;    /* (a PC's End) */
    case GDK_KEY_Tab: tab(e, FALSE); break;
    case GDK_KEY_ISO_Left_Tab: tab(e, TRUE); break;
    case GDK_KEY_Escape: e->blk_mask = 0; break;
    case GDK_KEY_Delete: delete_key(e, shift, ctrl, alt); break;
    case GDK_KEY_Insert: shift_key(e, TRUE, ctrl); break;
    case GDK_KEY_BackSpace: shift_key(e, FALSE, ctrl); break;
    case GDK_KEY_Caps_Lock: note_off(e); break;
    case GDK_KEY_F1: case GDK_KEY_F2: case GDK_KEY_F3: case GDK_KEY_F4: case GDK_KEY_F5:
    case GDK_KEY_F6: case GDK_KEY_F7: case GDK_KEY_F8: case GDK_KEY_F9: {
        int n = (int)(kv - GDK_KEY_F1) + 1;
        int scope = alt ? 2 : ctrl ? 1 : shift ? 0 : -1;
        if (scope < 0) {                        /* octave; F9: drum entry (octave 8) */
            s->state[ST_OCTAVE] = (uint8_t)(n - 1);
            ed_refresh_controls(e);
            if (e->sound) player_sync(s);
            ed_status(e, n == 9 ? "Drum entry: every key enters C-4, each with its own instrument" : "Octave %d", n - 1);
        } else if (n >= 3 && n <= 5)
            clipboard(e, scope, n);
        else if (n == 1 || n == 2)
            transpose_key(e, scope, TRUE, n == 2 ? 1 : -1);
        else if (n == 7 || n == 8)
            transpose_key(e, scope, FALSE, n == 8 ? 1 : -1);
        break;
    }
    default:
        if (ctrl || alt) {
            if (alt && !ctrl) {                 /* Alt+Q/W/E/R/T: to a track */
                static const int SC[5] = {SC_Q, SC_W, SC_E, SC_R, SC_T};
                for (int i = 0; i < 5; i++)
                    if (sc == SC[i]) { to_track5(e, i); goto done; }
            }
            return FALSE;
        }
        if (sc == SC_GRAVE) {                   /* ` : add +1 (Shift: -1), 0..16 */
            int a = s->state[ST_ADD];
            s->state[ST_ADD] = (uint8_t)(shift ? (a ? a - 1 : 16) : (a >= 16 ? 0 : a + 1));
            ed_refresh_controls(e);
            break;
        }
        if (shift) {                            /* Shift + letters: mutes, N, S (2.6) */
            static const int SC[5] = {SC_Q, SC_W, SC_E, SC_R, SC_T};
            for (int i = 0; i < 5; i++)
                if (sc == SC[i]) { toggle_mutes(e, (uint8_t)(1 << i)); goto done; }
            if (sc == SC_N) { new_patterns(e, FALSE); break; }
            if (sc == SC_S) {
                s->state[ST_SCROLL] = s->state[ST_SCROLL] ? 0 : 0xFF;
                ed_refresh_controls(e);
                ed_status(e, "Scroll %s", s->state[ST_SCROLL] ? "on" : "off");
                break;
            }
            return note_key(sc) >= 0;           /* (Shift + a note key: nothing) */
        }
        if (note_key(sc) >= 0 && (e->track < 3 ? e->col == YC_NOTE : (e->col == DC_NOTE1 || e->col == DC_NOTE2))) {
            enter_note(e, sc);
            break;
        }
        if (!enter_digit(e, kv, sc))
            return note_key(sc) >= 0 || hex_key(kv) >= 0;
        break;
    }
done:
    describe_cursor(e);
    gtk_widget_queue_draw(e->pattern);
    return TRUE;
}

/* a channel muted or heard again (mask: bits 0-2 the YM channels, 3-4 the DMA's two) */
static void toggle_mutes(Editor *e, uint8_t mask)
{
    MymSong *s = e->song;
    if ((s->state[ST_MUTES] & mask) == mask) s->state[ST_MUTES] &= (uint8_t)~mask;
    else s->state[ST_MUTES] |= mask;
    if (e->sound) player_sync(s);
    ed_refresh_controls(e);
    gtk_widget_queue_draw(e->pattern);
}

/* a channel soloed: the others shown muted; soloed already, all heard again */
static void solo(Editor *e, uint8_t mask)
{
    MymSong *s = e->song;
    uint8_t all = ed_shown_tracks(e) > 3 ? 0x1F : 0x07;
    if ((s->state[ST_MUTES] & all) == (all & ~mask)) s->state[ST_MUTES] &= (uint8_t)~all;
    else s->state[ST_MUTES] = (uint8_t)((s->state[ST_MUTES] & ~all) | (all & ~mask));
    if (e->sound) player_sync(s);
    ed_refresh_controls(e);
    gtk_widget_queue_draw(e->pattern);
}

/* a note key let go: the note it auditioned stops (2.1) */
static void on_release(GtkEventControllerKey *ctl, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)ctl;
    Editor *e = data;
    if (kv == GDK_KEY_Alt_L || kv == GDK_KEY_Alt_R || kv == GDK_KEY_Meta_L || kv == GDK_KEY_ISO_Level3_Shift)
        e->marking = FALSE;
    if (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SHIFT_MASK)) return;
    if (note_key(scancode(code)) >= 0 && e->song->state[ST_OCTAVE] != 8)
        ed_jam_release(e, e->track, track5(e) == 4);
}

/* right-click a cell (a channel's row: note, instrument, volume, effects; on the DMA track one channel's note,
 * sample, volume): copy, paste or clear it, every column of it. Inside the marked block: cut, copy, paste or
 * clear the block (as Alt+F3/F4/F5, by Adv. Edit's columns and paste mode). */
static uint8_t cellbuf[1][MYM_ROWBYTES];
static int cell_kind = -1;                      /* what's copied: 0 a YM cell, 1 a DMA one; -1 nothing */
static GtkWidget *cell_pop, *cell_box;

static void cell_do(GtkButton *b, gpointer d)
{
    (void)b;
    Editor *e = g_object_get_data(G_OBJECT(cell_pop), "editor");
    int what = GPOINTER_TO_INT(d), t5 = track5(e);
    gtk_popover_popdown(GTK_POPOVER(cell_pop));
    MymSong *s = e->song;
    const uint8_t *pats = s->state + ST_CURPATT;
    if (what >= 10) {                           /* the block: 10 cut, 11 copy, 12 paste, 13 clear */
        if (what < 13) clipboard(e, 2, what - 7);
        else {
            ed_checkpoint(e);
            for (int t = 0; t < 5; t++)
                if (e->blk_mask & (1 << t))
                    mym_clip_clear(s, pats, t, e->blk_first, e->blk_last - e->blk_first + 1, s->state[ST_COLMASK]);
            ed_changed(e);
            ed_status(e, "The block cleared (Undo brings it back)");
        }
    } else if (what == 0) {
        mym_clip_read(s, pats, t5, e->row, 1, cellbuf);
        cell_kind = t5 >= 3;
        ed_status(e, "Cell copied");
        return;
    } else {
        ed_checkpoint(e);
        if (what == 1) mym_clip_paste(s, pats, t5, e->row, 1, (const uint8_t (*)[MYM_ROWBYTES])cellbuf, 0xFF, 0);
        else mym_clip_clear(s, pats, t5, e->row, 1, 0xFF);
        ed_changed(e);
        ed_status(e, what == 1 ? "Cell pasted (Undo takes it back)" : "Cell cleared (Undo brings it back)");
    }
    describe_cursor(e);
    gtk_widget_queue_draw(e->pattern);
}

static void cell_item(const char *label, int what, bool on, const char *tip)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(b, "flat");
    gtk_widget_set_sensitive(b, on);
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", G_CALLBACK(cell_do), GINT_TO_POINTER(what));
    gtk_box_append(GTK_BOX(cell_box), b);
}

static void cell_menu(Editor *e, double x, double y)
{
    if (!cell_pop) {
        cell_pop = gtk_popover_new();
        gtk_popover_set_has_arrow(GTK_POPOVER(cell_pop), FALSE);
        cell_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_popover_set_child(GTK_POPOVER(cell_pop), cell_box);
        gtk_widget_set_parent(cell_pop, e->pattern);
        g_object_set_data(G_OBJECT(cell_pop), "editor", e);
    }
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(cell_box))) gtk_box_remove(GTK_BOX(cell_box), c);
    bool real = cursor_row(e) != NULL, dma = track5(e) >= 3;
    bool in_block = e->blk_mask && (e->blk_mask & (1 << track5(e))) && e->row >= e->blk_first && e->row <= e->blk_last;
    if (in_block) {
        cell_item("Cut block", 10, true, "Copy it, then clear Adv. Edit's columns in it (Alt+F3)");
        cell_item("Copy block", 11, true, "Alt+F4");
        cell_item("Paste block here", 12, block_tracks > 0, "From this cell (Alt+F5)");
        cell_item("Clear block", 13, true, "Clear Adv. Edit's columns in it");
    } else {
        cell_item("Copy cell", 0, real, NULL);
        cell_item("Paste cell", 1, real && cell_kind == dma, cell_kind >= 0 && cell_kind != dma
                  ? (dma ? "The cell copied is a YM one" : "The cell copied is a DMA one") : NULL);
        cell_item("Clear cell", 2, real, NULL);
        if (block_tracks > 0) {
            gtk_box_append(GTK_BOX(cell_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
            cell_item("Paste block here", 12, true, "The block copied, from this cell (Alt+F5)");
        }
        if (!real) ed_status(e, "A preset pattern: choose a pattern number above the channel to edit one");
    }
    gtk_popover_set_pointing_to(GTK_POPOVER(cell_pop), &(GdkRectangle){(int)x, (int)y, 1, 1});
    gtk_popover_popup(GTK_POPOVER(cell_pop));
}

static void on_click(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    View *v = data;
    Editor *e = v->e;
    gtk_widget_grab_focus(e->pattern);
    int h = gtk_widget_get_height(e->pattern) - HEAD * v->ch;
    int visible = h / v->ch;
    int cx = (int)(x / v->cw);
    bool right = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g)) == GDK_BUTTON_SECONDARY;
    if (y < v->ch) {                            /* a channel's name: mute it (right: solo it), or hear it again */
        for (int t = 0; t < ed_shown_tracks(e); t++)
            if (x >= track_x(t) * v->cw - GAP / 2.0 * v->cw && x < (track_x(t) + track_chars(t) + GAP / 2.0) * v->cw)
                (right ? solo : toggle_mutes)(e, t < 3 ? (uint8_t)(1 << t) : 0x18);
        return;
    }
    if (y < HEAD * v->ch)
        return;
    int row = e->row - visible / 2 + (int)((y - HEAD * v->ch) / v->ch);
    if (row >= 0 && row < MYM_ROWS)
        e->row = row;
    for (int t = 0; t < ed_shown_tracks(e); t++)
        for (int c = 0; c < track_columns(t); c++) {
            int x0 = track_x(t) + column_x(t, c);
            if (cx >= x0 && cx < x0 + column_w(t, c) + 1) {
                e->track = t;
                e->col = c;
            }
        }
    if (right) {                                /* a cell's menu, the cursor moved there first */
        describe_cursor(e);
        gtk_widget_queue_draw(e->pattern);
        cell_menu(e, x, y);
        return;
    }
    uint8_t *r = n == 2 ? cursor_row(e) : NULL;
    if (r && e->track < 3 && (e->col == YC_INST1 || e->col == YC_INST2) && r[ROW_INST] >= 1 && r[ROW_INST] <= 32)
        ed_select_instrument(e, r[ROW_INST]);        /* a double-click on an instrument number: pick it */
    else if (r && e->track == 3 && (e->col == DC_SMP1 || e->col == DC_SMP2)) {
        int smp = r[e->col == DC_SMP1 ? DROW_SAMPLE1 : DROW_SAMPLE2];
        if (smp >= 1 && smp <= 8) inst_panel_set_sample(smp - 1);   /* (a DMA sample: its DIGIDRUMS slot) */
    }
    describe_cursor(e);
    gtk_widget_queue_draw(e->pattern);
}

/* the text size: Ctrl+= / Ctrl+- / Ctrl+0 and Ctrl+scroll (8-28 points, 12 by default; remembered) */
static void set_size(View *v, int pt)
{
    pt = pt < 8 ? 8 : pt > 28 ? 28 : pt;
    pango_font_description_set_size(v->font, pt * PANGO_SCALE);
    PangoLayout *lay = gtk_widget_create_pango_layout(v->e->pattern, "0");
    pango_layout_set_font_description(lay, v->font);
    pango_layout_get_pixel_size(lay, &v->cw, &v->ch);
    g_object_unref(lay);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(v->e->pattern), track_x(MYM_TRACKS) * v->cw);
    char t[8];
    g_snprintf(t, sizeof t, "%d", pt);
    setting_set("view", "pattern-size", t);
    gtk_widget_queue_draw(v->e->pattern);
}

void pattern_view_zoom(Editor *e, int step)
{
    View *v = view_of(e);
    int pt = pango_font_description_get_size(v->font) / PANGO_SCALE;
    set_size(v, step ? pt + step : 12);
    ed_status(e, "Pattern text %d pt (Ctrl+= / Ctrl+- / Ctrl+0)", pango_font_description_get_size(v->font) / PANGO_SCALE);
}

static gboolean on_scroll(GtkEventControllerScroll *c, double dx, double dy, gpointer data)
{
    (void)dx;
    Editor *e = data;
    if (gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(c)) & GDK_CONTROL_MASK) {
        pattern_view_zoom(e, dy < 0 ? 1 : -1);
        return TRUE;
    }
    move_row(e, dy > 0 ? 1 : -1);
    gtk_widget_queue_draw(e->pattern);
    return TRUE;
}

static void view_free(gpointer p)
{
    View *v = p;
    pango_font_description_free(v->font);
    g_free(v);
}

GtkWidget *pattern_view_new(Editor *e)
{
    View *v = g_new0(View, 1);
    v->e = e;
    v->font = pango_font_description_from_string("Monospace 12");
    char *size = setting_get("view", "pattern-size");
    if (size) pango_font_description_set_size(v->font, CLAMP(atoi(size), 8, 28) * PANGO_SCALE);
    g_free(size);
    GtkWidget *area = gtk_drawing_area_new();
    e->pattern = area;
    PangoLayout *lay = gtk_widget_create_pango_layout(area, "0");
    pango_layout_set_font_description(lay, v->font);
    pango_layout_get_pixel_size(lay, &v->cw, &v->ch);
    g_object_unref(lay);
    g_object_set_data_full(G_OBJECT(area), "view", v, view_free);
    int width = track_x(MYM_TRACKS) * v->cw;
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), width);
    gtk_widget_set_hexpand(area, TRUE);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_focusable(area, TRUE);
    gtk_widget_set_focus_on_click(area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw, v, NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key), e);
    g_signal_connect(k, "key-released", G_CALLBACK(on_release), e);
    gtk_widget_add_controller(area, k);
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);   /* (left and right) */
    g_signal_connect(click, "pressed", G_CALLBACK(on_click), v);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    GtkEventController *sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(sc, "scroll", G_CALLBACK(on_scroll), e);
    gtk_widget_add_controller(area, sc);
    return area;
}
