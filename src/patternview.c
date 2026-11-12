/* The channels: maxYMiser's three YM tracks side by side (and the STe DMA track when STe DMA is on), each
 * headed "CHAN n" and the pattern it shows, 64 rows drawn with Pango in a monospace font, edited with
 * maxYMiser's (FastTracker 2's) keys. Cells read as maxYMiser shows them: "C-4 05 - S07 000". */
#include <string.h>

#include "ui.h"

#define GUTTER 3            /* row numbers */
#define GAP 2               /* between tracks */
#define HEAD 1              /* the header line */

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
int track_chars(int t) { return t < MYM_YM_TRACKS ? 16 : 15; }

static int track_x(int t)
{
    int x = GUTTER + GAP;
    for (int i = 0; i < t; i++)
        x += track_chars(i) + GAP;
    return x;
}

int ed_current_pattern(Editor *e, int track) { return e->song->state[ST_CURPATT + track]; }

/* the text of a row of a track, as maxYMiser shows it: "C-4 05 - S07 000" ("---" no note, a blank
 * instrument, "-" no volume, "000" no effect) */
static void row_text(const uint8_t *r, int track, char *out)
{
    char n[4], n2[4];
    if (track < MYM_YM_TRACKS) {
        mym_note_text(r[ROW_NOTE], n);
        char inst[3] = "  ", vol[2] = "-", f1[4] = "000", f2[4] = "000";
        if (r[ROW_INST])
            g_snprintf(inst, 3, "%02X", r[ROW_INST]);
        if (r[ROW_VOL])
            g_snprintf(vol, 2, "%X", r[ROW_VOL] & 0x0F);
        if (r[ROW_FX1])
            g_snprintf(f1, 4, "%c%02X", mym_fx_char(r[ROW_FX1]), r[ROW_FX1V]);
        if (r[ROW_FX2])
            g_snprintf(f2, 4, "%c%02X", mym_fx_char(r[ROW_FX2]), r[ROW_FX2V]);
        g_snprintf(out, 17, "%s %s %s %s %s", n, inst, vol, f1, f2);
    } else {
        mym_note_text(r[DROW_NOTE1], n);
        mym_note_text(r[DROW_NOTE2], n2);
        char s1 = r[DROW_SAMPLE1] ? '0' + (r[DROW_SAMPLE1] & 0xF) : '-';
        char s2 = r[DROW_SAMPLE2] ? '0' + (r[DROW_SAMPLE2] & 0xF) : '-';
        char v1 = r[DROW_VOL1] ? "0123456789ABCDEF"[r[DROW_VOL1] & 0xF] : '-';
        char v2 = r[DROW_VOL2] ? "0123456789ABCDEF"[r[DROW_VOL2] & 0xF] : '-';
        g_snprintf(out, 16, "%s %c %c %s %c %c", n, s1, v1, n2, s2, v2);
    }
}

/* ---------------------------------------------------------------- drawing */
static void set_rgb(cairo_t *cr, double r, double g, double b, double a) { cairo_set_source_rgba(cr, r, g, b, a); }

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    View *v = data;
    Editor *e = v->e;
    MymSong *s = e->song;
    GdkRGBA fg;
    gtk_widget_get_color(GTK_WIDGET(area), &fg);
    PangoLayout *lay = gtk_widget_create_pango_layout(GTK_WIDGET(area), NULL);
    pango_layout_set_font_description(lay, v->font);
    int ntracks = ed_shown_tracks(e);
    /* the headers: CHAN n and the pattern it shows */
    for (int t = 0; t < ntracks; t++) {
        int p = ed_current_pattern(e, t);
        char head[40];
        if (p < MYM_REAL_PATTERNS)
            g_snprintf(head, sizeof head, "%-*s%02X", track_chars(t) - 2, t < 3 ? (t == 0 ? "CHAN 1" : t == 1 ? "CHAN 2" : "CHAN 3") : "STe DMA", p);
        else
            g_snprintf(head, sizeof head, "%-*s%s", track_chars(t) - 2, t < 3 ? (t == 0 ? "CHAN 1" : t == 1 ? "CHAN 2" : "CHAN 3") : "STe DMA",
                       p == MYM_PAT_NOTEOFF ? "==" : p == MYM_PAT_LOOP ? "<>" : "--");
        set_rgb(cr, fg.red, fg.green, fg.blue, 0.10);
        cairo_rectangle(cr, track_x(t) * v->cw - 2, 0, track_chars(t) * v->cw + 4, v->ch);
        cairo_fill(cr);
        set_rgb(cr, fg.red, fg.green, fg.blue, 0.95);
        pango_layout_set_text(lay, head, -1);
        cairo_move_to(cr, track_x(t) * v->cw, 0);
        pango_cairo_show_layout(cr, lay);
    }
    cairo_translate(cr, 0, HEAD * v->ch);
    h -= HEAD * v->ch;
    int visible = h / v->ch;
    int top = e->row - visible / 2;              /* the cursor row stays in the middle */
    int cury = (e->row - top) * v->ch;
    /* the cursor line */
    set_rgb(cr, 0.30, 0.55, 0.95, e->edit ? 0.45 : 0.22);
    cairo_rectangle(cr, 0, cury, w, v->ch);
    cairo_fill(cr);
    for (int i = 0; i < visible + 1; i++) {
        int row = top + i;
        if (row < 0 || row >= MYM_ROWS)
            continue;
        int y = i * v->ch;
        if (row % 16 == 0)
            set_rgb(cr, fg.red, fg.green, fg.blue, 0.10);
        else if (row % 4 == 0)
            set_rgb(cr, fg.red, fg.green, fg.blue, 0.05);
        else
            set_rgb(cr, 0, 0, 0, 0);
        cairo_rectangle(cr, 0, y, w, v->ch);
        cairo_fill(cr);
        if (e->playing && row == e->play_row && e->play_pos == e->songpos) {   /* the row playing */
            set_rgb(cr, 0.95, 0.75, 0.30, 0.30);
            cairo_rectangle(cr, 0, y, w, v->ch);
            cairo_fill(cr);
        }
        char num[4];
        g_snprintf(num, 4, "%02X", row);
        set_rgb(cr, fg.red, fg.green, fg.blue, row % 4 == 0 ? 0.9 : 0.5);
        pango_layout_set_text(lay, num, -1);
        cairo_move_to(cr, v->cw * 0.5, y);
        pango_cairo_show_layout(cr, lay);
        for (int t = 0; t < ntracks; t++) {
            int p = ed_current_pattern(e, t);
            int x = track_x(t) * v->cw;
            gboolean muted = (s->state[ST_MUTES] >> t) & 1;
            gboolean marked = e->mark_track == t && row >= MIN(e->mark_row0, e->mark_row1) &&
                              row <= MAX(e->mark_row0, e->mark_row1);
            if (marked) {
                set_rgb(cr, 0.95, 0.70, 0.25, 0.30);
                cairo_rectangle(cr, x, y, track_chars(t) * v->cw, v->ch);
                cairo_fill(cr);
            }
            if (p >= MYM_REAL_PATTERNS)
                continue;
            char text[24];
            row_text(mym_row(s, p, row), t, text);
            set_rgb(cr, fg.red, fg.green, fg.blue, muted ? 0.35 : 0.92);
            pango_layout_set_text(lay, text, -1);
            cairo_move_to(cr, x, y);
            pango_cairo_show_layout(cr, lay);
        }
    }
    /* the cursor cell */
    int cx = (track_x(e->track) + column_x(e->track, e->col)) * v->cw;
    set_rgb(cr, 1, 1, 1, 0.9);
    cairo_set_line_width(cr, 1.5);
    cairo_rectangle(cr, cx - 1, cury, column_w(e->track, e->col) * v->cw + 2, v->ch);
    cairo_stroke(cr);
    /* track separators */
    set_rgb(cr, fg.red, fg.green, fg.blue, 0.15);
    for (int t = 0; t < ntracks; t++) {
        double x = (track_x(t) - GAP / 2.0) * v->cw;
        cairo_move_to(cr, x, 0);
        cairo_line_to(cr, x, h);
        cairo_stroke(cr);
    }
    g_object_unref(lay);
}

void pattern_view_redraw(Editor *e)
{
    if (e->track >= ed_shown_tracks(e)) {
        e->track = 0;
        e->col = 0;
    }
    gtk_widget_queue_draw(e->pattern);
}

/* ---------------------------------------------------------------- keys */
/* maxYMiser's note keys (manual 6.1, a UK layout): the lower octave on Z..., the upper on Q... */
static int note_key(guint kv)
{
    static const struct { guint kv; int semi; } K[] = {
        {GDK_KEY_z, 0}, {GDK_KEY_s, 1}, {GDK_KEY_x, 2}, {GDK_KEY_d, 3}, {GDK_KEY_c, 4}, {GDK_KEY_v, 5},
        {GDK_KEY_g, 6}, {GDK_KEY_b, 7}, {GDK_KEY_h, 8}, {GDK_KEY_n, 9}, {GDK_KEY_j, 10}, {GDK_KEY_m, 11},
        {GDK_KEY_comma, 12}, {GDK_KEY_l, 13}, {GDK_KEY_period, 14}, {GDK_KEY_semicolon, 15}, {GDK_KEY_slash, 16},
        {GDK_KEY_q, 12}, {GDK_KEY_2, 13}, {GDK_KEY_w, 14}, {GDK_KEY_3, 15}, {GDK_KEY_e, 16}, {GDK_KEY_r, 17},
        {GDK_KEY_5, 18}, {GDK_KEY_t, 19}, {GDK_KEY_6, 20}, {GDK_KEY_y, 21}, {GDK_KEY_7, 22}, {GDK_KEY_u, 23},
        {GDK_KEY_i, 24}, {GDK_KEY_9, 25}, {GDK_KEY_o, 26}, {GDK_KEY_0, 27}, {GDK_KEY_p, 28},
        {GDK_KEY_bracketleft, 29}, {GDK_KEY_equal, 30}, {GDK_KEY_bracketright, 31},
    };
    for (size_t i = 0; i < G_N_ELEMENTS(K); i++)
        if (K[i].kv == kv)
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

static void move_row(Editor *e, int d)
{
    e->row = ((e->row + d) % MYM_ROWS + MYM_ROWS) % MYM_ROWS;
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

/* Shift+Left/Right: the next or previous pattern in the cursor's track (shown, not the song's) */
static void change_pattern(Editor *e, int d)
{
    int p = ed_current_pattern(e, e->track);
    p = p >= MYM_REAL_PATTERNS ? (d > 0 ? 0 : MYM_REAL_PATTERNS - 1) : (p + d + MYM_REAL_PATTERNS) % MYM_REAL_PATTERNS;
    e->song->state[ST_CURPATT + e->track] = (uint8_t)p;
}

static uint8_t *cursor_row(Editor *e)
{
    int p = ed_current_pattern(e, e->track);
    return p < MYM_REAL_PATTERNS ? mym_row(e->song, p, e->row) : NULL;
}

/* a hex digit into a byte's high (hi) or low nibble */
static void set_nibble(uint8_t *b, int v, gboolean hi) { *b = hi ? (uint8_t)((*b & 0x0F) | v << 4) : (uint8_t)((*b & 0xF0) | v); }

static gboolean enter_note(Editor *e, uint8_t *r, int semi)
{
    MymSong *s = e->song;
    int note = (s->state[ST_OCTAVE] + 1) * 12 + semi;
    if (note > MYM_NOTE_MAX)
        return FALSE;
    if (e->track < MYM_YM_TRACKS) {
        r[ROW_NOTE] = (uint8_t)note;
        if (s->state[ST_CURINST])
            r[ROW_INST] = s->state[ST_CURINST];
        if (s->state[ST_EDITVOL])
            r[ROW_VOL] = s->state[ST_EDITVOL];
    } else {
        int which = e->col >= DC_NOTE2 ? DROW_NOTE2 : DROW_NOTE1;
        r[which] = (uint8_t)note;
    }
    return TRUE;
}

/* a key in edit mode, at the cursor; TRUE if it changed the row */
static gboolean edit_key(Editor *e, guint kv, GdkModifierType mods)
{
    uint8_t *r = cursor_row(e);
    if (!r)
        return FALSE;
    int t = e->track, c = e->col;
    gboolean ym = t < MYM_YM_TRACKS;
    if (kv == GDK_KEY_Caps_Lock || kv == GDK_KEY_numbersign) {                 /* note off */
        if ((ym && c == YC_NOTE) || (!ym && (c == DC_NOTE1 || c == DC_NOTE2))) {
            r[ym ? ROW_NOTE : (c == DC_NOTE2 ? DROW_NOTE2 : DROW_NOTE1)] = MYM_NOTE_OFF;
            return TRUE;
        }
    }
    if (ym && c == YC_NOTE) {
        int semi = note_key(gdk_keyval_to_lower(kv));
        return semi >= 0 && !(mods & GDK_CONTROL_MASK) && enter_note(e, r, semi);
    }
    if (!ym && (c == DC_NOTE1 || c == DC_NOTE2)) {
        int semi = note_key(gdk_keyval_to_lower(kv));
        return semi >= 0 && enter_note(e, r, semi);
    }
    if (ym && (c == YC_FX1 || c == YC_FX2)) {
        guint u = gdk_keyval_to_upper(kv);
        if (u < 128 && mym_fx_valid((int)u)) {
            r[c == YC_FX1 ? ROW_FX1 : ROW_FX2] = (uint8_t)u;
            return TRUE;
        }
        return FALSE;
    }
    int h = hex_key(kv);
    if (h < 0)
        return FALSE;
    if (ym) {
        switch (c) {
        case YC_INST1: if (h > 2) return FALSE; set_nibble(&r[ROW_INST], h, TRUE); if (r[ROW_INST] > 32) r[ROW_INST] = 32; return TRUE;
        case YC_INST2: set_nibble(&r[ROW_INST], h, FALSE); if (r[ROW_INST] > 32) r[ROW_INST] = 32; return TRUE;
        case YC_VOL: r[ROW_VOL] = h ? (uint8_t)h : MYM_VOL_ZERO; return TRUE;
        case YC_FX1V1: case YC_FX1V2: if (!r[ROW_FX1]) return FALSE; set_nibble(&r[ROW_FX1V], h, c == YC_FX1V1); return TRUE;
        case YC_FX2V1: case YC_FX2V2: if (!r[ROW_FX2]) return FALSE; set_nibble(&r[ROW_FX2V], h, c == YC_FX2V1); return TRUE;
        }
    } else {
        switch (c) {
        case DC_SMP1: case DC_SMP2: if (h < 1 || h > 8) return FALSE; r[c == DC_SMP1 ? DROW_SAMPLE1 : DROW_SAMPLE2] = (uint8_t)h; return TRUE;
        case DC_VOL1: case DC_VOL2: r[c == DC_VOL1 ? DROW_VOL1 : DROW_VOL2] = h ? (uint8_t)h : MYM_VOL_ZERO; return TRUE;
        }
    }
    return FALSE;
}

/* Delete: the field under the cursor (maxYMiser: note or volume); Shift: the whole row of the track */
static gboolean delete_key(Editor *e, GdkModifierType mods)
{
    uint8_t *r = cursor_row(e);
    if (!r)
        return FALSE;
    if (mods & GDK_SHIFT_MASK) {
        memset(r, 0, MYM_ROWBYTES);
        return TRUE;
    }
    if (e->track < MYM_YM_TRACKS) {
        switch (e->col) {
        case YC_NOTE: r[ROW_NOTE] = 0; r[ROW_INST] = 0; break;
        case YC_INST1: case YC_INST2: r[ROW_INST] = 0; break;
        case YC_VOL: r[ROW_VOL] = 0; break;
        case YC_FX1: case YC_FX1V1: case YC_FX1V2: r[ROW_FX1] = r[ROW_FX1V] = 0; break;
        default: r[ROW_FX2] = r[ROW_FX2V] = 0; break;
        }
    } else {
        int base = e->col >= DC_NOTE2 ? DROW_NOTE2 : DROW_NOTE1;
        int off = e->col - (e->col >= DC_NOTE2 ? DC_NOTE2 : DC_NOTE1);
        r[base + off] = 0;
    }
    return TRUE;
}

/* Insert: push the track's rows down from the cursor; BackSpace: pull them up over the row above */
static void shift_rows(Editor *e, gboolean insert)
{
    int p = ed_current_pattern(e, e->track);
    if (p >= MYM_REAL_PATTERNS)
        return;
    uint8_t (*rows)[MYM_ROWBYTES] = e->song->patterns[p];
    if (insert) {
        memmove(rows[e->row + 1], rows[e->row], (size_t)(MYM_ROWS - 1 - e->row) * MYM_ROWBYTES);
        memset(rows[e->row], 0, MYM_ROWBYTES);
    } else if (e->row > 0) {
        memmove(rows[e->row - 1], rows[e->row], (size_t)(MYM_ROWS - e->row) * MYM_ROWBYTES);
        memset(rows[MYM_ROWS - 1], 0, MYM_ROWBYTES);
        e->row--;
    }
}

static void describe_cursor(Editor *e)
{
    uint8_t *r = cursor_row(e);
    int p = ed_current_pattern(e, e->track);
    if (!r) {
        ed_status(e, "%s shows a preset pattern: choose a pattern number above it to edit", mym_track_name(e->track));
        return;
    }
    const char *what = NULL;
    if (e->track < MYM_YM_TRACKS) {
        if (e->col >= YC_FX1 && e->col <= YC_FX1V2 && r[ROW_FX1])
            what = mym_fx_help(r[ROW_FX1]);
        else if (e->col >= YC_FX2 && r[ROW_FX2])
            what = mym_fx_help(r[ROW_FX2]);
        else if (e->col == YC_FX1 || e->col == YC_FX2)
            what = "Effect: a letter or digit (Help lists them)";
    }
    ed_status(e, "%s · pattern %02X · row %02X%s%s%s", mym_track_name(e->track), p, e->row,
              e->edit ? " · editing" : "", what ? " · " : "", what ? what : "");
}

static gboolean on_key(GtkEventControllerKey *ctl, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)ctl; (void)code;
    Editor *e = data;
    MymSong *s = e->song;
    gboolean ctrl = (mods & GDK_CONTROL_MASK) != 0, alt = (mods & GDK_ALT_MASK) != 0;
    gboolean shift = (mods & GDK_SHIFT_MASK) != 0;
    switch (kv) {
    case GDK_KEY_Up: if (alt) { if (e->mark_track != e->track) { e->mark_track = e->track; e->mark_row0 = e->row; } }
        move_row(e, -1); if (alt) e->mark_row1 = e->row; break;
    case GDK_KEY_Down: if (alt) { if (e->mark_track != e->track) { e->mark_track = e->track; e->mark_row0 = e->row; } }
        move_row(e, 1); if (alt) e->mark_row1 = e->row; break;
    case GDK_KEY_Left:
        if (ctrl) { ed_set_songpos(e, e->songpos - 1); break; }
        if (shift) { change_pattern(e, -1); break; }
        move_col(e, -1); break;
    case GDK_KEY_Right:
        if (ctrl) { ed_set_songpos(e, e->songpos + 1); break; }
        if (shift) { change_pattern(e, 1); break; }
        move_col(e, 1); break;
    case GDK_KEY_Tab: e->track = (e->track + 1) % ed_shown_tracks(e); e->col = 0; break;
    case GDK_KEY_ISO_Left_Tab: e->track = (e->track + ed_shown_tracks(e) - 1) % ed_shown_tracks(e); e->col = 0; break;
    case GDK_KEY_Page_Up: e->row = MAX(0, e->row - 16); break;
    case GDK_KEY_Page_Down: e->row = MIN(MYM_ROWS - 1, e->row + 16); break;
    case GDK_KEY_Home: e->row = 0; break;
    case GDK_KEY_End: e->row = MYM_ROWS - 1; break;
    case GDK_KEY_space:                       /* Stop/Edit: stops playback, else records or not */
        if (e->playing) ed_stop(e);
        else ed_set_edit(e, !e->edit);
        break;
    case GDK_KEY_Escape: e->mark_track = -1; break;
    case GDK_KEY_F1: case GDK_KEY_F2: case GDK_KEY_F3: case GDK_KEY_F4:
    case GDK_KEY_F5: case GDK_KEY_F6: case GDK_KEY_F7: case GDK_KEY_F8:
        if (shift || ctrl || alt)
            return FALSE;                     /* (transpose and cut/copy/paste: menus) */
        s->state[ST_OCTAVE] = (uint8_t)(kv - GDK_KEY_F1);
        ed_refresh_controls(e);
        break;
    case GDK_KEY_KP_Add: ed_select_instrument(e, MIN(32, s->state[ST_CURINST] + 1)); break;
    case GDK_KEY_KP_Subtract: ed_select_instrument(e, MAX(0, s->state[ST_CURINST] - 1)); break;
    case GDK_KEY_Delete:
        if (!e->edit) return TRUE;
        ed_checkpoint(e);
        if (delete_key(e, mods)) { ed_changed(e); move_row(e, s->state[ST_ADD]); }
        break;
    case GDK_KEY_Insert:
        if (!e->edit) return TRUE;
        ed_checkpoint(e); shift_rows(e, TRUE); ed_changed(e); break;
    case GDK_KEY_BackSpace:
        if (!e->edit) return TRUE;
        ed_checkpoint(e); shift_rows(e, FALSE); ed_changed(e); break;
    default:
        if (ctrl || alt)
            return FALSE;
        {
            int semi = note_key(gdk_keyval_to_lower(kv));
            gboolean notecol = e->track < MYM_YM_TRACKS ? e->col == YC_NOTE : (e->col == DC_NOTE1 || e->col == DC_NOTE2);
            if (semi >= 0 && notecol) {                 /* the note sounds as you type it (jam) */
                int note = (s->state[ST_OCTAVE] + 1) * 12 + semi;
                if (note <= MYM_NOTE_MAX)
                    ed_jam(e, note, e->track, e->col == DC_NOTE2);
            }
        }
        if (!e->edit)
            return note_key(gdk_keyval_to_lower(kv)) >= 0;
        ed_checkpoint(e);
        if (!edit_key(e, kv, mods)) {
            g_ptr_array_remove_index(e->undo, e->undo->len - 1);     /* (no change: no undo step) */
            return FALSE;
        }
        ed_changed(e);
        if (e->track < MYM_YM_TRACKS && (e->col == YC_INST1 || e->col == YC_FX1V1 || e->col == YC_FX2V1))
            e->col++;                         /* a two-digit field: on to its second digit */
        else if (e->track < MYM_YM_TRACKS && (e->col == YC_INST2 || e->col == YC_FX1V2 || e->col == YC_FX2V2))
            { e->col--; move_row(e, s->state[ST_ADD]); }
        else if (e->track < MYM_YM_TRACKS && (e->col == YC_FX1 || e->col == YC_FX2))
            e->col++;
        else
            move_row(e, s->state[ST_ADD]);
        break;
    }
    describe_cursor(e);
    gtk_widget_queue_draw(e->pattern);
    return TRUE;
}

static void on_click(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)n;
    View *v = data;
    Editor *e = v->e;
    gtk_widget_grab_focus(e->pattern);
    int h = gtk_widget_get_height(e->pattern) - HEAD * v->ch;
    int visible = h / v->ch;
    if (y < HEAD * v->ch)
        return;
    int row = e->row - visible / 2 + (int)((y - HEAD * v->ch) / v->ch);
    int cx = (int)(x / v->cw);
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
    (void)g;
    describe_cursor(e);
    gtk_widget_queue_draw(e->pattern);
}

static gboolean on_scroll(GtkEventControllerScroll *c, double dx, double dy, gpointer data)
{
    (void)c; (void)dx;
    Editor *e = data;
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
    gtk_widget_add_controller(area, k);
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_click), v);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    GtkEventController *sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(sc, "scroll", G_CALLBACK(on_scroll), e);
    gtk_widget_add_controller(area, sc);
    (void)view_of;
    return area;
}
