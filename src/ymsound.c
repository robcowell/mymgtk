/* ymonkey: the instruments down the right. The song's instruments; + opens the library of presets (clicking
 * one builds it and plays it: try as many as you like); below, the selected instrument's designer (recipe.h),
 * and Under the Hood: what it is in maxYMiser's terms. An instrument made or changed in mymgtk can be played,
 * renamed, or replaced with a preset. */
#include <math.h>
#include <string.h>

#include "recipe.h"
#include "ym.h"

static GtkWidget *list, *gk, *namerow, *customlabel, *playslabel, *hoodview, *envarea;
static GtkWidget *kinddrop, *tonesw, *noisesw, *buzzsw, *wavedrop, *attack, *decay, *sustain, *level;
static GtkWidget *chorddrop, *chordspeed, *vibdepth, *vibdelay, *timerdrop, *timerdepth, *noisepitch, *drop, *digidrop;
static GtkWidget *grp_sound, *grp_env, *grp_pitch, *grp_timer, *grp_drum;
static GtkWidget *row_wave, *row_noisepitch, *row_drop, *row_digi, *row_attack, *row_sustain;
static GtkWidget *octave, *startdrop, *click, *arpdirdrop, *vibspeeddrop, *trem, *tremspeeddrop, *pwmspeeddrop;
static GtkWidget *row_click, *row_trem, *row_tremspeed, *row_arpdir, *row_chordspeed, *row_vibspeed, *row_vibdelay,
                 *row_pwmspeed, *row_timerdepth;
static int selinst = 1;
static bool syncing;
static Recipe cur;
static bool curvalid;
static int curpreset;

/* ---------------------------------------------------------------- playing an instrument */
static guint offtimer;
static gboolean preview_off(gpointer d) { (void)d; offtimer = 0; ym_jam_off(0); return G_SOURCE_REMOVE; }

static void preview(int inst)
{
    Recipe r;
    bool drum = recipe_read(ym_song, inst, &r, NULL) && r.kind != RK_TONE;
    ym_jam(drum ? 60 : 48, inst, 0);
    if (offtimer) g_source_remove(offtimer);
    offtimer = g_timeout_add(drum ? 500 : 600, preview_off, NULL);
}

static bool slot_used(int i)
{
    const uint8_t *in = mym_inst(ym_song, i);
    if (in[0]) return true;
    for (int k = 0; k < SEQ_KINDS; k++) if (in[IN_SEQ + k]) return true;
    return false;
}

static void inst_name(int i, char *out)
{
    memcpy(out, mym_inst(ym_song, i), IN_NAMELEN);
    out[IN_NAMELEN] = 0;
}

/* ---------------------------------------------------------------- warnings for the status bar */
const char *sound_view_warnings(void)
{
    static char buf[600];
    uint8_t voices[MYM_INSTRUMENTS + 1];
    recipe_voices(ym_song, voices);
    uint8_t noise = 0, buzz = 0;
    int nn = 0, nb = 0;
    for (int i = 1; i <= MYM_INSTRUMENTS; i++) {
        if (!voices[i]) continue;
        if (recipe_uses_noise(ym_song, i)) { noise |= voices[i]; nn++; }
        if (recipe_uses_buzzer(ym_song, i)) { buzz |= voices[i]; nb++; }
    }
    bool n2 = (noise & (noise - 1)) != 0, b2 = (buzz & (buzz - 1)) != 0;
    if (!n2 && !b2) return NULL;
    buf[0] = 0;
    if (n2)
        g_strlcat(buf, "The YM has one noise generator for all three voices: more than one voice plays instruments "
                       "with noise, so the noise's pitch is whichever set it last. Drums and hats on one voice avoid "
                       "that. ", sizeof buf);
    if (b2)
        g_strlcat(buf, "The buzzer (the YM's envelope) is one for the whole chip: more than one voice plays buzzer "
                       "instruments, so they change each other's sound if they play at the same time.", sizeof buf);
    return buf;
}

/* ---------------------------------------------------------------- the designer */
static void show_rows(void)
{
    bool tone = cur.kind == RK_TONE;
    gtk_widget_set_visible(grp_sound, tone);
    gtk_widget_set_visible(grp_pitch, tone);
    gtk_widget_set_visible(grp_timer, tone);
    gtk_widget_set_visible(grp_drum, !tone);
    gtk_widget_set_visible(grp_env, cur.kind != RK_DIGI);
    gtk_widget_set_visible(row_wave, tone && (cur.buzzer || cur.timer == RT_SYNCBUZZ));
    gtk_widget_set_visible(row_noisepitch, (tone && (cur.noise || cur.click)) || cur.kind == RK_SNARE || cur.kind == RK_HAT ||
                                               cur.kind == RK_SWEEP || cur.kind == RK_KICK);
    gtk_widget_set_visible(row_drop, cur.kind == RK_KICK || cur.kind == RK_TOM || cur.kind == RK_SNARE);
    gtk_widget_set_visible(row_digi, cur.kind == RK_DIGI);
    gtk_widget_set_visible(row_attack, tone);
    gtk_widget_set_visible(row_sustain, tone);
    gtk_widget_set_visible(row_timerdepth, tone && cur.timer != RT_NONE);
    gtk_widget_set_visible(row_pwmspeed, tone && cur.timer == RT_PWM);
    gtk_widget_set_visible(row_click, tone && !cur.noise);
    gtk_widget_set_visible(row_trem, tone);
    gtk_widget_set_visible(row_tremspeed, tone && cur.trem);
    gtk_widget_set_visible(row_arpdir, cur.chord != 0);
    gtk_widget_set_visible(row_chordspeed, cur.chord != 0);
    gtk_widget_set_visible(row_vibspeed, cur.vibdepth != 0);
    gtk_widget_set_visible(row_vibdelay, cur.vibdepth != 0);
}

static void set_scale(GtkWidget *w, int v) { gtk_range_set_value(GTK_RANGE(w), v); }

static void fill(void)
{
    syncing = true;
    char name[IN_NAMELEN + 1];
    inst_name(selinst, name);
    gtk_editable_set_text(GTK_EDITABLE(namerow), name);
    curvalid = recipe_read(ym_song, selinst, &cur, &curpreset);
    if (!curvalid) {
        GtkWidget *all[] = { gk, grp_sound, grp_drum, grp_env, grp_pitch, grp_timer };
        for (size_t i = 0; i < G_N_ELEMENTS(all); i++) gtk_widget_set_visible(all[i], FALSE);
    } else
        gtk_widget_set_visible(gk, TRUE);
    gtk_widget_set_visible(customlabel, !curvalid);
    if (!slot_used(selinst))
        gtk_label_set_text(GTK_LABEL(customlabel), "This instrument is empty: press + to choose a sound for it.");
    else
        gtk_label_set_text(GTK_LABEL(customlabel),
                           "Made (or changed) in mymgtk or maxYMiser, so ymonkey plays it as it is: you can rename it "
                           "or replace it with a preset. Under the Hood shows how it works.");
    if (curvalid) {
        gtk_drop_down_set_selected(GTK_DROP_DOWN(kinddrop), cur.kind);
        gtk_switch_set_active(GTK_SWITCH(tonesw), cur.tone);
        gtk_switch_set_active(GTK_SWITCH(noisesw), cur.noise);
        gtk_switch_set_active(GTK_SWITCH(buzzsw), cur.buzzer);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(wavedrop), cur.wave);
        set_scale(attack, cur.attack);
        set_scale(decay, cur.decay);
        set_scale(sustain, cur.sustain);
        set_scale(level, 15 - cur.level);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(chorddrop), cur.chord);
        set_scale(chordspeed, cur.chordspeed ? cur.chordspeed : 1);
        set_scale(vibdepth, cur.vibdepth);
        set_scale(vibdelay, cur.vibdelay);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(timerdrop), cur.timer);
        set_scale(timerdepth, cur.timerdepth);
        set_scale(noisepitch, 31 - cur.noisepitch);
        set_scale(drop, cur.drop);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(digidrop), cur.drop & 1);
        set_scale(octave, cur.octave);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(startdrop), cur.start);
        set_scale(click, cur.click);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(arpdirdrop), cur.arpdir);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(vibspeeddrop), cur.vibspeed);
        set_scale(trem, cur.trem);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(tremspeeddrop), cur.tremspeed);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(pwmspeeddrop), cur.pwmspeed);
        show_rows();
    }
    gtk_widget_set_visible(playslabel, slot_used(selinst));
    if (slot_used(selinst)) {
        char what[200];
        recipe_summary(ym_song, selinst, what, sizeof what);
        char *m = g_markup_printf_escaped("<b>Plays:</b> %s", what);
        gtk_label_set_markup(GTK_LABEL(playslabel), m);
        g_free(m);
    }
    char *hood = slot_used(selinst) ? recipe_describe(ym_song, selinst) : NULL;
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(hoodview)), hood ? hood : "", -1);
    free(hood);
    gtk_widget_queue_draw(envarea);
    syncing = false;
}

/* a designer change: rebuilt as a designer instrument, one undo step for a run of changes to one control */
static GtkWidget *lastcontrol;
static gint64 lastedit;

static void rebuild(GtkWidget *control)
{
    if (syncing || !curvalid) return;
    gint64 now = g_get_monotonic_time();
    bool merge = control == lastcontrol && now - lastedit < 1500000;
    lastcontrol = control;
    lastedit = now;
    if (!merge) ym_begin();
    if (!recipe_build(ym_song, selinst, &cur, 0, NULL)) {
        if (!merge) ym_cancel();
        ym_toast("The song has no free sequences (or samples) left for that");
        fill();
        return;
    }
    ym_edited();
    preview(selinst);
}

static void on_drop(GObject *o, GParamSpec *p, gpointer field)
{
    (void)p;
    if (syncing) return;
    *(uint8_t *)field = (uint8_t)gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (field == &cur.kind) {
        /* a new kind starts from its preset's shape */
        for (int i = 0; i < recipe_npresets; i++)
            if (recipe_presets[i].r.kind == cur.kind) { uint8_t s = cur.sample; cur = recipe_presets[i].r; cur.sample = s; break; }
        show_rows();
    }
    show_rows();
    rebuild(GTK_WIDGET(o));
}

static void on_digi(GObject *o, GParamSpec *p, gpointer d)
{
    (void)p; (void)d;
    if (syncing) return;
    cur.drop = (uint8_t)gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    rebuild(GTK_WIDGET(o));
}

static void on_switch(GObject *o, GParamSpec *p, gpointer field)
{
    (void)p;
    if (syncing) return;
    *(bool *)field = gtk_switch_get_active(GTK_SWITCH(o));
    if (!cur.tone && !cur.noise && !cur.buzzer) {
        cur.tone = true;
        syncing = true;
        gtk_switch_set_active(GTK_SWITCH(tonesw), TRUE);
        syncing = false;
    }
    show_rows();
    rebuild(GTK_WIDGET(o));
}

typedef struct { uint8_t *field; bool inverted; int max; } ScaleField;
static void free_field(gpointer data, GClosure *c) { (void)c; g_free(data); }

static void on_scale(GtkRange *r, gpointer data)
{
    if (syncing) return;
    ScaleField *f = data;
    int v = (int)lround(gtk_range_get_value(r));
    v = f->inverted ? f->max - v : v;
    if (*f->field == (uint8_t)v) return;
    *f->field = (uint8_t)v;
    show_rows();
    gtk_widget_queue_draw(envarea);
    rebuild(GTK_WIDGET(r));
}

static GtkWidget *scale_row(GtkWidget *group, const char *title, const char *sub, int lo, int hi, uint8_t *field,
                            bool inverted, GtkWidget **rowout)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (sub) adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    GtkWidget *s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, lo, hi, 1);
    gtk_scale_set_draw_value(GTK_SCALE(s), FALSE);
    gtk_widget_set_size_request(s, 130, -1);
    gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
    ScaleField *f = g_new(ScaleField, 1);
    f->field = field;
    f->inverted = inverted;
    f->max = hi;
    g_signal_connect_data(s, "value-changed", G_CALLBACK(on_scale), f, free_field, 0);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), s);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    if (rowout) *rowout = row;
    return s;
}

static GtkWidget *drop_row(GtkWidget *group, const char *title, const char *const *items, gpointer field,
                           GCallback cb, GtkWidget **rowout)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    GtkWidget *d = gtk_drop_down_new_from_strings(items);
    gtk_widget_set_valign(d, GTK_ALIGN_CENTER);
    g_signal_connect(d, "notify::selected", cb ? cb : G_CALLBACK(on_drop), field);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), d);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    if (rowout) *rowout = row;
    return d;
}

static GtkWidget *switch_row(GtkWidget *group, const char *title, const char *sub, bool *field)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (sub) adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    GtkWidget *s = gtk_switch_new();
    gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
    g_signal_connect(s, "notify::active", G_CALLBACK(on_switch), field);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), s);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    return s;
}

/* the volume envelope, drawn: the steps of its volume sequence over the first half second */
static void draw_env(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d)
{
    (void)a; (void)d;
    GdkRGBA fg;
    gtk_widget_get_color(envarea, &fg);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.06);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);
    int q = mym_inst(ym_song, selinst)[IN_SEQ + SEQ_VOL];
    if (!q) return;
    int len = mym_seq_length(ym_song, q), rep = mym_seq_repeat(ym_song, q);
    const int ticks = 40;
    const double *col = ym_palette[selinst % 8];
    cairo_set_source_rgba(cr, col[0], col[1], col[2], 0.9);
    cairo_move_to(cr, 0, h);
    for (int t = 0, step = 0; t < ticks; t++) {
        int v = mym_seq_word(ym_song, q, step) & 15;
        cairo_line_to(cr, (double)t * w / ticks, h - 2 - v * (h - 4) / 15.0);
        cairo_line_to(cr, (double)(t + 1) * w / ticks, h - 2 - v * (h - 4) / 15.0);
        if (++step >= len) step = rep;
    }
    cairo_line_to(cr, w, h);
    cairo_close_path(cr);
    cairo_fill(cr);
}

static void on_name(GtkEditable *e, gpointer d)
{
    (void)d;
    if (syncing) return;
    char name[IN_NAMELEN + 1];
    inst_name(selinst, name);
    const char *t = gtk_editable_get_text(e);
    if (!strncmp(name, t, IN_NAMELEN)) return;
    ym_begin();
    uint8_t *in = mym_inst(ym_song, selinst);
    memset(in, 0, IN_NAMELEN + 1);
    g_strlcpy((char *)in, t, IN_NAMELEN + 1);
    /* (the name isn't in the checksum: a recipe stays known) */
    ym_edited();
}

/* ---------------------------------------------------------------- the list */
static void on_row_selected(GtkListBox *b, GtkListBoxRow *row, gpointer d)
{
    (void)b; (void)d;
    if (syncing || !row) return;
    selinst = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "inst"));
    roll_view_set_instrument(selinst);
    fill();
}

static void on_play_clicked(GtkButton *b, gpointer d)
{
    (void)b;
    preview(GPOINTER_TO_INT(d));
}

static GtkWidget *list_row(int i)
{
    GtkWidget *row = adw_action_row_new();
    char name[IN_NAMELEN + 1];
    inst_name(i, name);
    char *title = g_strdup_printf("%d  %s", i, name[0] ? name : "(no name)");
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    g_free(title);
    Recipe r;
    int preset;
    const char *sub;
    char sb[256];
    if (recipe_read(ym_song, i, &r, &preset)) {
        if (preset && strncmp(name, recipe_presets[preset - 1].name, IN_NAMELEN)) {
            g_snprintf(sb, sizeof sb, "From the library: %s", recipe_presets[preset - 1].name);
            sub = sb;
        } else if (preset)
            sub = "From the library";
        else {
            g_snprintf(sb, sizeof sb, "Designed in ymonkey: %s", recipe_kind_names[r.kind]);
            sub = sb;
        }
    } else if (slot_used(i)) {
        /* (what it plays, so a SID or a digidrum made elsewhere shows as one) */
        char what[200];
        recipe_summary(ym_song, i, what, sizeof what);
        g_snprintf(sb, sizeof sb, "Custom: %s", what);
        sub = sb;
    } else
        sub = "Empty";
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 2);
    GtkWidget *swatch = gtk_drawing_area_new();
    gtk_widget_set_size_request(swatch, 12, 28);
    gtk_widget_set_valign(swatch, GTK_ALIGN_CENTER);
    char css[16];
    g_snprintf(css, sizeof css, "swatch%d", i % 8);
    gtk_widget_add_css_class(swatch, css);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), swatch);
    GtkWidget *play = gtk_button_new_from_icon_name("media-playback-start-symbolic");
    gtk_widget_add_css_class(play, "flat");
    gtk_widget_set_valign(play, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(play, "Hear it");
    g_signal_connect(play, "clicked", G_CALLBACK(on_play_clicked), GINT_TO_POINTER(i));
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), play);
    g_object_set_data(G_OBJECT(row), "inst", GINT_TO_POINTER(i));
    return row;
}

void sound_view_refresh(void)
{
    syncing = true;
    gtk_list_box_remove_all(GTK_LIST_BOX(list));
    GtkListBoxRow *sel = NULL;
    if (!slot_used(selinst)) {
        for (int i = 1; i <= MYM_INSTRUMENTS; i++) if (slot_used(i)) { selinst = i; break; }
    }
    for (int i = 1; i <= MYM_INSTRUMENTS; i++) {
        if (!slot_used(i) && i != selinst) continue;
        GtkWidget *row = list_row(i);
        gtk_list_box_append(GTK_LIST_BOX(list), row);
        if (i == selinst) sel = GTK_LIST_BOX_ROW(row);
    }
    if (sel) gtk_list_box_select_row(GTK_LIST_BOX(list), sel);
    syncing = false;
    fill();
}

void sound_view_select(int inst)
{
    if (inst < 1 || inst > MYM_INSTRUMENTS || inst == selinst) return;
    selinst = inst;
    sound_view_refresh();
}

/* ---------------------------------------------------------------- the library */
static int libslot;            /* the instrument the library builds into */
static bool libnew;            /* it's a new one (nothing built yet) */

static void on_preset(AdwActionRow *row, gpointer d)
{
    (void)row;
    int i = GPOINTER_TO_INT(d);
    const RecipePreset *p = &recipe_presets[i];
    ym_begin();
    if (!recipe_build(ym_song, libslot, &p->r, i + 1, p->name)) {
        ym_cancel();
        ym_toast("The song has no free sequences (or samples) left for that");
        return;
    }
    libnew = false;
    selinst = libslot;
    roll_view_set_instrument(libslot);
    ym_edited();
    preview(libslot);
    ym_status("%s, as instrument %d: %s", p->name, libslot, p->about);
}

static void library(bool replace)
{
    libslot = replace ? selinst : recipe_free_slot(ym_song);
    if (!libslot) { ym_toast("All 32 instruments are in use"); return; }
    libnew = !replace;
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, replace ? "Replace with a Preset" : "Add an Instrument");
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *intro = adw_preferences_group_new();
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(intro),
                                          "Click a sound to hear it as this instrument: try as many as you like, "
                                          "then close this. Each try can be undone.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(intro));
    const char *groups[] = { "Leads", "Bass", "Chords", "Drums" };
    for (size_t g = 0; g < G_N_ELEMENTS(groups); g++) {
        GtkWidget *grp = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), groups[g]);
        for (int i = 0; i < recipe_npresets; i++) {
            if (strcmp(recipe_presets[i].group, groups[g])) continue;
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), recipe_presets[i].name);
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), recipe_presets[i].about);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("media-playback-start-symbolic"));
            g_signal_connect(row, "activated", G_CALLBACK(on_preset), GINT_TO_POINTER(i));
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
        }
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp));
    }
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    adw_dialog_present(d, GTK_WIDGET(ym_window));
}

static void on_add(GtkButton *b, gpointer d) { (void)b; (void)d; library(false); }
static void on_replace(GtkButton *b, gpointer d) { (void)b; (void)d; library(true); }

/* ---------------------------------------------------------------- building the sidebar */
static uint8_t dummy;

GtkWidget *sound_view_new(void)
{
    GtkCssProvider *css = gtk_css_provider_new();
    GString *s = g_string_new("");
    for (int i = 0; i < 8; i++)
        g_string_append_printf(s, ".swatch%d { background-color: rgb(%d,%d,%d); border-radius: 3px; }\n", i,
                               (int)(ym_palette[i][0] * 255), (int)(ym_palette[i][1] * 255), (int)(ym_palette[i][2] * 255));
    gtk_css_provider_load_from_string(css, s->str);
    g_string_free(s, TRUE);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(head, 12);
    gtk_widget_set_margin_end(head, 8);
    gtk_widget_set_margin_top(head, 8);
    gtk_widget_set_margin_bottom(head, 6);
    GtkWidget *t = gtk_label_new("Instruments");
    gtk_widget_add_css_class(t, "heading");
    gtk_widget_set_hexpand(t, TRUE);
    gtk_label_set_xalign(GTK_LABEL(t), 0);
    gtk_box_append(GTK_BOX(head), t);
    GtkWidget *add = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_widget_set_tooltip_text(add, "Add an instrument from the library");
    gtk_widget_add_css_class(add, "flat");
    g_signal_connect(add, "clicked", G_CALLBACK(on_add), NULL);
    gtk_box_append(GTK_BOX(head), add);
    gtk_box_append(GTK_BOX(box), head);

    list = gtk_list_box_new();
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
    g_signal_connect(list, "row-selected", G_CALLBACK(on_row_selected), NULL);
    GtkWidget *ls = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(ls), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ls), list);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(ls), 160);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(ls), 260);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(ls), TRUE);
    gtk_widget_set_margin_start(ls, 12);
    gtk_widget_set_margin_end(ls, 12);
    gtk_box_append(GTK_BOX(box), ls);

    GtkWidget *page = adw_preferences_page_new();
    gtk_widget_set_vexpand(page, TRUE);
    GtkWidget *g0 = adw_preferences_group_new();
    namerow = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(namerow), "Name");
    gtk_editable_set_max_width_chars(GTK_EDITABLE(namerow), IN_NAMELEN);
    g_signal_connect(namerow, "changed", G_CALLBACK(on_name), NULL);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g0), namerow);
    GtkWidget *rep = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rep), "Replace with a Preset…");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(rep), TRUE);
    adw_action_row_add_suffix(ADW_ACTION_ROW(rep), gtk_image_new_from_icon_name("go-next-symbolic"));
    g_signal_connect(rep, "activated", G_CALLBACK(on_replace), NULL);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g0), rep);
    customlabel = gtk_label_new("");
    gtk_label_set_wrap(GTK_LABEL(customlabel), TRUE);
    gtk_label_set_xalign(GTK_LABEL(customlabel), 0);
    gtk_widget_add_css_class(customlabel, "dim-label");
    gtk_widget_set_margin_top(customlabel, 12);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g0), customlabel);
    playslabel = gtk_label_new("");
    gtk_label_set_wrap(GTK_LABEL(playslabel), TRUE);
    gtk_label_set_xalign(GTK_LABEL(playslabel), 0);
    gtk_widget_set_margin_top(playslabel, 10);
    gtk_widget_set_tooltip_text(playslabel, "What the instrument plays: the sounds its mixer turns on, its timer "
                                            "effect, and what moves its pitch (Under the Hood has the details)");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g0), playslabel);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g0));

    gk = adw_preferences_group_new();
    kinddrop = drop_row(gk, "Kind of sound", (const char *[]){ "Tone", "Kick", "Snare", "Hi-hat", "Tom", "Noise sweep",
                                                                "Sampled drum", NULL }, &cur.kind, NULL, NULL);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(gk));

    grp_sound = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp_sound), "What Sounds");
    tonesw = switch_row(grp_sound, "Square wave", "The voice's tone", &cur.tone);
    noisesw = switch_row(grp_sound, "Noise", "One noise generator for all three voices", &cur.noise);
    buzzsw = switch_row(grp_sound, "Buzzer", "The envelope played as a wave: one for the whole chip", &cur.buzzer);
    wavedrop = drop_row(grp_sound, "Buzzer shape", (const char *[]){ "Saw down", "Triangle", "Saw up",
                                                                     "Triangle (inverted)", NULL },
                        &cur.wave, NULL, &row_wave);
    click = scale_row(grp_sound, "Noise click", "Ticks of noise as each note starts: a chiff or a pluck", 0, 3,
                      &cur.click, false, &row_click);
    noisepitch = scale_row(grp_sound, "Noise pitch", NULL, 0, 31, &cur.noisepitch, true, &row_noisepitch);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp_sound));

    grp_drum = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp_drum), "Drum");
    drop = scale_row(grp_drum, "Pitch drop", "How fast the pitch falls", 1, 15, &cur.drop, false, &row_drop);
    digidrop = drop_row(grp_drum, "Sample", (const char *[]){ "Kick", "Snare", NULL }, &dummy, G_CALLBACK(on_digi), &row_digi);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp_drum));

    grp_env = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp_env), "Volume");
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(grp_env),
                                          "The YM has no release: a note stops at once when the next one starts.");
    envarea = gtk_drawing_area_new();
    gtk_widget_set_size_request(envarea, -1, 56);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(envarea), draw_env, NULL, NULL);
    gtk_widget_set_margin_bottom(envarea, 8);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp_env), envarea);
    attack = scale_row(grp_env, "Attack", "Ticks to full volume", 0, 15, &cur.attack, false, &row_attack);
    decay = scale_row(grp_env, "Decay", "How slowly it falls (0: it doesn't)", 0, 15, &cur.decay, false, NULL);
    sustain = scale_row(grp_env, "Sustain", "The volume it holds", 0, 15, &cur.sustain, false, &row_sustain);
    level = scale_row(grp_env, "Loudness", "The whole instrument", 0, 15, &cur.level, true, NULL);
    trem = scale_row(grp_env, "Tremolo", "The volume wobbling once it settles", 0, 3, &cur.trem, false, &row_trem);
    tremspeeddrop = drop_row(grp_env, "Tremolo speed", (const char *[]){ "Fast", "Slow", NULL }, &cur.tremspeed, NULL,
                             &row_tremspeed);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp_env));

    grp_pitch = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp_pitch), "Pitch");
    octave = scale_row(grp_pitch, "Octave", "Play it higher or lower than the note", -2, 2, (uint8_t *)&cur.octave,
                       false, NULL);
    gtk_scale_add_mark(GTK_SCALE(octave), 0, GTK_POS_BOTTOM, NULL);
    startdrop = drop_row(grp_pitch, "Start of the note",
                         (const char *[]){ "Plain", "Blip up an octave", "Blip up a fifth", "Zip down", "Scoop up", NULL },
                         &cur.start, NULL, NULL);
    chorddrop = drop_row(grp_pitch, "Chord", (const char *[]){ "None", "Major", "Minor", "Sus2", "Sus4", "Diminished",
                                                               "Augmented", "Power", "Octave", NULL },
                         &cur.chord, NULL, NULL);
    arpdirdrop = drop_row(grp_pitch, "Chord order", (const char *[]){ "Up", "Down", "Up and down", NULL }, &cur.arpdir,
                          NULL, &row_arpdir);
    chordspeed = scale_row(grp_pitch, "Chord speed", "Ticks a chord note (1: fastest)", 1, 4, &cur.chordspeed, false,
                           &row_chordspeed);
    vibdepth = scale_row(grp_pitch, "Vibrato", "How wide", 0, 15, &cur.vibdepth, false, NULL);
    vibspeeddrop = drop_row(grp_pitch, "Vibrato speed", (const char *[]){ "Normal", "Fast", "Slow", "Slower", NULL },
                            &cur.vibspeed, NULL, &row_vibspeed);
    vibdelay = scale_row(grp_pitch, "Vibrato delay", "How long before it starts", 0, 15, &cur.vibdelay, false,
                         &row_vibdelay);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp_pitch));

    grp_timer = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp_timer), "Timer Effect");
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(grp_timer),
                                          "The ST's MFP timers change the sound at the note's pitch: each voice has "
                                          "its own timer.");
    timerdrop = drop_row(grp_timer, "Effect", (const char *[]){ "None", "SID", "Sync-buzzer", "Pulse width (PWM)", NULL },
                         &cur.timer, NULL, NULL);
    timerdepth = scale_row(grp_timer, "Amount", "SID: detune · sync-buzzer: pitch · PWM: sweep", 0, 15, &cur.timerdepth,
                           false, &row_timerdepth);
    pwmspeeddrop = drop_row(grp_timer, "Sweep speed", (const char *[]){ "Normal", "Fast", "Slow", "Slower", NULL },
                            &cur.pwmspeed, NULL, &row_pwmspeed);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp_timer));


    GtkWidget *gh = adw_preferences_group_new();
    GtkWidget *exp = gtk_expander_new("Under the Hood");
    hoodview = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(hoodview), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(hoodview), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(hoodview), GTK_WRAP_WORD_CHAR);
    gtk_widget_set_margin_top(hoodview, 6);
    gtk_expander_set_child(GTK_EXPANDER(exp), hoodview);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gh), exp);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(gh));
    gtk_box_append(GTK_BOX(box), page);
    return box;
}
