/* The right of maxYMiser's screen (manual 7): the instrument selector (a bank's eight names, the bank buttons
 * 01-08 09-10 11-18 19-20), INST EDIT (the de-tune matrix), the sequence numbers, the parameters, DigiSample and
 * Rate, DIGIDRUMS and the SEQUENCE EDITOR, in the places maxYMiser has them. */
#include <stdlib.h>
#include <string.h>

#include "edit.h"
#include "format.h"
#include "ice.h"
#include "recipe.h"
#include "palette.h"
#include "ui.h"
#include "widgets.h"

static gboolean loading;    /* (filling the widgets: their signals aren't edits) */
static Editor *E;

static uint8_t *cur_inst(void)
{
    int n = E->song->state[ST_CURINST];
    return n >= 1 && n <= 32 ? mym_inst(E->song, n) : NULL;
}

/* ---------------------------------------------------------------- the selector */
static GtkWidget *names, *names_sw, *name_edit[MYM_INSTRUMENTS], *name_row[MYM_INSTRUMENTS];

static void row_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data)
{
    (void)lb; (void)data;
    if (loading || !row)
        return;
    ed_select_instrument(E, gtk_list_box_row_get_index(row) + 1);
}

/* a click on a name picks the instrument (a double-click renames it) */
static void name_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)g; (void)n; (void)x; (void)y;
    if (!loading) ed_select_instrument(E, GPOINTER_TO_INT(data));
}

/* right-click a name: copy, paste, clear (mymgtk's; the clipboard holds the instrument's own bytes: its sequence
 * numbers, not the sequences) */
/* a right-click menu closed: the widget it came from never saw the pointer leave (the menu took it) */
static void menu_closed(GtkPopover *p, gpointer src)
{
    (void)p;
    GtkWidget *w = *(GtkWidget **)src;
    if (w) gtk_widget_unset_state_flags(w, GTK_STATE_FLAG_PRELIGHT | GTK_STATE_FLAG_ACTIVE);
}

static uint8_t inst_clip[MYM_INSTBYTES];
static bool inst_clip_full;
static GtkWidget *inst_menu, *inst_menu_src;
static int inst_menu_n;

static void inst_menu_do(GtkButton *b, gpointer d)
{
    (void)b;
    int what = GPOINTER_TO_INT(d), n = inst_menu_n;
    gtk_popover_popdown(GTK_POPOVER(inst_menu));
    uint8_t *in = mym_inst(E->song, n);
    if (what == 0) {
        memcpy(inst_clip, in, MYM_INSTBYTES);
        inst_clip_full = true;
        ed_status(E, "Instrument %02X copied", n);
        return;
    }
    ed_checkpoint(E);
    if (what == 1) memcpy(in, inst_clip, MYM_INSTBYTES);
    else mym_clear_instrument(E->song, n);
    ed_changed(E);
    ed_select_instrument(E, n);
    inst_panel_refresh(E);
    ed_status(E, what == 1 ? "Instrument %02X pasted (Undo takes it back)" : "Instrument %02X cleared (Undo brings it back)", n);
}

static void name_menu(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)n;
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    inst_menu_n = GPOINTER_TO_INT(data);
    ed_select_instrument(E, inst_menu_n);
    if (!inst_menu) {
        inst_menu = gtk_popover_new();
        gtk_popover_set_has_arrow(GTK_POPOVER(inst_menu), FALSE);
        gtk_widget_set_halign(inst_menu, GTK_ALIGN_START);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        static const char *L[3] = {"Copy", "Paste", "Clear"};
        for (int i = 0; i < 3; i++) {
            GtkWidget *b = gtk_button_new_with_label(L[i]);
            gtk_widget_add_css_class(b, "flat");
            gtk_label_set_xalign(GTK_LABEL(gtk_button_get_child(GTK_BUTTON(b))), 0);
            g_signal_connect(b, "clicked", G_CALLBACK(inst_menu_do), GINT_TO_POINTER(i));
            gtk_box_append(GTK_BOX(box), b);
        }
        gtk_popover_set_child(GTK_POPOVER(inst_menu), box);
        gtk_widget_set_parent(inst_menu, names);
        g_signal_connect(inst_menu, "closed", G_CALLBACK(menu_closed), &inst_menu_src);
    }
    inst_menu_src = w;
    /* Paste only with something copied */
    GtkWidget *paste = gtk_widget_get_next_sibling(gtk_widget_get_first_child(gtk_popover_get_child(GTK_POPOVER(inst_menu))));
    gtk_widget_set_sensitive(paste, inst_clip_full);
    graphene_point_t pt;
    if (!gtk_widget_compute_point(w, names, &GRAPHENE_POINT_INIT((float)x, (float)y), &pt)) return;
    gtk_popover_set_pointing_to(GTK_POPOVER(inst_menu), &(GdkRectangle){(int)pt.x, (int)pt.y, 1, 1});
    gtk_popover_popup(GTK_POPOVER(inst_menu));
}

static void rename_inst(GtkEditable *ed, gpointer data)
{
    int n = GPOINTER_TO_INT(data);
    if (loading)
        return;
    uint8_t *in = mym_inst(E->song, n);
    const char *t = gtk_editable_get_text(ed);
    ed_checkpoint(E);
    memset(in + IN_NAME, 0, 16);
    for (int i = 0; i < IN_NAMELEN && t[i]; i++)
        in[IN_NAME + i] = (t[i] >= 32 && t[i] < 127) ? (uint8_t)t[i] : '?';
    ed_changed(E);
}

/* the 32 instruments in one list (maxYMiser showed a bank of 8 at a time), headed in groups of 8: the keypad's
 * banks (1-8 pick in the current bank) */
static void bank_header(GtkListBoxRow *row, GtkListBoxRow *before, gpointer data)
{
    (void)before; (void)data;
    int i = gtk_list_box_row_get_index(row);
    if (i % 8) { gtk_list_box_row_set_header(row, NULL); return; }
    static const char *LAB[4] = {"01–08", "09–10", "11–18", "19–20"};   /* (hex, as maxYMiser numbers them) */
    char t[32];
    g_snprintf(t, sizeof t, "Bank %d · %s", i / 8 + 1, LAB[i / 8]);
    GtkWidget *l = small_label(t);
    gtk_widget_add_css_class(l, "bank-header");
    gtk_list_box_row_set_header(row, l);
}

GtkWidget *inst_selector_new(Editor *e)
{
    E = e;
    names = gtk_list_box_new();
    gtk_widget_add_css_class(names, "inst-names");
    gtk_list_box_set_header_func(GTK_LIST_BOX(names), bank_header, NULL, NULL);
    for (int i = 0; i < MYM_INSTRUMENTS; i++) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        char num[4];
        g_snprintf(num, sizeof num, "%02X", i + 1);
        GtkWidget *l = gtk_label_new(num);
        gtk_widget_add_css_class(l, "monospace");
        gtk_widget_add_css_class(l, "inst-num");
        gtk_box_append(GTK_BOX(row), l);
        name_edit[i] = gtk_editable_label_new("");
        gtk_widget_set_hexpand(name_edit[i], TRUE);
        gtk_editable_set_max_width_chars(GTK_EDITABLE(name_edit[i]), IN_NAMELEN);
        g_signal_connect(name_edit[i], "changed", G_CALLBACK(rename_inst), GINT_TO_POINTER(i + 1));
        gtk_widget_set_tooltip_text(name_edit[i], "Click to pick, double-click to rename, right-click to copy, paste or clear");
        GtkGesture *pick = gtk_gesture_click_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(pick), GTK_PHASE_CAPTURE);
        g_signal_connect(pick, "pressed", G_CALLBACK(name_pressed), GINT_TO_POINTER(i + 1));
        gtk_widget_add_controller(name_edit[i], GTK_EVENT_CONTROLLER(pick));
        gtk_box_append(GTK_BOX(row), name_edit[i]);
        gtk_list_box_append(GTK_LIST_BOX(names), row);
        name_row[i] = GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(names), i));
        GtkGesture *rc = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), GDK_BUTTON_SECONDARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(rc), GTK_PHASE_CAPTURE);
        g_signal_connect(rc, "pressed", G_CALLBACK(name_menu), GINT_TO_POINTER(i + 1));
        gtk_widget_add_controller(name_row[i], GTK_EVENT_CONTROLLER(rc));
    }
    g_signal_connect(names, "row-selected", G_CALLBACK(row_selected), NULL);
    names_sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(names_sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(names_sw), names);
    gtk_widget_set_size_request(names_sw, -1, 220);
    return names_sw;
}

/* the current instrument's row in view */
static gboolean show_current(gpointer d)
{
    (void)d;
    int cur = E->song->state[ST_CURINST];
    if (cur < 1) return G_SOURCE_REMOVE;
    graphene_point_t p;
    if (!gtk_widget_compute_point(name_row[cur - 1], names, &GRAPHENE_POINT_INIT(0, 0), &p)) return G_SOURCE_REMOVE;
    GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(names_sw));
    double top = gtk_adjustment_get_value(a), page = gtk_adjustment_get_page_size(a);
    int rh = gtk_widget_get_height(name_row[cur - 1]);
    if (p.y < top || p.y + rh > top + page)
        gtk_adjustment_set_value(a, p.y - (page - rh) / 2);
    return G_SOURCE_REMOVE;
}

/* ---------------------------------------------------------------- the instrument's fields */
static const char *SEQTIP[SEQ_KINDS] = {
    "Volume sequence: $F loudest, $0 silent", "Arpeggio sequence: semitones (signed)",
    "Vibrato sequence: YM period offsets", "Mixer sequence: $NSBT (noise, square, buzzer, timer effect)",
    "Noise sequence: $00-$1F", "Fixed frequency sequence: YM periods ($FFFF: the note)",
    "Timer sequence: the timer effect's steps", "PWM sequence: added to the pulse width"};
static GtkWidget *matrix[6][3], *seqf[SEQ_KINDS], *param[9], *digi_sample, *rate, *ratehz, *summary;

static void byte_changed(GtkWidget *w, int v, gpointer data)
{
    (void)w;
    uint8_t *in = cur_inst();
    if (loading || !in)
        return;
    int off = GPOINTER_TO_INT(data);
    ed_checkpoint(E);
    in[off] = (uint8_t)v;
    ed_changed(E);
    if (off == IN_DIGIRATE)
        inst_panel_refresh(E);
}

static void matrix_toggled(GtkCheckButton *cb, gpointer data)
{
    uint8_t *in = cur_inst();
    if (loading || !in)
        return;
    int r = GPOINTER_TO_INT(data) / 3, c = GPOINTER_TO_INT(data) % 3;
    int bit = 4 >> c;
    ed_checkpoint(E);
    if (gtk_check_button_get_active(cb))
        in[IN_PORTA + r] |= (uint8_t)bit;
    else
        in[IN_PORTA + r] &= (uint8_t)~bit;
    ed_changed(E);
}

static void bool_toggled(GtkCheckButton *cb, gpointer data)
{
    uint8_t *in = cur_inst();
    if (loading || !in)
        return;
    ed_checkpoint(E);
    in[GPOINTER_TO_INT(data)] = gtk_check_button_get_active(cb);
    ed_changed(E);
}

/* ---------------------------------------------------------------- the sequence editor */
static GtkWidget *seqlist, *seqnum, *seqdest, *seqlen, *seqrep;
static int seqrow, seqdigit, seqch = 16;

static int cur_seq(void) { return E->song->state[ST_CURSEQ]; }

static void seq_draw(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer data)
{
    (void)data;
    MymSong *s = E->song;
    int sq = cur_seq(), len = mym_seq_length(s, sq), rep = mym_seq_repeat(s, sq);
    gboolean focus = gtk_widget_has_focus(GTK_WIDGET(a));
    PangoLayout *lay = gtk_widget_create_pango_layout(GTK_WIDGET(a), NULL);
    PangoFontDescription *f = pango_font_description_from_string("Monospace 10");
    pango_layout_set_font_description(lay, f);
    pango_layout_set_text(lay, "0", -1);
    int cw, ch;
    pango_layout_get_pixel_size(lay, &cw, &ch);
    seqch = ch;
    palette_fill(cr, C_BG, 1, 0, 0, w, h);
    palette_fill(cr, C_GUTTER, 1, 0, 0, cw * 3 + 4, h);
    int visible = h / ch, top = MAX(0, seqrow - visible / 2);
    for (int i = 0; i < visible + 1; i++) {
        int step = top + i;
        if (step >= MYM_SEQSTEPS)
            break;
        int y = i * ch;
        if (step == seqrow) {                    /* the step: the cursor bar, its number lit */
            palette_fill(cr, C_CURSOR_ROW, focus ? 0.85 : 0.55, 0, y, w, ch);
            palette_fill(cr, C_CURSOR_ROW, 1, 0, y, cw * 3 + 4, ch);
        }
        else if (step == rep && step < len)
            palette_fill(cr, C_BEAT, 1, cw * 3 + 4, y, w, ch);
        char t[200];
        g_snprintf(t, sizeof t, "<span foreground='%s' weight='%s'>%02X</span><span foreground='%s'>%s</span><span foreground='%s'>%04X</span>",
                   step == seqrow ? "#FFFFFF" : step < len ? F_TEXT : F_DIM, step == seqrow ? "bold" : "normal", step, F_VOL, step == rep ? "&gt;" : " ",
                   step < len ? F_FXV : F_DIM, mym_seq_word(s, sq, step));
        pango_layout_set_markup(lay, t, -1);
        cairo_move_to(cr, 4, y);
        pango_cairo_show_layout(cr, lay);
        if (step == len - 1) {                   /* the sequence's end */
            cairo_set_source_rgba(cr, 1.0, 0.48, 0.48, 0.9);
            cairo_set_line_width(cr, 1.5);
            cairo_move_to(cr, 0, y + ch - 0.75);
            cairo_line_to(cr, w, y + ch - 0.75);
            cairo_stroke(cr);
        }
    }
    if (focus) {
        int y = (seqrow - top) * ch;
        cairo_set_source_rgba(cr, 1, 1, 1, 0.22);
        cairo_rectangle(cr, 4 + (3 + seqdigit) * cw - 1, y, cw + 2, ch);
        cairo_fill(cr);
        cairo_set_source_rgba(cr, 1, 1, 1, 0.95);
        cairo_set_line_width(cr, 1.5);
        cairo_rectangle(cr, 4 + (3 + seqdigit) * cw - 1, y + 0.5, cw + 2, ch - 1);
        cairo_stroke(cr);
    }
    pango_font_description_free(f);
    g_object_unref(lay);
}

/* maxYMiser's sequence editor keys (docs/re/squish-seqgen.md 4.1): the nibble cursor stays put while typing;
 * Up/Down wrap (Down past the end goes to the repeat step); Shift+arrows step the nibble under the cursor;
 * F3/F4/F5 cut, copy and paste one word; Insert/Delete a step; Return or Escape back to the pattern */
static uint16_t seqclip;

static gboolean seq_key(GtkEventControllerKey *c, guint kv, guint code, GdkModifierType m, gpointer data)
{
    (void)c; (void)code; (void)data;
    MymSong *s = E->song;
    int sq = cur_seq(), len = mym_seq_length(s, sq), rep = mym_seq_repeat(s, sq);
    uint8_t *q = s->seq[sq];
    int shift = 4 * (3 - seqdigit);
    if (len < 1) len = 1;
    if (seqrow >= len) seqrow = len - 1;
    if (m & GDK_SHIFT_MASK) {
        if (kv == GDK_KEY_Up || kv == GDK_KEY_Down || kv == GDK_KEY_Left || kv == GDK_KEY_Right) {
            if (!sq) return TRUE;
            ed_checkpoint(E);
            uint16_t v = mym_seq_word(s, sq, seqrow);
            int nib = (v >> shift & 15) + (kv == GDK_KEY_Up ? 1 : -1);
            mym_seq_setword(s, sq, seqrow, (uint16_t)((v & ~(0xF << shift)) | (nib & 15) << shift));
            ed_changed(E);
            return TRUE;
        }
    }
    switch (kv) {
    case GDK_KEY_Up: seqrow = seqrow ? seqrow - 1 : len - 1; break;
    case GDK_KEY_Down: seqrow = seqrow + 1 >= len ? rep : seqrow + 1; break;
    case GDK_KEY_Left: seqdigit = (seqdigit + 3) % 4; break;
    case GDK_KEY_Right: seqdigit = (seqdigit + 1) % 4; break;
    case GDK_KEY_Home: case GDK_KEY_Page_Up: seqrow = 0; break;            /* (ClrHome, Help) */
    case GDK_KEY_End: case GDK_KEY_Page_Down: seqrow = len - 1; break;     /* (Undo) */
    case GDK_KEY_Return: case GDK_KEY_KP_Enter: case GDK_KEY_Escape:
        gtk_widget_grab_focus(E->pattern);
        return TRUE;
    case GDK_KEY_F4: seqclip = mym_seq_word(s, sq, seqrow); break;
    case GDK_KEY_F3: case GDK_KEY_F5: case GDK_KEY_Insert: case GDK_KEY_Delete:
        if (!sq) return TRUE;
        ed_checkpoint(E);
        if (kv == GDK_KEY_F3) {
            seqclip = mym_seq_word(s, sq, seqrow);
            mym_seq_setword(s, sq, seqrow, 0);
        } else if (kv == GDK_KEY_F5)
            mym_seq_setword(s, sq, seqrow, seqclip);
        else if (kv == GDK_KEY_Insert) {
            if (len < MYM_SEQSTEPS) {               /* (the step at the cursor is doubled) */
                q[126] = (uint8_t)(len + 1);
                for (int i = len; i > seqrow; i--) mym_seq_setword(s, sq, i, mym_seq_word(s, sq, i - 1));
                if (seqrow < rep) q[127] = (uint8_t)(rep + 1);
            }
        } else if (len > 1) {                       /* Delete: the steps after it come up (with the word past the end) */
            uint8_t old[MYM_SEQBYTES];
            memcpy(old, q, sizeof old);
            for (int i = seqrow + 1; i <= len; i++) {
                q[2 * (i - 1)] = old[2 * i];
                q[2 * (i - 1) + 1] = old[2 * i + 1];
            }
            q[126] = (uint8_t)(len - 1);
            q[127] = old[127];
            int was = seqrow;
            if (seqrow >= len - 1) seqrow--;
            if (was < rep) q[127]--;
            if (q[126] <= q[127]) q[127]--;
        }
        ed_changed(E);
        break;
    default: {
        guint u = gdk_keyval_to_upper(kv);
        int hx = u >= '0' && u <= '9' ? (int)(u - '0') : u >= 'A' && u <= 'F' ? (int)(u - 'A' + 10) : -1;
        if (hx < 0)
            return FALSE;
        if (!sq) {
            ed_status(E, "Sequence 00 is \"none\": choose a sequence to edit");
            return TRUE;
        }
        ed_checkpoint(E);
        uint16_t v = mym_seq_word(s, sq, seqrow);
        mym_seq_setword(s, sq, seqrow, (uint16_t)((v & ~(0xF << shift)) | hx << shift));
        ed_changed(E);
    }
    }
    gtk_widget_queue_draw(seqlist);
    return TRUE;
}

/* N in a sequence number field: the first sequence nothing uses (maxYMiser's sub_3781c) */
static int unused_seq(void) { return mym_first_unused_sequence(E->song); }

void inst_panel_focus_seq(void)
{
    gtk_widget_grab_focus(seqlist);
    gtk_widget_queue_draw(seqlist);
}

/* Ctrl+L / P / U / V: the sequence's length, its repeat, the sequence number, the instrument's volume
 * sequence (keys.md 6.5; V does nothing without an instrument) */
void inst_panel_focus_field(char which)
{
    GtkWidget *w = which == 'L' ? seqlen : which == 'P' ? seqrep : which == 'U' ? seqnum : seqf[SEQ_VOL];
    if (which == 'V' && !E->song->state[ST_CURINST]) return;
    gtk_widget_grab_focus(w);
}

static void seq_click(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)g; (void)n; (void)x; (void)data;
    gtk_widget_grab_focus(seqlist);
    int h = gtk_widget_get_height(seqlist);
    int top = MAX(0, seqrow - (h / seqch) / 2);
    seqrow = CLAMP(top + (int)(y / seqch), 0, MYM_SEQSTEPS - 1);
    gtk_widget_queue_draw(seqlist);
}

/* right-click a step: insert a step there (a copy of it, as Insert) or delete it (as Delete) */
static GtkWidget *step_menu, *step_box;

static void step_do(GtkButton *b, gpointer d)
{
    (void)b;
    gtk_popover_popdown(GTK_POPOVER(step_menu));
    seq_key(NULL, GPOINTER_TO_UINT(d), 0, 0, NULL);
    gtk_widget_queue_draw(seqlist);
}

static void step_item(const char *label, guint key, bool on)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(b, "flat");
    gtk_widget_set_sensitive(b, on);
    g_signal_connect(b, "clicked", G_CALLBACK(step_do), GUINT_TO_POINTER(key));
    gtk_box_append(GTK_BOX(step_box), b);
}

static void seq_menu_click(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)n; (void)data;
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    seq_click(NULL, 1, x, y, NULL);              /* (the step under the pointer first) */
    MymSong *s = E->song;
    int sq = cur_seq(), len = MAX(1, mym_seq_length(s, sq));
    if (seqrow >= len) seqrow = len - 1;
    gtk_widget_queue_draw(seqlist);
    if (!step_menu) {
        step_menu = gtk_popover_new();
        gtk_popover_set_has_arrow(GTK_POPOVER(step_menu), FALSE);
        step_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_popover_set_child(GTK_POPOVER(step_menu), step_box);
        gtk_widget_set_parent(step_menu, seqlist);
    }
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(step_box))) gtk_box_remove(GTK_BOX(step_box), c);
    char t[48];
    g_snprintf(t, sizeof t, "Insert a step (a copy of step %02X)", seqrow);
    step_item(t, GDK_KEY_Insert, sq && len < MYM_SEQSTEPS);
    g_snprintf(t, sizeof t, "Delete step %02X", seqrow);
    step_item(t, GDK_KEY_Delete, sq && len > 1);
    if (!sq) ed_status(E, "Sequence 00 is \"none\": choose a sequence to edit");
    gtk_popover_set_pointing_to(GTK_POPOVER(step_menu), &(GdkRectangle){(int)x, (int)y, 1, 1});
    gtk_popover_popup(GTK_POPOVER(step_menu));
}

void seq_panel_refresh(Editor *e)
{
    (void)e;
    gboolean was = loading;
    loading = TRUE;
    MymSong *s = E->song;
    hexfield_set(seqnum, cur_seq());
    hexfield_set(seqdest, s->state[ST_DESTSEQ]);
    hexfield_set(seqlen, mym_seq_length(s, cur_seq()));
    hexfield_set(seqrep, mym_seq_repeat(s, cur_seq()));
    gtk_widget_queue_draw(seqlist);
    loading = was;
}

static void seqnum_changed(GtkWidget *w, int v, gpointer data)
{
    (void)w; (void)data;
    if (loading) return;
    E->song->state[ST_CURSEQ] = (uint8_t)v;
    seqrow = 0;
    seq_panel_refresh(E);
}

static void seqdest_changed(GtkWidget *w, int v, gpointer data)
{
    (void)w; (void)data;
    if (!loading) E->song->state[ST_DESTSEQ] = (uint8_t)v;
}

static void seqlenrep_changed(GtkWidget *w, int v, gpointer data)
{
    (void)w;
    if (loading || !cur_seq()) return;
    int which = GPOINTER_TO_INT(data);
    uint8_t *q = E->song->seq[cur_seq()];
    ed_checkpoint(E);
    q[which] = (uint8_t)v;
    if (q[127] >= q[126])
        q[127] = (uint8_t)(q[126] ? q[126] - 1 : 0);
    ed_changed(E);
}

static void seq_copy(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    MymSong *s = E->song;
    int from = cur_seq(), to = s->state[ST_DESTSEQ];
    if (!to || to == from) { ed_status(E, "Choose a Target sequence first"); return; }
    ed_checkpoint(E);
    memcpy(s->seq[to], s->seq[from], MYM_SEQBYTES);
    ed_changed(E);
    ed_status(E, "Sequence %02X copied to %02X", from, to);
}

static void seq_clear(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    if (!cur_seq()) return;
    ed_checkpoint(E);
    memset(E->song->seq[cur_seq()], 0, MYM_SEQBYTES);
    E->song->seq[cur_seq()][126] = 1;
    ed_changed(E);
}

/* a sequence number field: focusing it shows that sequence in the editor */
static void seqfield_changed(GtkWidget *w, int v, gpointer data)
{
    (void)w;
    uint8_t *in = cur_inst();
    if (loading || !in) return;
    int k = GPOINTER_TO_INT(data);
    ed_checkpoint(E);
    in[IN_SEQ + k] = (uint8_t)v;
    ed_changed(E);
    if (v) {
        E->song->state[ST_CURSEQ] = (uint8_t)v;
        seqrow = 0;
        seq_panel_refresh(E);
    }
}

static void seqfield_focus(GtkEventControllerFocus *c, gpointer data)
{
    (void)c;
    uint8_t *in = cur_inst();
    if (!in || !in[IN_SEQ + GPOINTER_TO_INT(data)]) return;
    E->song->state[ST_CURSEQ] = in[IN_SEQ + GPOINTER_TO_INT(data)];
    seqrow = 0;
    seq_panel_refresh(E);
}

/* right-click a sequence number: copy, paste or clear that sequence (its steps, length and repeat). Pasting on a
 * field with none takes the first unused sequence for it. */
static uint8_t seq_clip[MYM_SEQBYTES];
static bool seq_clip_full;
static GtkWidget *seq_menu, *seq_menu_btn[3], *seq_menu_src;
static int seq_menu_kind;

static void seq_menu_do(GtkButton *b, gpointer d)
{
    (void)b;
    int what = GPOINTER_TO_INT(d);
    gtk_popover_popdown(GTK_POPOVER(seq_menu));
    uint8_t *in = cur_inst();
    if (!in) return;
    MymSong *s = E->song;
    int q = in[IN_SEQ + seq_menu_kind];
    if (what == 0) {
        memcpy(seq_clip, s->seq[q], MYM_SEQBYTES);
        seq_clip_full = true;
        ed_status(E, "Sequence %02X copied", q);
        return;
    }
    ed_checkpoint(E);
    if (what == 1 && !q) {
        q = unused_seq();
        if (q <= 0) {
            g_ptr_array_remove_index(E->undo, E->undo->len - 1);
            ed_status(E, "Every sequence is in use");
            return;
        }
        in[IN_SEQ + seq_menu_kind] = (uint8_t)q;
    }
    if (what == 1) memcpy(s->seq[q], seq_clip, MYM_SEQBYTES);
    else {
        memset(s->seq[q], 0, MYM_SEQBYTES);
        s->seq[q][126] = 1;
    }
    ed_changed(E);
    s->state[ST_CURSEQ] = (uint8_t)q;
    seqrow = 0;
    inst_panel_refresh(E);
    seq_panel_refresh(E);
    ed_status(E, what == 1 ? "Sequence %02X pasted (Undo takes it back)" : "Sequence %02X cleared (Undo brings it back)", q);
}

static void seqfield_menu(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)n;
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
    uint8_t *in = cur_inst();
    if (!in) return;
    seq_menu_kind = GPOINTER_TO_INT(data);
    int q = in[IN_SEQ + seq_menu_kind];
    if (!seq_menu) {
        seq_menu = gtk_popover_new();
        gtk_popover_set_has_arrow(GTK_POPOVER(seq_menu), FALSE);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        for (int i = 0; i < 3; i++) {
            seq_menu_btn[i] = gtk_button_new_with_label("");
            gtk_widget_add_css_class(seq_menu_btn[i], "flat");
            g_signal_connect(seq_menu_btn[i], "clicked", G_CALLBACK(seq_menu_do), GINT_TO_POINTER(i));
            gtk_box_append(GTK_BOX(box), seq_menu_btn[i]);
        }
        gtk_popover_set_child(GTK_POPOVER(seq_menu), box);
        gtk_widget_set_parent(seq_menu, gtk_widget_get_parent(w));
        g_signal_connect(seq_menu, "closed", G_CALLBACK(menu_closed), &seq_menu_src);
    } else if (gtk_widget_get_parent(seq_menu) != gtk_widget_get_parent(w)) {
        gtk_widget_unparent(seq_menu);
        gtk_widget_set_parent(seq_menu, gtk_widget_get_parent(w));
    }
    seq_menu_src = w;
    char t[40];
    g_snprintf(t, sizeof t, q ? "Copy sequence %02X" : "Copy (no sequence)", q);
    gtk_button_set_label(GTK_BUTTON(seq_menu_btn[0]), t);
    if (q) g_snprintf(t, sizeof t, "Paste over sequence %02X", q);
    else g_strlcpy(t, "Paste as a new sequence", sizeof t);
    gtk_button_set_label(GTK_BUTTON(seq_menu_btn[1]), t);
    g_snprintf(t, sizeof t, q ? "Clear sequence %02X" : "Clear (no sequence)", q);
    gtk_button_set_label(GTK_BUTTON(seq_menu_btn[2]), t);
    gtk_widget_set_sensitive(seq_menu_btn[0], q != 0);
    gtk_widget_set_sensitive(seq_menu_btn[1], seq_clip_full);
    gtk_widget_set_sensitive(seq_menu_btn[2], q != 0);
    graphene_point_t pt;
    if (!gtk_widget_compute_point(w, gtk_widget_get_parent(w), &GRAPHENE_POINT_INIT((float)x, (float)y), &pt)) return;
    gtk_popover_set_pointing_to(GTK_POPOVER(seq_menu), &(GdkRectangle){(int)pt.x, (int)pt.y, 1, 1});
    gtk_popover_popup(GTK_POPOVER(seq_menu));
}

/* a double-click on a sequence number: that sequence in the SEQUENCE EDITOR, the keys going to it */
static gboolean focus_seqlist(gpointer d) { (void)d; inst_panel_focus_seq(); return G_SOURCE_REMOVE; }

static void seqfield_pressed(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)g; (void)x; (void)y;
    if (n != 2) return;
    uint8_t *in = cur_inst();
    if (!in || !in[IN_SEQ + GPOINTER_TO_INT(data)]) {
        ed_status(E, "No sequence: type a number, or N for the first unused one");
        return;
    }
    seqfield_focus(NULL, data);
    g_idle_add(focus_seqlist, NULL);           /* (after the field's own handling of the click) */
}

/* ---------------------------------------------------------------- digidrums */
static GtkWidget *drumbtn[MYM_SAMPLES], *drumlen;
static int drum = 1;

int inst_panel_sample(void) { return drum - 1; }

void inst_panel_set_sample(int i)
{
    drum = (i & 7) + 1;
    inst_panel_refresh(E);
}

/* the sample slots: a button each, the current one lit (a modernisation of maxYMiser's single number field) */
static void drum_picked(GtkToggleButton *b, gpointer d)
{
    if (loading || !gtk_toggle_button_get_active(b)) return;
    drum = GPOINTER_TO_INT(d);
    inst_panel_refresh(E);
}

/* Len: only the length word changes; a longer sample takes in what its buffer holds past the old end, as in
 * maxYMiser (docs/re/samples.md 9) */
static void drumlen_changed(GtkWidget *w, int v, gpointer d)
{
    (void)w; (void)d;
    if (loading) return;
    ed_checkpoint(E);
    mym_set_sample_len(E->song, drum - 1, (uint32_t)v);
    ed_changed(E);
}

/* Lod: the file (depacked if it's ICE-packed) into a cleared buffer, up to $7FFF bytes (samples.md 9) */
static void drum_loaded(GObject *src, GAsyncResult *res, gpointer d)
{
    (void)d;
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return;
    file_dialog_used(f);
    gsize n = 0;
    char *bytes = NULL;
    if (!g_file_load_contents(f, NULL, &bytes, &n, NULL, NULL) || !n) {
        ed_status(E, "Sample %d: couldn't read the file (or it's empty)", drum);
        g_free(bytes);
        g_object_unref(f);
        return;
    }
    const uint8_t *data = (const uint8_t *)bytes;
    uint8_t *unpacked = NULL;
    if (n >= 4 && !memcmp(bytes, "ICE!", 4)) {
        size_t raw;
        unpacked = ice_depack(data, n, &raw);
        if (unpacked) { data = unpacked; n = raw; }
    }
    MymSong *s = E->song;
    int i = drum - 1;
    if (n > MYM_SAMPLE_MAX) n = MYM_SAMPLE_MAX;
    ed_checkpoint(E);
    mym_sample_clear(s, i);
    memcpy(mym_sample_buf(s, i), data, n);
    mym_set_sample_len(s, i, (uint32_t)n);
    ed_changed(E);
    inst_panel_refresh(E);
    ed_status(E, "Sample %d: %zu bytes (signed 8-bit, headerless)", drum, (size_t)n);
    free(unpacked);
    g_free(bytes);
    g_object_unref(f);
}

static void drum_load(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    GtkFileDialog *fd = file_dialog_new("Load a sample (8-bit signed, headerless)", NULL);
    gtk_file_dialog_open(fd, GTK_WINDOW(E->window), NULL, drum_loaded, NULL);
    g_object_unref(fd);
}

/* a double-click on a slot's button: load a sample into it */
static void drum_pressed(GtkGestureClick *g, int n, double x, double y, gpointer d)
{
    (void)g; (void)x; (void)y;
    if (n != 2) return;
    drum = GPOINTER_TO_INT(d);
    inst_panel_refresh(E);
    drum_load(NULL, NULL);
}

/* Sav: the sample's bytes from its Start, nothing else (ICE-packed if Disk Op.'s ICE is ticked) */
static void drum_saved(GObject *src, GAsyncResult *res, gpointer d)
{
    (void)d;
    GFile *f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!f) return;
    file_dialog_used(f);
    MymSong *s = E->song;
    int i = drum - 1;
    uint32_t n = mym_sample_len(s, i);
    char *path = g_file_get_path(f);
    Buf b = {(uint8_t *)mym_sample(s, i), n, n};
    uint8_t *packed = NULL;
    if (E->ice) {
        size_t pn;
        packed = ice_pack(b.data, b.len, &pn);
        b.data = packed;
        b.len = b.cap = pn;
    }
    if (mym_write_file(path, &b))
        ed_status(E, "Sample %d saved", drum);
    else
        ed_status(E, "Sample %d couldn't be saved", drum);
    free(packed);
    g_free(path);
    g_object_unref(f);
}

static void drum_save(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    if (!mym_sample_len(E->song, drum - 1)) {          /* (maxYMiser ignores Sav on an empty sample) */
        ed_status(E, "Sample %d is empty", drum);
        return;
    }
    GtkFileDialog *fd = file_dialog_new("Save the sample", NULL);
    gtk_file_dialog_save(fd, GTK_WINDOW(E->window), NULL, drum_saved, NULL);
    g_object_unref(fd);
}

/* Clr: length 0, Start 0, the whole buffer zeroed */
static void drum_clear(GtkButton *b, gpointer d)
{
    (void)b; (void)d;
    ed_checkpoint(E);
    mym_sample_clear(E->song, drum - 1);
    ed_changed(E);
    inst_panel_refresh(E);
}

/* right-click a slot's button: copy, paste or clear its sample (the bytes from its Start, its length) */
static int8_t *smp_clip;
static uint32_t smp_clip_len;
static bool smp_clip_full;
static GtkWidget *smp_menu, *smp_box, *smp_menu_src, *drum_frame;

static void smp_menu_do(GtkButton *b, gpointer d)
{
    (void)b;
    int what = GPOINTER_TO_INT(d), i = drum - 1;
    gtk_popover_popdown(GTK_POPOVER(smp_menu));
    MymSong *s = E->song;
    if (what == 0) {
        smp_clip_len = mym_sample_len(s, i);
        g_free(smp_clip);
        smp_clip = g_memdup2(mym_sample(s, i), smp_clip_len ? smp_clip_len : 1);
        smp_clip_full = true;
        ed_status(E, "Sample %d copied (%u bytes)", drum, smp_clip_len);
        return;
    }
    if (what == 2) { drum_clear(NULL, NULL); ed_status(E, "Sample %d cleared (Undo brings it back)", drum); return; }
    ed_checkpoint(E);
    if (what == 1) {
        mym_sample_clear(s, i);
        memcpy(mym_sample_buf(s, i), smp_clip, smp_clip_len);
        mym_set_sample_len(s, i, smp_clip_len);
    } else if (what == 3) {
        uint32_t was = mym_sample_len(s, i), now = mym_sample_trim(s, i);
        if (now == was) {
            g_ptr_array_remove_index(E->undo, E->undo->len - 1);
            ed_status(E, "Sample %d: no silence at its ends to trim", drum);
            return;
        }
    } else
        mym_sample_reverse(s, i);
    ed_changed(E);
    inst_panel_refresh(E);
    ed_status(E, what == 1 ? "Sample %d pasted: %u bytes (Undo takes it back)" :
                 what == 3 ? "Sample %d trimmed to %u bytes (Undo takes it back)" : "Sample %d reversed (Undo takes it back)",
              drum, mym_sample_len(s, i));
}

static void smp_item(const char *label, int what, bool on, const char *tip)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(b, "flat");
    gtk_widget_set_sensitive(b, on);
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", G_CALLBACK(smp_menu_do), GINT_TO_POINTER(what));
    gtk_box_append(GTK_BOX(smp_box), b);
}

/* right-click a slot's button (it becomes the current slot), or anywhere else in DIGIDRUMS (the current slot) */
static void drum_menu(GtkGestureClick *g, int n, double x, double y, gpointer data)
{
    (void)n;
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
    if (data) {
        drum = GPOINTER_TO_INT(data);
        inst_panel_refresh(E);
    }
    if (!smp_menu) {
        smp_menu = gtk_popover_new();
        gtk_popover_set_has_arrow(GTK_POPOVER(smp_menu), FALSE);
        smp_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_popover_set_child(GTK_POPOVER(smp_menu), smp_box);
        gtk_widget_set_parent(smp_menu, drum_frame);   /* (not the joined buttons' box: it'd be its last child) */
        g_signal_connect(smp_menu, "closed", G_CALLBACK(menu_closed), &smp_menu_src);
    }
    smp_menu_src = data ? w : NULL;
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(smp_box))) gtk_box_remove(GTK_BOX(smp_box), c);
    bool full = mym_sample_len(E->song, drum - 1) != 0;
    char t[48];
    g_snprintf(t, sizeof t, full ? "Copy sample %d" : "Copy (sample %d is empty)", drum);
    smp_item(t, 0, full, NULL);
    g_snprintf(t, sizeof t, full ? "Paste over sample %d" : "Paste into sample %d", drum);
    smp_item(t, 1, smp_clip_full, NULL);
    g_snprintf(t, sizeof t, "Clear sample %d", drum);
    smp_item(t, 2, full, NULL);
    gtk_box_append(GTK_BOX(smp_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    smp_item("Trim silence", 3, full, "Cut the near-silent bytes (within ±2 of 0) from its start and end");
    smp_item("Reverse", 4, full, "Back to front");
    graphene_point_t pt;
    if (!gtk_widget_compute_point(w, drum_frame, &GRAPHENE_POINT_INIT((float)x, (float)y), &pt)) return;
    gtk_popover_set_pointing_to(GTK_POPOVER(smp_menu), &(GdkRectangle){(int)pt.x, (int)pt.y, 1, 1});
    gtk_popover_popup(GTK_POPOVER(smp_menu));
}

/* ---------------------------------------------------------------- refresh */
void ed_select_instrument(Editor *e, int n)
{
    e->song->state[ST_CURINST] = (uint8_t)n;
    if (n >= 1)
        e->song->state[ST_INSTBANK] = (uint8_t)((n - 1) / 8);
    inst_panel_refresh(e);
    if (n)
        ed_status(e, "Instrument %02X: new notes use it", n);
    else
        ed_status(e, "No instrument: new notes don't retrigger the sound");
}

void inst_panel_summary_refresh(Editor *e)
{
    if (!summary) return;
    int cur = e->song->state[ST_CURINST];
    char t[256] = "";
    if (cur >= 1) {
        recipe_summary(e->song, cur, t, sizeof t);
        char *m = g_markup_printf_escaped("<b>Plays:</b> %s", t);
        gtk_label_set_markup(GTK_LABEL(summary), m);
        g_free(m);
    } else
        gtk_label_set_text(GTK_LABEL(summary), "");
}

void inst_panel_refresh(Editor *e)
{
    MymSong *s = e->song;
    loading = TRUE;
    int cur = s->state[ST_CURINST];
    for (int i = 0; i < MYM_INSTRUMENTS; i++) {
        char name[17] = {0};
        memcpy(name, mym_inst(s, i + 1) + IN_NAME, IN_NAMELEN);
        if (strcmp(gtk_editable_get_text(GTK_EDITABLE(name_edit[i])), name) &&
            !gtk_editable_label_get_editing(GTK_EDITABLE_LABEL(name_edit[i])))
            gtk_editable_set_text(GTK_EDITABLE(name_edit[i]), name);
    }
    if (cur >= 1) {
        gtk_list_box_select_row(GTK_LIST_BOX(names), GTK_LIST_BOX_ROW(name_row[cur - 1]));
        g_idle_add(show_current, NULL);
    } else
        gtk_list_box_unselect_all(GTK_LIST_BOX(names));
    uint8_t *in = cur_inst();
    static uint8_t blank[MYM_INSTBYTES];
    if (!in)
        in = blank;
    for (int r = 0; r < 6; r++)
        for (int c = 0; c < 3; c++)
            gtk_check_button_set_active(GTK_CHECK_BUTTON(matrix[r][c]), (in[IN_PORTA + r] & (4 >> c)) != 0);
    /* the sequence fields: dimmed when none; their tooltips show the sequence */
    for (int k = 0; k < SEQ_KINDS; k++) {
        int q = in[IN_SEQ + k];
        hexfield_set(seqf[k], q);
        GString *t = g_string_new(SEQTIP[k]);
        if (!q) {
            gtk_widget_add_css_class(seqf[k], "seq-none");
            g_string_append(t, "\nNone. Type a number, or N for the first unused sequence (right-click: paste one)");
        } else {
            gtk_widget_remove_css_class(seqf[k], "seq-none");
            int len = mym_seq_length(s, q), rep = mym_seq_repeat(s, q);
            g_string_append_printf(t, "\nSequence %02X: %d step%s, repeating from %02X\n", q, len, len == 1 ? "" : "s", rep);
            for (int i = 0; i < len && i < 16; i++)
                g_string_append_printf(t, "%s%X", i ? " " : "", mym_seq_word(s, q, i));
            if (len > 16) g_string_append(t, " …");
            g_string_append(t, "\nClick: it shows in the sequence editor; double-click: edit it there; right-click: copy, paste, clear");
        }
        gtk_widget_set_tooltip_text(seqf[k], t->str);
        g_string_free(t, TRUE);
    }
    inst_panel_summary_refresh(e);
    static const int OFF[9] = {IN_VOLUME, IN_SEQSPEED, IN_FREQRES, IN_BUZZWAVE, IN_STARTSYNC, IN_DETCOARSE,
                               IN_DETFINE, IN_PULSEWIDTH, IN_DIGI};
    for (int i = 0; i < 9; i++) {
        int v = in[OFF[i]];
        if (OFF[i] == IN_DETCOARSE || OFF[i] == IN_DETFINE)
            v = (int8_t)v;
        if (GTK_IS_CHECK_BUTTON(param[i]))
            gtk_check_button_set_active(GTK_CHECK_BUTTON(param[i]), v != 0);
        else
            hexfield_set(param[i], v);
    }
    hexfield_set(rate, in[IN_DIGIRATE]);
    char hz[32];
    if (in[IN_DIGIRATE])
        g_snprintf(hz, sizeof hz, "%.0f Hz", 614400.0 / in[IN_DIGIRATE]);
    else
        g_snprintf(hz, sizeof hz, "off");
    gtk_label_set_text(GTK_LABEL(ratehz), hz);
    for (int i = 0; i < MYM_SAMPLES; i++) {
        uint32_t n = mym_sample_len(s, i);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(drumbtn[i]), i == drum - 1);
        if (n) gtk_widget_remove_css_class(drumbtn[i], "sample-empty");
        else gtk_widget_add_css_class(drumbtn[i], "sample-empty");
        char tip[160];
        if (n) g_snprintf(tip, sizeof tip, "Sample %d: %u bytes\nDouble-click to load another; right-click to copy, paste, clear, trim or reverse", i + 1, n);
        else g_snprintf(tip, sizeof tip, "Sample %d: empty\nDouble-click to load one; right-click to paste", i + 1);
        gtk_widget_set_tooltip_text(drumbtn[i], tip);
    }
    hexfield_set(drumlen, s->digiparams[drum - 1][0] << 8 | s->digiparams[drum - 1][1]);
    gtk_widget_set_sensitive(digi_sample, cur_inst() != NULL);
    loading = FALSE;
    seq_panel_refresh(e);
}

/* ---------------------------------------------------------------- the column */
static void param_row(GtkWidget *grid, int row, const char *label, const char *tip, int slot, int off, int digits,
                      int lo, int hi, gboolean check)
{
    GtkWidget *l = small_label(label);
    gtk_widget_set_tooltip_text(l, tip);
    gtk_label_set_xalign(GTK_LABEL(l), 1);
    gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
    GtkWidget *w;
    if (check) {
        w = gtk_check_button_new();
        g_signal_connect(w, "toggled", G_CALLBACK(bool_toggled), GINT_TO_POINTER(off));
    } else {
        w = hexfield_new(digits, lo, hi, byte_changed, GINT_TO_POINTER(off));
    }
    gtk_widget_set_tooltip_text(w, tip);
    gtk_grid_attach(GTK_GRID(grid), w, 1, row, 1, 1);
    param[slot] = w;
}

GtkWidget *inst_column_new(Editor *e)
{
    E = e;
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);

    /* INST EDIT: the de-tune matrix */
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    static const char *ROWS[6] = {"Portamento", "Arpeggio", "Vibrato", "Transpose", "Fixed freq", "Fixed detune"};
    static const char *COLS[3] = {"Square", "Buzzer", "Timer"};
    static const char *TIPS[6] = {"Portamento and pitch slides", "The arpeggio sequence", "The vibrato sequence",
                                  "Transpose (T effect)", "The fixed frequency sequence",
                                  "Fixed de-tune (the Fixed detune fields)"};
    for (int c = 0; c < 3; c++) {
        GtkWidget *l = small_label(COLS[c]);
        gtk_label_set_xalign(GTK_LABEL(l), 0.5);
        gtk_grid_attach(GTK_GRID(grid), l, c + 1, 0, 1, 1);
    }
    for (int r = 0; r < 6; r++) {
        GtkWidget *l = small_label(ROWS[r]);
        gtk_label_set_xalign(GTK_LABEL(l), 1);
        gtk_widget_set_tooltip_text(l, TIPS[r]);
        gtk_widget_set_hexpand(l, TRUE);
        gtk_grid_attach(GTK_GRID(grid), l, 0, r + 1, 1, 1);
        for (int c = 0; c < 3; c++) {
            GtkWidget *cb = gtk_check_button_new();
            gtk_widget_set_halign(cb, GTK_ALIGN_CENTER);
            g_signal_connect(cb, "toggled", G_CALLBACK(matrix_toggled), GINT_TO_POINTER(r * 3 + c));
            gtk_grid_attach(GTK_GRID(grid), cb, c + 1, r + 1, 1, 1);
            matrix[r][c] = cb;
        }
    }
    gtk_box_append(GTK_BOX(col), panel_frame("INSTRUMENT · WHAT EACH PITCH CHANGE ACTS ON", grid));

    /* the sequence numbers: Volume ... Timer, PWM */
    grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    static const char *SEQ[SEQ_KINDS] = {"Volume", "Arpeggio", "Vibrato", "Mixer", "Noise", "Fixed", "Timer", "PWM"};
    for (int k = 0; k < SEQ_KINDS; k++) {
        int c = k, r = 1;
        GtkWidget *l = small_label(SEQ[k]);
        gtk_widget_set_tooltip_text(l, SEQTIP[k]);
        gtk_grid_attach(GTK_GRID(grid), l, c, r, 1, 1);
        seqf[k] = hexfield_new(2, 0, 255, seqfield_changed, GINT_TO_POINTER(k));
        hexfield_set_next(seqf[k], unused_seq);
        GtkEventController *fc = gtk_event_controller_focus_new();
        g_signal_connect(fc, "enter", G_CALLBACK(seqfield_focus), GINT_TO_POINTER(k));
        gtk_widget_add_controller(seqf[k], fc);
        GtkGesture *dc = gtk_gesture_click_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(dc), GTK_PHASE_CAPTURE);
        g_signal_connect(dc, "pressed", G_CALLBACK(seqfield_pressed), GINT_TO_POINTER(k));
        gtk_widget_add_controller(seqf[k], GTK_EVENT_CONTROLLER(dc));
        GtkGesture *rc = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), GDK_BUTTON_SECONDARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(rc), GTK_PHASE_CAPTURE);
        g_signal_connect(rc, "pressed", G_CALLBACK(seqfield_menu), GINT_TO_POINTER(k));
        gtk_widget_add_controller(seqf[k], GTK_EVENT_CONTROLLER(rc));
        gtk_widget_set_halign(seqf[k], GTK_ALIGN_START);
        gtk_grid_attach(GTK_GRID(grid), seqf[k], c, r + 1, 1, 1);
    }
    GtkWidget *sh = small_label("SEQUENCES  (double-click one to edit it)");
    gtk_label_set_xalign(GTK_LABEL(sh), 0);
    gtk_grid_attach(GTK_GRID(grid), sh, 0, 0, SEQ_KINDS, 1);
    gtk_box_append(GTK_BOX(col), grid);
    /* what it plays, decoded from the mixer sequence (its timer effect isn't otherwise shown) */
    summary = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(summary), 0);
    gtk_label_set_wrap(GTK_LABEL(summary), TRUE);
    gtk_widget_set_margin_top(summary, 4);
    gtk_widget_set_tooltip_text(summary, "What the instrument plays, read from its mixer sequence ($NSBT: noise, "
                                         "square, buzzer, timer effect) and its pitch sequences");
    gtk_box_append(GTK_BOX(col), summary);

    /* below: the parameters and DIGIDRUMS on the left, DigiSample/Rate and the SEQUENCE EDITOR on the right */
    GtkWidget *low = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
    param_row(grid, 0, "Volume", "Instrument volume (attenuation): 0 loudest, F quietest", 0, IN_VOLUME, 1, 0, 15, FALSE);
    param_row(grid, 1, "Seq. speed", "Sequence speed: replay calls per step", 1, IN_SEQSPEED, 2, 0, 255, FALSE);
    param_row(grid, 2, "Buzzer resolution", "Square and timer at the buzzer's frequency resolution", 2, IN_FREQRES, 0, 0, 1, TRUE);
    param_row(grid, 3, "Buzzer wave", "Buzzer waveform, when the mixer's buzzer nibble is 1", 3, IN_BUZZWAVE, 1, 0, 15, FALSE);
    param_row(grid, 4, "Start sync", "Start sync: square, buzzer and timer restart together", 4, IN_STARTSYNC, 0, 0, 1, TRUE);
    GtkWidget *fl = small_label("Fixed detune");
    gtk_label_set_xalign(GTK_LABEL(fl), 1);
    gtk_grid_attach(GTK_GRID(grid), fl, 0, 5, 1, 1);
    GtkWidget *fixbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    param[5] = hexfield_new(3, -128, 127, byte_changed, GINT_TO_POINTER(IN_DETCOARSE));
    hexfield_set_signed(param[5], TRUE);
    gtk_widget_set_tooltip_text(param[5], "Fixed de-tune, coarse: semitones");
    param[6] = hexfield_new(3, -128, 127, byte_changed, GINT_TO_POINTER(IN_DETFINE));
    hexfield_set_signed(param[6], TRUE);
    gtk_widget_set_tooltip_text(param[6], "Fixed de-tune, fine: YM period units");
    gtk_box_append(GTK_BOX(fixbox), param[5]);
    gtk_box_append(GTK_BOX(fixbox), param[6]);
    gtk_grid_attach(GTK_GRID(grid), fixbox, 1, 5, 1, 1);
    param_row(grid, 6, "Pulse width", "Pulse width (PWM timer effect): 00 is 50%, FF the thinnest", 7, IN_PULSEWIDTH, 2, 0, 255, FALSE);
    gtk_box_append(GTK_BOX(left), grid);

    GtkWidget *dd = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(dd), 4);
    gtk_grid_set_row_spacing(GTK_GRID(dd), 4);
    GtkWidget *slots = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(slots, "linked");
    gtk_widget_add_css_class(slots, "sample-slots");
    for (int i = 0; i < MYM_SAMPLES; i++) {
        char t[2] = {(char)('1' + i), 0};
        drumbtn[i] = gtk_toggle_button_new_with_label(t);
        if (i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(drumbtn[i]), GTK_TOGGLE_BUTTON(drumbtn[0]));
        g_signal_connect(drumbtn[i], "toggled", G_CALLBACK(drum_picked), GINT_TO_POINTER(i + 1));
        GtkGesture *dc = gtk_gesture_click_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(dc), GTK_PHASE_CAPTURE);
        g_signal_connect(dc, "pressed", G_CALLBACK(drum_pressed), GINT_TO_POINTER(i + 1));
        gtk_widget_add_controller(drumbtn[i], GTK_EVENT_CONTROLLER(dc));
        GtkGesture *rc = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), GDK_BUTTON_SECONDARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(rc), GTK_PHASE_CAPTURE);
        g_signal_connect(rc, "pressed", G_CALLBACK(drum_menu), GINT_TO_POINTER(i + 1));
        gtk_widget_add_controller(drumbtn[i], GTK_EVENT_CONTROLLER(rc));
        gtk_box_append(GTK_BOX(slots), drumbtn[i]);
    }
    gtk_grid_attach(GTK_GRID(dd), slots, 0, 0, 3, 1);
    gtk_grid_attach(GTK_GRID(dd), small_label("Length"), 0, 1, 1, 1);
    drumlen = hexfield_new(4, 0, MYM_SAMPLE_MAX, drumlen_changed, NULL);
    gtk_widget_set_tooltip_text(drumlen, "Its length in bytes (up to $7FFF)");
    gtk_grid_attach(GTK_GRID(dd), drumlen, 1, 1, 2, 1);
    GtkWidget *btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(btns, "linked");
    gtk_box_append(GTK_BOX(btns), flat_button("Load", "Load a sample: 8-bit signed, headerless", G_CALLBACK(drum_load), NULL));
    gtk_box_append(GTK_BOX(btns), flat_button("Save", "Save the sample", G_CALLBACK(drum_save), NULL));
    gtk_box_append(GTK_BOX(btns), flat_button("Clear", "Clear the sample", G_CALLBACK(drum_clear), NULL));
    gtk_grid_attach(GTK_GRID(dd), btns, 0, 2, 3, 1);
    drum_frame = dd;
    GtkGesture *frc = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(frc), GDK_BUTTON_SECONDARY);
    g_signal_connect(frc, "pressed", G_CALLBACK(drum_menu), NULL);
    gtk_widget_add_controller(dd, GTK_EVENT_CONTROLLER(frc));
    gtk_box_append(GTK_BOX(left), panel_frame("DIGIDRUMS", dd));
    gtk_box_append(GTK_BOX(low), left);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
    gtk_grid_attach(GTK_GRID(grid), small_label("Digidrum sample"), 0, 0, 1, 1);
    digi_sample = param[8] = hexfield_new(1, 0, 8, byte_changed, GINT_TO_POINTER(IN_DIGI));
    gtk_widget_set_tooltip_text(digi_sample, "The digidrum sample (0 none)");
    gtk_grid_attach(GTK_GRID(grid), digi_sample, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), small_label("Digidrum rate"), 0, 1, 1, 1);
    GtkWidget *rb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    rate = hexfield_new(2, 0, 255, byte_changed, GINT_TO_POINTER(IN_DIGIRATE));
    gtk_widget_set_tooltip_text(rate, "Digi rate: MFP timer data (÷4): Hz = 614400 / rate");
    ratehz = small_label("");
    gtk_box_append(GTK_BOX(rb), rate);
    gtk_box_append(GTK_BOX(rb), ratehz);
    gtk_grid_attach(GTK_GRID(grid), rb, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(right), grid);

    GtkWidget *se = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *sel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_append(GTK_BOX(sel), small_label("Sequence"));
    seqnum = hexfield_new(2, 0, 255, seqnum_changed, NULL);
    hexfield_set_next(seqnum, unused_seq);
    gtk_box_append(GTK_BOX(sel), seqnum);
    gtk_box_append(GTK_BOX(sel), small_label("Target"));
    seqdest = hexfield_new(2, 0, 255, seqdest_changed, NULL);
    hexfield_set_next(seqdest, unused_seq);
    gtk_box_append(GTK_BOX(sel), seqdest);
    gtk_box_append(GTK_BOX(sel), flat_button("Copy", "Copy this sequence to Target", G_CALLBACK(seq_copy), NULL));
    gtk_box_append(GTK_BOX(sel), flat_button("Clear", "Clear this sequence", G_CALLBACK(seq_clear), NULL));
    gtk_box_append(GTK_BOX(se), sel);
    GtkWidget *lst = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    seqlist = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(seqlist), 90);
    gtk_widget_set_vexpand(seqlist, TRUE);
    gtk_widget_set_focusable(seqlist, TRUE);
    gtk_widget_set_tooltip_text(seqlist, "Step, value (hex). Click, then type hex digits; Home/End: start, end; right-click: insert or delete a step");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(seqlist), seq_draw, NULL, NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(seq_key), NULL);
    gtk_widget_add_controller(seqlist, k);
    GtkGesture *cl = gtk_gesture_click_new();
    g_signal_connect(cl, "pressed", G_CALLBACK(seq_click), NULL);
    gtk_widget_add_controller(seqlist, GTK_EVENT_CONTROLLER(cl));
    GtkGesture *rcl = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rcl), GDK_BUTTON_SECONDARY);
    g_signal_connect(rcl, "pressed", G_CALLBACK(seq_menu_click), NULL);
    gtk_widget_add_controller(seqlist, GTK_EVENT_CONTROLLER(rcl));
    GtkWidget *lf = gtk_frame_new(NULL);
    gtk_frame_set_child(GTK_FRAME(lf), seqlist);
    gtk_widget_set_vexpand(lf, TRUE);
    gtk_box_append(GTK_BOX(lst), lf);
    GtkWidget *lr = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(lr), 4);
    gtk_grid_attach(GTK_GRID(lr), small_label("Length"), 0, 0, 1, 1);
    seqlen = hexfield_new(2, 1, MYM_SEQSTEPS, seqlenrep_changed, GINT_TO_POINTER(126));
    gtk_grid_attach(GTK_GRID(lr), seqlen, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(lr), small_label("Repeat"), 0, 1, 1, 1);
    seqrep = hexfield_new(2, 0, MYM_SEQSTEPS - 1, seqlenrep_changed, GINT_TO_POINTER(127));
    gtk_grid_attach(GTK_GRID(lr), seqrep, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(lst), lr);
    gtk_widget_set_hexpand(lst, TRUE);
    gtk_box_append(GTK_BOX(se), lst);
    GtkWidget *sef = panel_frame("SEQUENCE EDITOR", se);
    gtk_widget_set_vexpand(sef, TRUE);
    gtk_box_append(GTK_BOX(right), sef);
    gtk_widget_set_hexpand(right, TRUE);
    gtk_box_append(GTK_BOX(low), right);
    gtk_widget_set_vexpand(low, TRUE);
    gtk_box_append(GTK_BOX(col), low);
    return col;
}
