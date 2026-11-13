/* The song list: maxYMiser's songs are two-dimensional (manual 5.1), each position naming a pattern for each of
 * the four tracks. Presets: Backspace the empty pattern, Caps Lock the note-off pattern, Space the jam loop. */
#include <string.h>

#include "edit.h"
#include "ui.h"

typedef struct {
    Editor *e;
    PangoFontDescription *font;
    int cw, ch;
    int digit;              /* 0: the next hex digit is the high one */
} SongView;

static const char *cell_text(uint8_t p, char buf[3])
{
    if (p == MYM_PAT_EMPTY) return "--";
    if (p == MYM_PAT_NOTEOFF) return "==";
    if (p == MYM_PAT_LOOP) return "<>";
    if (p >= MYM_REAL_PATTERNS) return "..";
    g_snprintf(buf, 3, "%02X", p);
    return buf;
}

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    SongView *v = data;
    Editor *e = v->e;
    MymSong *s = e->song;
    GdkRGBA fg;
    gtk_widget_get_color(GTK_WIDGET(area), &fg);
    PangoLayout *lay = gtk_widget_create_pango_layout(GTK_WIDGET(area), NULL);
    pango_layout_set_font_description(lay, v->font);
    int visible = h / v->ch;
    int top = MAX(0, e->songpos - visible / 2);
    int len = s->length ? s->length : 256;
    for (int i = 0; i < visible + 1; i++) {
        int pos = top + i;
        if (pos >= MYM_SONGLEN)
            break;
        int y = i * v->ch;
        gboolean inside = pos < len;
        if (pos == e->songpos) {
            cairo_set_source_rgba(cr, 0.30, 0.55, 0.95, gtk_widget_has_focus(GTK_WIDGET(area)) ? 0.45 : 0.25);
            cairo_rectangle(cr, 0, y, w, v->ch);
            cairo_fill(cr);
        }
        char text[64], c[4][3];
        g_snprintf(text, sizeof text, "%02X%c %s %s %s %s", pos, pos == s->repeat ? '>' : ' ',
                   cell_text(s->songlist[pos][0], c[0]), cell_text(s->songlist[pos][1], c[1]),
                   cell_text(s->songlist[pos][2], c[2]), cell_text(s->songlist[pos][3], c[3]));
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, inside ? 0.92 : 0.30);
        pango_layout_set_text(lay, text, -1);
        cairo_move_to(cr, v->cw * 0.5, y);
        pango_cairo_show_layout(cr, lay);
        if (pos == len - 1) {                                 /* the song's end */
            cairo_set_source_rgba(cr, 0.95, 0.45, 0.45, 0.8);
            cairo_move_to(cr, 0, y + v->ch - 0.5);
            cairo_line_to(cr, w, y + v->ch - 0.5);
            cairo_stroke(cr);
        }
    }
    /* the cursor cell */
    int y = (e->songpos - top) * v->ch;
    double x = v->cw * (0.5 + 4 + 3 * e->songtrack);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
    cairo_rectangle(cr, x - 1, y, v->cw * 2 + 2, v->ch);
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

static gboolean on_key(GtkEventControllerKey *ctl, guint kv, guint code, GdkModifierType mods, gpointer data)
{
    (void)ctl; (void)code;
    SongView *v = data;
    Editor *e = v->e;
    MymSong *s = e->song;
    uint8_t *cell = &s->songlist[e->songpos][e->songtrack];
    switch (kv) {
    case GDK_KEY_Up: v->digit = 0; ed_set_songpos(e, e->songpos - 1); break;
    case GDK_KEY_Down: v->digit = 0; ed_set_songpos(e, e->songpos + 1); break;
    case GDK_KEY_Left: v->digit = 0; e->songtrack = (e->songtrack + 3) % 4; break;
    case GDK_KEY_Right: case GDK_KEY_Tab: v->digit = 0; e->songtrack = (e->songtrack + 1) % 4; break;
    case GDK_KEY_Home: ed_set_songpos(e, 0); break;
    case GDK_KEY_End: ed_set_songpos(e, MAX(0, (s->length ? s->length : 256) - 1)); break;
    case GDK_KEY_BackSpace: set_cell(e, MYM_PAT_EMPTY); break;
    case GDK_KEY_Caps_Lock: set_cell(e, MYM_PAT_NOTEOFF); break;
    case GDK_KEY_space: set_cell(e, MYM_PAT_LOOP); break;
    case GDK_KEY_F3: case GDK_KEY_F4: case GDK_KEY_F5: {   /* an entry: cut (to 0), copy, paste (keys.md 4.5) */
        static uint8_t clip[4];
        if (kv != GDK_KEY_F5) memcpy(clip, s->songlist[e->songpos], 4);
        if (kv != GDK_KEY_F4) {
            ed_checkpoint(e);
            if (kv == GDK_KEY_F3) memset(s->songlist[e->songpos], 0, 4);
            else memcpy(s->songlist[e->songpos], clip, 4);
            ed_set_songpos(e, e->songpos);
            ed_changed(e);
        }
        break;
    }
    case GDK_KEY_Escape: case GDK_KEY_Return: gtk_widget_grab_focus(e->pattern); break;
    case GDK_KEY_Insert:                                   /* a position here, the rest down */
        ed_checkpoint(e);
        memmove(s->songlist[e->songpos + 1], s->songlist[e->songpos], (size_t)(MYM_SONGLEN - 1 - e->songpos) * 4);
        if (s->length && s->length < 255) s->length++;
        ed_changed(e);
        break;
    case GDK_KEY_Delete:
        ed_checkpoint(e);
        memmove(s->songlist[e->songpos], s->songlist[e->songpos + 1], (size_t)(MYM_SONGLEN - 1 - e->songpos) * 4);
        memset(s->songlist[MYM_SONGLEN - 1], 0, 4);
        if (s->length > 1) s->length--;
        ed_set_songpos(e, MIN(e->songpos, s->length - 1));
        ed_changed(e);
        break;
    default: {
        if (kv == GDK_KEY_n || kv == GDK_KEY_N) {          /* the lowest unused pattern (manual 5.4, keys.md 7.4) */
            int p = mym_first_unused_pattern(s);
            if (p >= 0) set_cell(e, (uint8_t)p);
            else ed_status(e, "Every pattern is in use");
            break;
        }
        guint c = gdk_keyval_to_upper(kv);
        int hx = c >= '0' && c <= '9' ? (int)(c - '0') : c >= 'A' && c <= 'F' ? (int)(c - 'A' + 10) : -1;
        if (hx < 0 || (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK)))
            return FALSE;
        uint8_t now = *cell >= MYM_REAL_PATTERNS ? 0 : *cell;
        uint8_t val = v->digit == 0 ? (uint8_t)(hx << 4 | (now & 0x0F)) : (uint8_t)((now & 0xF0) | hx);
        if (val >= MYM_REAL_PATTERNS) {
            ed_status(e, "Patterns go up to EF");
            return TRUE;
        }
        set_cell(e, val);
        v->digit ^= 1;
        if (!v->digit)
            e->songtrack = (e->songtrack + 1) % 4;
    }
    }
    ed_status(e, "Song position %02X of %02X · %s: %s", e->songpos, s->length, mym_track_name(e->songtrack),
              *cell == MYM_PAT_EMPTY ? "empty pattern" : *cell == MYM_PAT_NOTEOFF ? "note-off pattern" :
              *cell == MYM_PAT_LOOP ? "jam loop (skipped outside jam mode)" : "pattern");
    gtk_widget_queue_draw(e->songgrid);
    return TRUE;
}

static void on_click(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)g; (void)n;
    SongView *v = data;
    Editor *e = v->e;
    gtk_widget_grab_focus(e->songgrid);
    int h = gtk_widget_get_height(e->songgrid);
    int top = MAX(0, e->songpos - (h / v->ch) / 2);
    int pos = top + (int)(y / v->ch);
    int col = (int)((x / v->cw - 4.5) / 3);
    if (col >= 0 && col < 4)
        e->songtrack = col;
    v->digit = 0;
    if (pos >= 0 && pos < MYM_SONGLEN)
        ed_set_songpos(e, pos);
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
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), v->ch * 10);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_focusable(area, TRUE);
    gtk_widget_set_focus_on_click(area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw, v, NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_key), v);
    gtk_widget_add_controller(area, k);
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_click), v);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    GtkEventController *sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(sc, "scroll", G_CALLBACK(on_scroll), e);
    gtk_widget_add_controller(area, sc);
    return area;
}
