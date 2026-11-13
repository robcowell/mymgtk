/* The song list: maxYMiser's songs are two-dimensional (manual 5.1), each position naming a pattern for each of
 * the four tracks. Presets: Backspace the empty pattern, Caps Lock the note-off pattern, Space the jam loop. */
#include <string.h>

#include "edit.h"
#include "palette.h"
#include "ui.h"

typedef struct {
    Editor *e;
    PangoFontDescription *font;
    int cw, ch;
    int digit;              /* 0: the next hex digit is the high one */
} SongView;

/* a song list cell, as markup: a pattern number, or a preset (-- empty, == note-off, <> jam loop) */
static void cell_markup(uint8_t p, bool inside, char *out, size_t size)
{
    const char *col = !inside ? F_DIM : p == MYM_PAT_EMPTY ? F_FAINT : p == MYM_PAT_NOTEOFF ? F_OFF :
                      p == MYM_PAT_LOOP ? F_FX : p >= MYM_REAL_PATTERNS ? F_DIM : F_NOTE;
    char t[3];
    if (p == MYM_PAT_EMPTY) g_strlcpy(t, "--", 3);
    else if (p == MYM_PAT_NOTEOFF) g_strlcpy(t, "==", 3);
    else if (p == MYM_PAT_LOOP) g_strlcpy(t, "<>", 3);
    else if (p >= MYM_REAL_PATTERNS) g_strlcpy(t, "..", 3);
    else g_snprintf(t, 3, "%02X", p);
    g_snprintf(out, size, "<span foreground='%s'>%s</span>", col, p == MYM_PAT_LOOP ? "&lt;&gt;" : t);
}

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    SongView *v = data;
    Editor *e = v->e;
    MymSong *s = e->song;
    PangoLayout *lay = gtk_widget_create_pango_layout(GTK_WIDGET(area), NULL);
    pango_layout_set_font_description(lay, v->font);
    int len = s->length ? s->length : 256;
    palette_fill(cr, C_BG, 1, 0, 0, w, h);
    palette_fill(cr, C_GUTTER, 1, 0, 0, v->cw * 3.5, h);
    /* the header: each track's name over its column (fixed; the positions scroll under it) */
    palette_fill(cr, C_HEAD, 1, 0, 0, w, v->ch);
    static const char *NAMES[4] = {"1", "2", "3", "D"};
    for (int t = 0; t < 4; t++) {
        char lab[80];
        if (t == e->songtrack)                   /* the cursor's track: its name lit */
            palette_fill(cr, C_CURSOR_ROW, 1, v->cw * (0.5 + 4 + 3 * t) - 2, 0, v->cw * 2 + 4, v->ch);
        g_snprintf(lab, sizeof lab, "<span foreground='%s' weight='bold'>%s</span>",
                   t == e->songtrack ? "#FFFFFF" : F_FAINT, NAMES[t]);
        pango_layout_set_markup(lay, lab, -1);
        cairo_move_to(cr, v->cw * (0.5 + 4 + 3 * t + 0.5), 0);
        pango_cairo_show_layout(cr, lay);
    }
    cairo_translate(cr, 0, v->ch);
    h -= v->ch;
    int visible = h / v->ch;
    int top = MAX(0, e->songpos - visible / 2);
    for (int i = 0; i < visible + 1; i++) {
        int pos = top + i;
        if (pos >= MYM_SONGLEN)
            break;
        int y = i * v->ch;
        bool inside = pos < len;
        if (pos == e->songpos) {                 /* the song position: the cursor bar, its number lit */
            palette_fill(cr, C_CURSOR_ROW, gtk_widget_has_focus(GTK_WIDGET(area)) ? 0.85 : 0.55, 0, y, w, v->ch);
            palette_fill(cr, C_CURSOR_ROW, 1, 0, y, v->cw * 3.5, v->ch);
        }
        else if (pos % 4 == 0 && inside)
            palette_fill(cr, C_BEAT, 1, v->cw * 3.5, y, w, v->ch);
        if (e->playing && pos == e->play_pos)
            palette_fill(cr, C_PLAY_ROW, 0.32, 0, y, w, v->ch);
        if (e->song_count && pos >= e->song_first && pos < e->song_first + e->song_count)
            palette_fill(cr, C_BLOCK, 0.30, 0, y, w, v->ch);
        char text[400], c[4][64];
        for (int t = 0; t < 4; t++) cell_markup(s->songlist[pos][t], inside, c[t], sizeof c[t]);
        g_snprintf(text, sizeof text, "<span foreground='%s' weight='%s'>%02X</span><span foreground='%s'>%s</span> %s %s %s %s",
                   pos == e->songpos ? "#FFFFFF" : inside ? F_TEXT : F_DIM, pos == e->songpos ? "bold" : "normal", pos, F_VOL, pos == s->repeat ? "&gt;" : " ",
                   c[0], c[1], c[2], c[3]);
        pango_layout_set_markup(lay, text, -1);
        cairo_move_to(cr, v->cw * 0.5, y);
        pango_cairo_show_layout(cr, lay);
        if (pos == len - 1) {                                 /* the song's end */
            cairo_set_source_rgba(cr, 1.0, 0.48, 0.48, 0.9);
            cairo_set_line_width(cr, 1.5);
            cairo_move_to(cr, 0, y + v->ch - 0.75);
            cairo_line_to(cr, w, y + v->ch - 0.75);
            cairo_stroke(cr);
        }
    }
    /* the cursor cell */
    int y = (e->songpos - top) * v->ch;
    double x = v->cw * (0.5 + 4 + 3 * e->songtrack);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.22);
    cairo_rectangle(cr, x - 1, y, v->cw * 2 + 2, v->ch);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.95);
    cairo_set_line_width(cr, 1.5);
    cairo_rectangle(cr, x - 1, y + 0.5, v->cw * 2 + 2, v->ch - 1);
    cairo_stroke(cr);
    g_object_unref(lay);
}

void song_view_redraw(Editor *e) { gtk_widget_queue_draw(e->songgrid); }

static void set_cell(Editor *e, uint8_t value)
{
    ed_checkpoint(e);
    e->song->songlist[e->songpos][e->songtrack] = value;
    if (e->songpos >= e->song->length && e->song->length)
        e->song->length = (uint8_t)MIN(255, e->songpos + 1);
    ed_set_songpos(e, e->songpos);
    ed_changed(e);
}

/* maxYMiser's song editor keys (its own key loop, sub_21b2c): the cursor stays inside the song; two hex digits
 * make a pattern number (the cursor stays on the cell); Shift+arrows step the cell's pattern; Tab and Left/Right
 * the track; Alt+Down/Up mark positions and Alt+F3/F4/F5 cut, copy and paste them; F3/F4/F5 one entry. */
static uint8_t entry_clip[4];
static uint8_t range_clip[256][4];
static int range_n;

static void step_cell(Editor *e, int d)
{
    uint8_t *cell = &e->song->songlist[e->songpos][e->songtrack];
    if (d < 0 ? (*cell == 0 || *cell >= MYM_REAL_PATTERNS) : *cell >= 0xEF) return;
    set_cell(e, (uint8_t)(*cell + d));
}

/* Insert: a position here (a copy of this one, or empty: every track the empty preset), the rest down */
static void song_insert(Editor *e, bool empty)
{
    MymSong *s = e->song;
    if (s->length == 0xFF) { ed_status(e, "The song is as long as it can be (FF positions)"); return; }
    ed_checkpoint(e);
    memmove(s->songlist[e->songpos + 1], s->songlist[e->songpos], (size_t)(MYM_SONGLEN - 1 - e->songpos) * 4);
    if (empty) memset(s->songlist[e->songpos], MYM_PAT_EMPTY, 4);
    s->length++;
    if (e->songpos < s->repeat) s->repeat++;
    ed_set_songpos(e, e->songpos);
    ed_changed(e);
}

/* Delete: this position, the rest up */
static void song_delete(Editor *e)
{
    MymSong *s = e->song;
    if (s->length <= 1) { ed_status(e, "A song keeps at least one position"); return; }
    ed_checkpoint(e);
    memmove(s->songlist[e->songpos], s->songlist[e->songpos + 1], (size_t)(MYM_SONGLEN - 1 - e->songpos) * 4);
    memset(s->songlist[MYM_SONGLEN - 1], 0, 4);
    s->length--;
    if (e->songpos >= s->length) e->songpos--;
    if (s->repeat >= s->length) s->repeat--;
    if (e->songpos < s->repeat) s->repeat--;
    ed_set_songpos(e, e->songpos);
    ed_changed(e);
}

static gboolean on_key(GtkEventControllerKey *ctl, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)ctl;
    SongView *v = data;
    Editor *e = v->e;
    MymSong *s = e->song;
    int len = s->length ? s->length : 256;
    int tracks = s->state[ST_DMAMODE] ? 4 : 3;
    gboolean shift = (mods & GDK_SHIFT_MASK) != 0, alt = (mods & GDK_ALT_MASK) != 0;
    int sc = code >= 8 ? (int)code - 8 : 0;
    uint8_t *cell = &s->songlist[e->songpos][e->songtrack];
    switch (kv) {
    case GDK_KEY_Down:
        v->digit = 0;
        if (shift) { step_cell(e, -1); break; }
        if (alt) {                              /* mark: from here, a position more each time */
            if (e->songpos + 1 >= len) break;
            if (!e->marking) { e->marking = TRUE; e->song_first = e->songpos; e->song_count = 1; }
            e->song_count++;
            ed_set_songpos(e, e->songpos + 1);
            break;
        }
        if (e->songpos + 1 < len) ed_set_songpos(e, e->songpos + 1);
        break;
    case GDK_KEY_Up:
        v->digit = 0;
        if (shift) { step_cell(e, 1); break; }
        if (alt && e->marking) {
            if (e->songpos) { ed_set_songpos(e, e->songpos - 1); if (--e->song_count == 0) e->marking = FALSE; }
            else { e->song_count = 0; e->marking = FALSE; }
            break;
        }
        if (alt) e->song_count = 0;
        if (e->songpos) ed_set_songpos(e, e->songpos - 1);
        break;
    case GDK_KEY_Left:
        v->digit = 0;
        if (shift) step_cell(e, -1);
        else e->songtrack = (e->songtrack + tracks - 1) % tracks;
        break;
    case GDK_KEY_Right: case GDK_KEY_Tab:
        v->digit = 0;
        if (shift && kv == GDK_KEY_Right) step_cell(e, 1);
        else e->songtrack = (e->songtrack + 1) % tracks;
        break;
    case GDK_KEY_ISO_Left_Tab: v->digit = 0; e->songtrack = (e->songtrack + tracks - 1) % tracks; break;
    case GDK_KEY_Home: case GDK_KEY_Page_Up: ed_set_songpos(e, 0); break;               /* ClrHome, Help */
    case GDK_KEY_End: case GDK_KEY_Page_Down: ed_set_songpos(e, len - 1); break;        /* Undo */
    case GDK_KEY_BackSpace: v->digit = 0; set_cell(e, MYM_PAT_EMPTY); break;
    case GDK_KEY_Caps_Lock: v->digit = 0; set_cell(e, MYM_PAT_NOTEOFF); break;
    case GDK_KEY_space: v->digit = 0; if (e->songtrack < 3) set_cell(e, MYM_PAT_LOOP); break;   /* (not on DMA) */
    case GDK_KEY_Insert: song_insert(e, false); break;
    case GDK_KEY_Delete: song_delete(e); break;
    case GDK_KEY_F3: case GDK_KEY_F4: case GDK_KEY_F5:
        if (alt) {                          /* the marked positions */
            if (kv != GDK_KEY_F5) {
                if (!e->song_count) break;
                range_n = e->song_count;
                memcpy(range_clip, s->songlist[e->song_first], (size_t)range_n * 4);
                if (kv == GDK_KEY_F3) {
                    ed_checkpoint(e);
                    memset(s->songlist[e->song_first], 0xFF, (size_t)range_n * 4);
                    ed_changed(e);
                }
            } else if (range_n) {           /* (no further than the song's end) */
                ed_checkpoint(e);
                for (int k = 0; k < range_n && e->songpos + k < len; k++)
                    memcpy(s->songlist[e->songpos + k], range_clip[k], 4);
                ed_set_songpos(e, e->songpos);
                ed_changed(e);
            }
            break;
        }
        if (kv != GDK_KEY_F5) memcpy(entry_clip, s->songlist[e->songpos], 4);
        if (kv != GDK_KEY_F4) {
            ed_checkpoint(e);
            if (kv == GDK_KEY_F3) memset(s->songlist[e->songpos], 0, 4);
            else memcpy(s->songlist[e->songpos], entry_clip, 4);
            ed_set_songpos(e, e->songpos);
            ed_changed(e);
        }
        break;
    case GDK_KEY_Escape: case GDK_KEY_Return: case GDK_KEY_KP_Enter: gtk_widget_grab_focus(e->pattern); break;
    default: {
        if (sc == 0x31 && !(mods & (GDK_CONTROL_MASK | GDK_ALT_MASK))) {   /* N: the lowest unused pattern */
            int p = mym_first_unused_pattern(s);
            if (p >= 0) set_cell(e, (uint8_t)p);
            else ed_status(e, "Every pattern is in use");
            break;
        }
        guint c = gdk_keyval_to_upper(kv);
        int hx = c >= '0' && c <= '9' ? (int)(c - '0') : c >= 'A' && c <= 'F' ? (int)(c - 'A' + 10) : -1;
        if (hx < 0 || (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK)))
            return FALSE;
        if (v->digit == 0) {                /* the high digit (up to E), then the low one */
            if (hx >= 0xF) return TRUE;
            set_cell(e, (uint8_t)(hx << 4 | (*cell & 0x0F)));
        } else
            set_cell(e, (uint8_t)((*cell & 0xF0) | hx));
        v->digit ^= 1;
    }
    }
    ed_status(e, "Song position %02X of %02X · %s: %s", e->songpos, s->length, mym_track_name(e->songtrack),
              *cell == MYM_PAT_EMPTY ? "empty pattern" : *cell == MYM_PAT_NOTEOFF ? "note-off pattern" :
              *cell == MYM_PAT_LOOP ? "jam loop (skipped outside jam mode)" : "pattern");
    gtk_widget_queue_draw(e->songgrid);
    return TRUE;
}

static void on_release(GtkEventControllerKey *ctl, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)ctl; (void)code; (void)mods;
    SongView *v = data;
    if (kv == GDK_KEY_Alt_L || kv == GDK_KEY_Alt_R || kv == GDK_KEY_Meta_L) v->e->marking = FALSE;
}

static void on_click(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)g;
    SongView *v = data;
    Editor *e = v->e;
    gtk_widget_grab_focus(e->songgrid);
    int h = gtk_widget_get_height(e->songgrid) - v->ch;     /* (under the header line) */
    if (y < v->ch) return;
    int top = MAX(0, e->songpos - (h / v->ch) / 2);
    int pos = top + (int)((y - v->ch) / v->ch);
    int col = (int)((x / v->cw - 4.5) / 3);
    if (col >= 0 && col < 4)
        e->songtrack = col;
    v->digit = 0;
    if (pos >= 0 && pos < MYM_SONGLEN)
        ed_set_songpos(e, pos);
    if (n == 2 && col >= 0 && col < 4 && pos >= 0 && pos < MYM_SONGLEN) {
        /* a double-click: that pattern in the channels, the cursor on its track */
        if (col < ed_shown_tracks(e) && e->track != col) {
            e->track = col;
            e->col = 0;
        }
        gtk_widget_grab_focus(e->pattern);
        pattern_view_describe(e);
        gtk_widget_queue_draw(e->pattern);
    }
}

/* right-click a cell: copy, paste or clear its pattern (the pattern itself, wherever the song uses it). Pasting on
 * a preset (empty, note-off, jam loop) takes the first unused pattern for the cell. */
static uint8_t pat_clip[MYM_ROWS][MYM_ROWBYTES];
static bool pat_clip_full;
static GtkWidget *pat_menu, *pat_box;

static void pat_menu_do(GtkButton *b, gpointer d)
{
    (void)b;
    Editor *e = g_object_get_data(G_OBJECT(pat_menu), "editor");
    MymSong *s = e->song;
    int what = GPOINTER_TO_INT(d);
    gtk_popover_popdown(GTK_POPOVER(pat_menu));
    if (what >= 10) {                           /* the position: 10 insert a copy, 11 insert empty, 12 delete */
        if (what == 12) song_delete(e);
        else song_insert(e, what == 11);
        return;
    }
    uint8_t *cell = &s->songlist[e->songpos][e->songtrack];
    int p = *cell;
    if (what == 0) {
        memcpy(pat_clip, s->patterns[p], sizeof pat_clip);
        pat_clip_full = true;
        ed_status(e, "Pattern %02X copied", p);
        return;
    }
    if (what == 1 && p >= MYM_REAL_PATTERNS) {
        p = mym_first_unused_pattern(s);
        if (p < 0) { ed_status(e, "Every pattern is in use"); return; }
    }
    ed_checkpoint(e);
    *cell = (uint8_t)p;
    if (e->songpos >= s->length && s->length)
        s->length = (uint8_t)MIN(255, e->songpos + 1);
    if (what == 1) memcpy(s->patterns[p], pat_clip, sizeof pat_clip);
    else memset(s->patterns[p], 0, sizeof pat_clip);
    ed_set_songpos(e, e->songpos);
    ed_changed(e);
    ed_status(e, what == 1 ? "Pattern %02X pasted (Undo takes it back)" : "Pattern %02X cleared (Undo brings it back)", p);
}

static void pat_item(const char *label, int what, bool on)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(b, "flat");
    gtk_widget_set_sensitive(b, on);
    g_signal_connect(b, "clicked", G_CALLBACK(pat_menu_do), GINT_TO_POINTER(what));
    gtk_box_append(GTK_BOX(pat_box), b);
}

static void on_menu(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)n;
    SongView *v = data;
    Editor *e = v->e;
    int h = gtk_widget_get_height(e->songgrid) - v->ch;
    if (y < v->ch) return;
    int top = MAX(0, e->songpos - (h / v->ch) / 2);
    int pos = top + (int)((y - v->ch) / v->ch);
    double cx = (x / v->cw - 4.5) / 3;
    int col = cx < 0 ? -1 : (int)cx;            /* (-1: the position number) */
    if (col >= 4 || pos < 0 || pos >= MYM_SONGLEN) return;
    bool on_cell = col >= 0;
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    gtk_widget_grab_focus(e->songgrid);
    if (on_cell) e->songtrack = col;
    v->digit = 0;
    ed_set_songpos(e, pos);
    if (!pat_menu) {
        pat_menu = gtk_popover_new();
        gtk_popover_set_has_arrow(GTK_POPOVER(pat_menu), FALSE);
        pat_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_popover_set_child(GTK_POPOVER(pat_menu), pat_box);
        gtk_widget_set_parent(pat_menu, e->songgrid);
        g_object_set_data(G_OBJECT(pat_menu), "editor", e);
    }
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(pat_box))) gtk_box_remove(GTK_BOX(pat_box), c);
    char t[48];
    if (on_cell) {
        int p = e->song->songlist[pos][col];
        bool real = p < MYM_REAL_PATTERNS;
        g_snprintf(t, sizeof t, real ? "Copy pattern %02X" : "Copy (a preset)", p);
        pat_item(t, 0, real);
        if (real) g_snprintf(t, sizeof t, "Paste over pattern %02X", p);
        else g_strlcpy(t, "Paste as a new pattern", sizeof t);
        pat_item(t, 1, pat_clip_full);
        g_snprintf(t, sizeof t, real ? "Clear pattern %02X" : "Clear (a preset)", p);
        pat_item(t, 2, real);
        gtk_box_append(GTK_BOX(pat_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    }
    g_snprintf(t, sizeof t, "Insert a copy of position %02X", pos);
    pat_item(t, 10, e->song->length < 0xFF);
    pat_item("Insert an empty position", 11, e->song->length < 0xFF);
    g_snprintf(t, sizeof t, "Delete position %02X", pos);
    pat_item(t, 12, e->song->length > 1 && pos < e->song->length);
    gtk_popover_set_pointing_to(GTK_POPOVER(pat_menu), &(GdkRectangle){(int)x, (int)y, 1, 1});
    gtk_popover_popup(GTK_POPOVER(pat_menu));
}

static gboolean on_scroll(GtkEventControllerScroll *c, double dx, double dy, gpointer data)
{
    (void)c; (void)dx;
    Editor *e = data;
    ed_set_songpos(e, e->songpos + (dy > 0 ? 1 : -1));
    return TRUE;
}

static void sv_free(gpointer p)
{
    SongView *v = p;
    pango_font_description_free(v->font);
    g_free(v);
}

GtkWidget *song_view_new(Editor *e)
{
    SongView *v = g_new0(SongView, 1);
    v->e = e;
    v->font = pango_font_description_from_string("Monospace 11");
    GtkWidget *area = gtk_drawing_area_new();
    e->songgrid = area;
    PangoLayout *lay = gtk_widget_create_pango_layout(area, "0");
    pango_layout_set_font_description(lay, v->font);
    pango_layout_get_pixel_size(lay, &v->cw, &v->ch);
    g_object_unref(lay);
    g_object_set_data_full(G_OBJECT(area), "view", v, sv_free);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), v->cw * 17);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), v->ch * 11);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_focusable(area, TRUE);
    gtk_widget_set_focus_on_click(area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw, v, NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key), v);
    g_signal_connect(k, "key-released", G_CALLBACK(on_release), v);
    gtk_widget_add_controller(area, k);
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_click), v);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    GtkGesture *menu = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(menu), GDK_BUTTON_SECONDARY);
    g_signal_connect(menu, "pressed", G_CALLBACK(on_menu), v);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(menu));
    GtkEventController *sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(sc, "scroll", G_CALLBACK(on_scroll), e);
    gtk_widget_add_controller(area, sc);
    return area;
}
