/* The instrument panel (manual 7): four banks of eight instruments; the de-tune matrix; the eight sequences;
 * the parameters that don't change over time. And the sequence editor (7.3): up to 63 words, length, repeat. */
#include <stdlib.h>
#include <string.h>

#include "ui.h"

static gboolean loading;    /* (filling the widgets: their signals aren't edits) */

/* ---------------------------------------------------------------- hex spin buttons */
static gboolean hex_output(GtkSpinButton *sp, gpointer data)
{
    int digits = GPOINTER_TO_INT(data);
    int v = (int)gtk_spin_button_get_value(sp);
    char buf[16];
    if (v < 0)
        g_snprintf(buf, sizeof buf, "-%0*X", digits, -v);
    else
        g_snprintf(buf, sizeof buf, "%0*X", digits, v);
    gtk_editable_set_text(GTK_EDITABLE(sp), buf);
    return TRUE;
}

static int hex_input(GtkSpinButton *sp, double *out, gpointer data)
{
    (void)data;
    const char *t = gtk_editable_get_text(GTK_EDITABLE(sp));
    char *end;
    long v = strtol(t, &end, 16);
    if (end == t)
        return GTK_INPUT_ERROR;
    *out = (double)v;
    return TRUE;
}

static GtkWidget *hex_spin(int lo, int hi, int digits)
{
    GtkWidget *sp = gtk_spin_button_new_with_range(lo, hi, 1);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(sp), FALSE);
    gtk_editable_set_width_chars(GTK_EDITABLE(sp), digits + 1);
    g_signal_connect(sp, "output", G_CALLBACK(hex_output), GINT_TO_POINTER(digits));
    g_signal_connect(sp, "input", G_CALLBACK(hex_input), NULL);
    gtk_widget_set_valign(sp, GTK_ALIGN_CENTER);
    return sp;
}

/* ---------------------------------------------------------------- the instrument's fields */
typedef struct {
    Editor *e;
    int offset;             /* in the instrument record */
    int bit;                /* for the de-tune matrix (0: the whole byte) */
    gboolean is_signed;
} Field;

static uint8_t *cur_inst(Editor *e)
{
    int n = e->song->state[ST_CURINST];
    return n >= 1 && n <= 32 ? mym_inst(e->song, n) : NULL;
}

static void field_spin_changed(GtkSpinButton *sp, gpointer data)
{
    Field *f = data;
    uint8_t *in = cur_inst(f->e);
    if (loading || !in)
        return;
    int v = (int)gtk_spin_button_get_value(sp);
    if (in[f->offset] == (uint8_t)v)
        return;
    ed_checkpoint(f->e);
    in[f->offset] = (uint8_t)v;
    ed_changed(f->e);
}

static void field_check_toggled(GtkCheckButton *cb, gpointer data)
{
    Field *f = data;
    uint8_t *in = cur_inst(f->e);
    if (loading || !in)
        return;
    ed_checkpoint(f->e);
    gboolean on = gtk_check_button_get_active(cb);
    if (f->bit)
        in[f->offset] = on ? (uint8_t)(in[f->offset] | f->bit) : (uint8_t)(in[f->offset] & ~f->bit);
    else
        in[f->offset] = on;
    ed_changed(f->e);
}

static void name_changed(GtkEditable *ed, gpointer data)
{
    Editor *e = data;
    uint8_t *in = cur_inst(e);
    if (loading || !in)
        return;
    ed_checkpoint(e);
    memset(in + IN_NAME, 0, 16);
    const char *t = gtk_editable_get_text(ed);
    for (int i = 0; i < IN_NAMELEN && t[i]; i++)
        in[IN_NAME + i] = (t[i] >= 32 && t[i] < 127) ? (uint8_t)t[i] : '?';
    ed_changed(e);
}

typedef struct {
    GtkWidget *bank[4], *list, *name, *box;
    GtkWidget *matrix[6][3];
    GtkWidget *seq[SEQ_KINDS];
    GtkWidget *params[10];
    GtkWidget *raterow;
    Field *fields;
    int nfields;
} Panel;

static Panel P;

static Field *field(Editor *e, int offset, int bit, gboolean is_signed)
{
    Field *f = &P.fields[P.nfields++];
    f->e = e;
    f->offset = offset;
    f->bit = bit;
    f->is_signed = is_signed;
    return f;
}

static const char *SEQNAMES[SEQ_KINDS] = {"Volume", "Arpeggio", "Vibrato", "Mixer", "Noise", "Fixed freq", "Timer", "PWM"};
static const char *SEQHELP[SEQ_KINDS] = {
    "Volume over time: $F loudest, $0 silent (not for buzzer sounds)",
    "Semitones added over time (signed: $FFFF is -1)",
    "YM period added over time (fine, not tuned)",
    "Mixer over time: $NSBT noise, square, buzzer (1 = the buzz wave), timer effect",
    "Noise period over time, $00-$1F",
    "Fixed YM periods over time ($FFFF: play the note)",
    "The timer effect's steps: SID wave, sync-buzzer waves, FM semitones",
    "Added to the pulse width (PWM timer effect)",
};

static void edit_seq_clicked(GtkButton *b, gpointer data)
{
    Editor *e = data;
    int k = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "kind"));
    uint8_t *in = cur_inst(e);
    if (!in)
        return;
    int n = in[IN_SEQ + k];
    if (!n) {
        /* none yet: give it the first free sequence ('N', manual 5.4) */
        for (n = 1; n < MYM_SEQUENCES; n++) {
            gboolean used = FALSE;
            for (int i = 0; i < MYM_INSTRUMENTS && !used; i++)
                for (int j = 0; j < SEQ_KINDS; j++)
                    if (e->song->inst[i][IN_SEQ + j] == n)
                        used = TRUE;
            if (!used && mym_seq_length(e->song, n) <= 1 && !mym_seq_word(e->song, n, 0))
                break;
        }
        ed_checkpoint(e);
        in[IN_SEQ + k] = (uint8_t)n;
        ed_changed(e);
    }
    seq_panel_show(e, n);
}

static void select_bank(GtkToggleButton *b, gpointer data)
{
    Editor *e = data;
    if (!gtk_toggle_button_get_active(b) || loading)
        return;
    int bank = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "bank"));
    e->song->state[ST_INSTBANK] = (uint8_t)bank;
    int n = e->song->state[ST_CURINST];
    if (n < 1 || (n - 1) / 8 != bank)
        ed_select_instrument(e, bank * 8 + 1);
    else
        inst_panel_refresh(e);
}

static void row_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data)
{
    (void)lb;
    Editor *e = data;
    if (loading || !row)
        return;
    ed_select_instrument(e, e->song->state[ST_INSTBANK] * 8 + gtk_list_box_row_get_index(row) + 1);
}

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

void inst_panel_refresh(Editor *e)
{
    MymSong *s = e->song;
    loading = TRUE;
    int bank = s->state[ST_INSTBANK] & 3;
    for (int b = 0; b < 4; b++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(P.bank[b]), b == bank);
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(P.list)))
        gtk_list_box_remove(GTK_LIST_BOX(P.list), child);
    int cur = s->state[ST_CURINST];
    for (int i = 0; i < 8; i++) {
        int n = bank * 8 + i + 1;
        char name[17] = {0};
        memcpy(name, mym_inst(s, n) + IN_NAME, IN_NAMELEN);
        char *label = g_strdup_printf("%02X  %s", n, name[0] ? name : "—");
        GtkWidget *l = gtk_label_new(label);
        g_free(label);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_widget_add_css_class(l, "monospace");
        gtk_widget_set_margin_start(l, 6);
        gtk_list_box_append(GTK_LIST_BOX(P.list), l);
        if (n == cur)
            gtk_list_box_select_row(GTK_LIST_BOX(P.list), gtk_list_box_get_row_at_index(GTK_LIST_BOX(P.list), i));
    }
    uint8_t *in = cur_inst(e);
    gtk_widget_set_sensitive(P.box, in != NULL);
    if (in) {
        char name[17] = {0};
        memcpy(name, in + IN_NAME, IN_NAMELEN);
        gtk_editable_set_text(GTK_EDITABLE(P.name), name);
        for (int r = 0; r < 6; r++)
            for (int c = 0; c < 3; c++)
                gtk_check_button_set_active(GTK_CHECK_BUTTON(P.matrix[r][c]), (in[IN_PORTA + r] & (4 >> c)) != 0);
        for (int k = 0; k < SEQ_KINDS; k++)
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(P.seq[k]), in[IN_SEQ + k]);
        for (int i = 0; i < 10; i++) {
            GtkWidget *w = P.params[i];
            Field *f = g_object_get_data(G_OBJECT(w), "field");
            int v = in[f->offset];
            if (f->is_signed)
                v = (int8_t)v;
            if (GTK_IS_SPIN_BUTTON(w))
                gtk_spin_button_set_value(GTK_SPIN_BUTTON(w), v);
            else
                gtk_check_button_set_active(GTK_CHECK_BUTTON(w), v != 0);
        }
        int rate = in[IN_DIGIRATE];
        char *sub = rate ? g_strdup_printf("%.0f Hz (MFP timer, ÷4 prescaler)", 614400.0 / rate) : g_strdup("off");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(P.raterow), sub);
        g_free(sub);
    }
    loading = FALSE;
}

static GtkWidget *param_row(Editor *e, GtkWidget *group, const char *title, const char *subtitle, int slot,
                            int offset, int lo, int hi, gboolean is_signed, gboolean check)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (subtitle)
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle);
    Field *f = field(e, offset, 0, is_signed);
    GtkWidget *w;
    if (check) {
        w = gtk_check_button_new();
        g_signal_connect(w, "toggled", G_CALLBACK(field_check_toggled), f);
    } else {
        w = hex_spin(lo, hi, 2);
        g_signal_connect(w, "value-changed", G_CALLBACK(field_spin_changed), f);
    }
    gtk_widget_set_valign(w, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(w), "field", f);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), w);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    P.params[slot] = w;
    return row;
}

static void seq_spin_changed(GtkSpinButton *sp, gpointer data)
{
    Editor *e = data;
    uint8_t *in = cur_inst(e);
    if (loading || !in)
        return;
    int k = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(sp), "kind"));
    int v = (int)gtk_spin_button_get_value(sp);
    if (in[IN_SEQ + k] == v)
        return;
    ed_checkpoint(e);
    in[IN_SEQ + k] = (uint8_t)v;
    ed_changed(e);
}

GtkWidget *inst_panel_new(Editor *e)
{
    P.fields = g_new0(Field, 64);
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    e->instpanel = outer;
    /* banks and the list */
    GtkWidget *banks = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(banks, "linked");
    gtk_widget_set_halign(banks, GTK_ALIGN_CENTER);
    for (int b = 0; b < 4; b++) {
        char lab[16], tip[48];
        g_snprintf(lab, sizeof lab, "Bank %d", b + 1);
        g_snprintf(tip, sizeof tip, "Instruments %02X–%02X (numeric keypad: ( ) / *)", b * 8 + 1, b * 8 + 8);
        P.bank[b] = gtk_toggle_button_new_with_label(lab);
        gtk_widget_set_tooltip_text(P.bank[b], tip);
        g_object_set_data(G_OBJECT(P.bank[b]), "bank", GINT_TO_POINTER(b));
        if (b)
            gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(P.bank[b]), GTK_TOGGLE_BUTTON(P.bank[0]));
        g_signal_connect(P.bank[b], "toggled", G_CALLBACK(select_bank), e);
        gtk_box_append(GTK_BOX(banks), P.bank[b]);
    }
    gtk_box_append(GTK_BOX(outer), banks);
    P.list = gtk_list_box_new();
    gtk_widget_add_css_class(P.list, "boxed-list");
    g_signal_connect(P.list, "row-selected", G_CALLBACK(row_selected), e);
    gtk_box_append(GTK_BOX(outer), P.list);

    /* the editor */
    GtkWidget *page = adw_preferences_page_new();
    P.box = page;
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Instrument");
    P.name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(P.name), "Name");
    gtk_editable_set_max_width_chars(GTK_EDITABLE(P.name), IN_NAMELEN);
    g_signal_connect(P.name, "changed", G_CALLBACK(name_changed), e);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), P.name);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));

    /* the de-tune matrix */
    g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "De-tune matrix");
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g),
        "Which parts of the sound each effect applies to. A fixed frequency allows only vibrato.");
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 18);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
    gtk_widget_set_margin_top(grid, 6);
    static const char *ROWS[6] = {"Portamento", "Arpeggio", "Vibrato", "Transpose", "Fixed freq", "Fixed de-tune"};
    static const char *COLS[3] = {"Square", "Buzzer", "Timer"};
    for (int c = 0; c < 3; c++) {
        GtkWidget *l = gtk_label_new(COLS[c]);
        gtk_widget_add_css_class(l, "caption-heading");
        gtk_grid_attach(GTK_GRID(grid), l, c + 1, 0, 1, 1);
    }
    for (int r = 0; r < 6; r++) {
        GtkWidget *l = gtk_label_new(ROWS[r]);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_grid_attach(GTK_GRID(grid), l, 0, r + 1, 1, 1);
        for (int c = 0; c < 3; c++) {
            GtkWidget *cb = gtk_check_button_new();
            gtk_widget_set_halign(cb, GTK_ALIGN_CENTER);
            g_signal_connect(cb, "toggled", G_CALLBACK(field_check_toggled), field(e, IN_PORTA + r, 4 >> c, FALSE));
            gtk_grid_attach(GTK_GRID(grid), cb, c + 1, r + 1, 1, 1);
            P.matrix[r][c] = cb;
        }
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), grid);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));

    /* the sequences */
    g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Sequences");
    for (int k = 0; k < SEQ_KINDS; k++) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), SEQNAMES[k]);
        gtk_widget_set_tooltip_text(row, SEQHELP[k]);
        P.seq[k] = hex_spin(0, 255, 2);
        g_object_set_data(G_OBJECT(P.seq[k]), "kind", GINT_TO_POINTER(k));
        g_signal_connect(P.seq[k], "value-changed", G_CALLBACK(seq_spin_changed), e);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), P.seq[k]);
        GtkWidget *b = gtk_button_new_from_icon_name("document-edit-symbolic");
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(b, "flat");
        gtk_widget_set_tooltip_text(b, "Edit the sequence (a new one if none)");
        g_object_set_data(G_OBJECT(b), "kind", GINT_TO_POINTER(k));
        g_signal_connect(b, "clicked", G_CALLBACK(edit_seq_clicked), e);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));

    /* the parameters */
    g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Parameters");
    param_row(e, g, "Volume", "Attenuation: 0 loudest, F quietest", 0, IN_VOLUME, 0, 15, FALSE, FALSE);
    param_row(e, g, "Sequence speed", "Calls per sequence step (higher is slower)", 1, IN_SEQSPEED, 0, 255, FALSE, FALSE);
    param_row(e, g, "Buzzer wave", "YM envelope shape, when the mixer's buzzer nibble is 1", 2, IN_BUZZWAVE, 0, 15, FALSE, FALSE);
    param_row(e, g, "Start sync", "Restart square, buzzer and timer together on each note", 3, IN_STARTSYNC, 0, 1, FALSE, TRUE);
    param_row(e, g, "De-tune coarse", "Semitones, when fixed de-tune is on", 4, IN_DETCOARSE, -128, 127, TRUE, FALSE);
    param_row(e, g, "De-tune fine", "YM period units", 5, IN_DETFINE, -128, 127, TRUE, FALSE);
    param_row(e, g, "Pulse width", "For the PWM timer effect: 00 is 50%, FF the thinnest", 6, IN_PULSEWIDTH, 0, 255, FALSE, FALSE);
    param_row(e, g, "Digi sample", "0 none, 1-8", 7, IN_DIGI, 0, 8, FALSE, FALSE);
    P.raterow = param_row(e, g, "Digi rate", NULL, 8, IN_DIGIRATE, 0, 255, FALSE, FALSE);
    param_row(e, g, "Buzzer resolution", "Square and timer at the buzzer's frequency resolution", 9, IN_FREQRES, 0, 1, FALSE, TRUE);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    gtk_widget_set_vexpand(page, TRUE);
    gtk_box_append(GTK_BOX(outer), page);
    return outer;
}

/* ---------------------------------------------------------------- the sequence editor */
typedef struct {
    Editor *e;
    int seq;
    GtkWidget *title, *number, *length, *repeat, *graph, *steps[MYM_SEQSTEPS];
} SeqPanel;

static SeqPanel S;

static void graph_draw(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer data)
{
    (void)data;
    MymSong *s = S.e->song;
    int len = mym_seq_length(s, S.seq), rep = mym_seq_repeat(s, S.seq);
    GdkRGBA fg;
    gtk_widget_get_color(GTK_WIDGET(a), &fg);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.06);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);
    if (len < 1)
        return;
    int lo = 0, hi = 15;
    for (int i = 0; i < len; i++) {
        int v = (int16_t)mym_seq_word(s, S.seq, i);
        lo = MIN(lo, v);
        hi = MAX(hi, v);
    }
    double bw = (double)w / MYM_SEQSTEPS;
    double zero = h - (0 - lo) * (double)(h - 4) / (hi - lo) - 2;
    for (int i = 0; i < len; i++) {
        int v = (int16_t)mym_seq_word(s, S.seq, i);
        double y = h - (v - lo) * (double)(h - 4) / (hi - lo) - 2;
        cairo_set_source_rgba(cr, i >= rep ? 0.95 : 0.30, i >= rep ? 0.65 : 0.55, i >= rep ? 0.30 : 0.95, 0.85);
        cairo_rectangle(cr, i * bw + 1, MIN(y, zero), bw - 2, MAX(1, ABS(zero - y)));
        cairo_fill(cr);
    }
}

void seq_panel_refresh(Editor *e)
{
    MymSong *s = e->song;
    loading = TRUE;
    char *t = g_strdup_printf("Sequence %02X", S.seq);
    gtk_label_set_text(GTK_LABEL(S.title), t);
    g_free(t);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(S.number), S.seq);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(S.length), mym_seq_length(s, S.seq));
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(S.repeat), mym_seq_repeat(s, S.seq));
    int len = mym_seq_length(s, S.seq);
    for (int i = 0; i < MYM_SEQSTEPS; i++) {
        char buf[8];
        g_snprintf(buf, sizeof buf, "%04X", mym_seq_word(s, S.seq, i));
        gtk_editable_set_text(GTK_EDITABLE(S.steps[i]), buf);
        gtk_widget_set_opacity(S.steps[i], i < len ? 1.0 : 0.45);
    }
    gtk_widget_queue_draw(S.graph);
    loading = FALSE;
}

void seq_panel_show(Editor *e, int seq)
{
    S.seq = seq & 0xFF;
    e->song->state[ST_CURSEQ] = (uint8_t)S.seq;
    seq_panel_refresh(e);
    gtk_widget_set_visible(e->seqpanel, TRUE);
}

static void step_changed(GtkEditable *ed, gpointer data)
{
    if (loading)
        return;
    int i = GPOINTER_TO_INT(data);
    const char *t = gtk_editable_get_text(ed);
    char *end;
    long v = strtol(t, &end, 16);
    if (end == t || *end || v < 0 || v > 0xFFFF)
        return;
    if (mym_seq_word(S.e->song, S.seq, i) == v)
        return;
    ed_checkpoint(S.e);
    mym_seq_setword(S.e->song, S.seq, i, (uint16_t)v);
    if (i >= mym_seq_length(S.e->song, S.seq))
        S.e->song->seq[S.seq][126] = (uint8_t)(i + 1);
    ed_changed(S.e);
}

static void lenrep_changed(GtkSpinButton *sp, gpointer data)
{
    if (loading)
        return;
    int which = GPOINTER_TO_INT(data);          /* 126 length, 127 repeat */
    int v = (int)gtk_spin_button_get_value(sp);
    ed_checkpoint(S.e);
    S.e->song->seq[S.seq][which] = (uint8_t)v;
    if (S.e->song->seq[S.seq][127] >= S.e->song->seq[S.seq][126])
        S.e->song->seq[S.seq][127] = (uint8_t)MAX(0, S.e->song->seq[S.seq][126] - 1);
    ed_changed(S.e);
}

static void number_changed(GtkSpinButton *sp, gpointer data)
{
    if (!loading)
        seq_panel_show((Editor *)data, (int)gtk_spin_button_get_value(sp));
}

static void close_clicked(GtkButton *b, gpointer box)
{
    (void)b;
    gtk_widget_set_visible(GTK_WIDGET(box), FALSE);
}

GtkWidget *seq_panel_new(Editor *e)
{
    S.e = e;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    e->seqpanel = box;
    gtk_widget_set_margin_start(box, 12);
    gtk_widget_set_margin_end(box, 12);
    gtk_widget_set_margin_top(box, 6);
    gtk_widget_set_margin_bottom(box, 6);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    S.title = gtk_label_new("Sequence");
    gtk_widget_add_css_class(S.title, "heading");
    gtk_box_append(GTK_BOX(bar), S.title);
    S.number = hex_spin(0, 255, 2);
    g_signal_connect(S.number, "value-changed", G_CALLBACK(number_changed), e);
    gtk_box_append(GTK_BOX(bar), S.number);
    gtk_box_append(GTK_BOX(bar), gtk_label_new("Length"));
    S.length = gtk_spin_button_new_with_range(1, MYM_SEQSTEPS, 1);
    g_signal_connect(S.length, "value-changed", G_CALLBACK(lenrep_changed), GINT_TO_POINTER(126));
    gtk_box_append(GTK_BOX(bar), S.length);
    gtk_box_append(GTK_BOX(bar), gtk_label_new("Repeat"));
    S.repeat = gtk_spin_button_new_with_range(0, MYM_SEQSTEPS - 1, 1);
    g_signal_connect(S.repeat, "value-changed", G_CALLBACK(lenrep_changed), GINT_TO_POINTER(127));
    gtk_box_append(GTK_BOX(bar), S.repeat);
    GtkWidget *close = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(close, "flat");
    gtk_widget_set_hexpand(close, TRUE);
    gtk_widget_set_halign(close, GTK_ALIGN_END);
    g_signal_connect(close, "clicked", G_CALLBACK(close_clicked), box);
    gtk_box_append(GTK_BOX(bar), close);
    gtk_box_append(GTK_BOX(box), bar);
    S.graph = gtk_drawing_area_new();
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(S.graph), 70);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(S.graph), graph_draw, NULL, NULL);
    gtk_box_append(GTK_BOX(box), S.graph);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 2);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
    for (int i = 0; i < MYM_SEQSTEPS; i++) {
        GtkWidget *en = gtk_entry_new();
        gtk_editable_set_width_chars(GTK_EDITABLE(en), 4);
        gtk_editable_set_max_width_chars(GTK_EDITABLE(en), 4);
        gtk_entry_set_max_length(GTK_ENTRY(en), 4);
        gtk_widget_add_css_class(en, "monospace");
        char tip[16];
        g_snprintf(tip, sizeof tip, "Step %02X", i);
        gtk_widget_set_tooltip_text(en, tip);
        g_signal_connect(en, "changed", G_CALLBACK(step_changed), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(grid), en, i % 16, i / 16, 1, 1);
        S.steps[i] = en;
    }
    gtk_box_append(GTK_BOX(box), grid);
    gtk_widget_set_visible(box, FALSE);
    return box;
}
