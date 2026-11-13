/* ymonkey: the welcome screen, the songs it starts from (starter.c), and Learn the YM: short topics on the chip
 * and on how a maxYMiser song is put together. */
#include <string.h>

#include "format.h"
#include "starter.h"
#include "ym.h"

MymSong *start_empty_song(void) { return starter_empty(); }

void start_with_a_beat(void)
{
    ym_song_replaced(starter_beat(), NULL);
    ym_toast("Press Space to hear it, then click a clip to change its notes");
}

/* ---------------------------------------------------------------- Learn the YM */
static const struct { const char *title, *text; } topics[] = {
    { "Three voices",
      "The Atari ST's sound chip, the Yamaha YM2149, has three voices: A, B and C. Each plays one note at a time, "
      "as a square wave: a buzzy, hollow tone, the sound of so many ST games and demos.\n\n"
      "One note at a time means chords are played by flicking between their notes, many times a second: an "
      "arpeggio. The Chord effect on a note, and the Chord presets, do that for you.\n\n"
      "In ymonkey each voice is a lane in the arrangement." },
    { "Noise",
      "As well as its square wave, each voice can play noise: a hiss whose pitch can change. Drums are made from "
      "noise (snares, hi-hats) and from squares falling quickly in pitch (kicks, toms).\n\n"
      "There's one noise generator for the whole chip, though. If two voices play noise at once, they share its "
      "pitch: whichever set it last wins. That's why it's usual to put the drums on one voice. ymonkey warns you "
      "at the bottom of the window when voices share the noise." },
    { "The buzzer",
      "The YM has one envelope: a shape that changes a voice's volume by itself, over and over. Played fast enough "
      "it becomes a wave of its own, the \"buzzer\": a fat, growling bass that is very much the ST's sound.\n\n"
      "Like the noise, there's only one, so two voices playing buzzer instruments at once change each other's "
      "sound. The Buzzer presets use it; ymonkey warns you when more than one voice does." },
    { "Timer effects",
      "The ST has timers (in its MFP chip) that can interrupt the computer thousands of times a second. Musicians "
      "found that changing the YM's settings from a timer, at a note's own pitch, makes sounds the chip can't make "
      "by itself:\n\n"
      "• SID: the voice's volume switched on and off at the note's pitch, a little out of tune. Named after the "
      "Commodore 64's chip, which it sounds like.\n"
      "• Sync-buzzer: the envelope restarted at the note's pitch: a hard, metallic bass.\n"
      "• Pulse width: the square made thinner and wider, a sweeping, rich tone.\n\n"
      "Each voice has its own timer, so all three can use timer effects at once. They take some of the ST's time, "
      "which is why demos use them with care." },
    { "Samples and the STe",
      "A sample is recorded sound. The plain ST can play samples through the YM by setting a voice's volume "
      "thousands of times a second (\"digidrums\": the Sampled presets), which uses that voice and a timer.\n\n"
      "The STe, the ST's later model, added DMA sound: real 8-bit samples played by their own hardware. Turn on "
      "STe drums above the lanes and a fourth lane appears, for sampled drums. A song with it needs an STe (or an "
      "emulator set up as one) to play." },
    { "Clips and the song list",
      "A maxYMiser song is a list of positions. At each position, each voice plays a pattern of 64 rows. In "
      "ymonkey a position is a column of the arrangement, and the pattern a voice plays there is a clip.\n\n"
      "The same pattern can play at many positions: copies made with Ctrl+drag or \"Repeat Next\" are linked, so "
      "changing the notes of one changes them all (the clip shows ⧉ and how many). \"Make Unique\" gives a clip "
      "its own copy.\n\n"
      "The little triangle on the ruler is where the song goes back to when it reaches the end. To move it, "
      "right-click a position number and choose \"Repeat the Song from Here\"." },
    { "Time",
      "A row lasts a number of ticks: the Speed. The music player runs 50 times a second (the Rate), so at speed "
      "6 a row is 6/50 of a second, and four rows (a beat) make 125 beats a minute.\n\n"
      "Instruments change on every tick: a volume envelope, a vibrato, a chord's notes. So a faster Rate makes "
      "them smoother, but the ST spends more of its time on music." },
    { "Going further",
      "ymonkey saves ordinary maxYMiser songs (SNDH files), so they open in maxYMiser itself on an ST, in mymgtk "
      "on Linux, and in STudio, for demos.\n\n"
      "When you want more control (every effect, the sequences behind each instrument, the second DMA channel), "
      "choose \"Open in mymgtk\" from the menu. Instruments you change there show up here as Custom: ymonkey "
      "plays them as they are.\n\n"
      "Each instrument's \"Under the Hood\" shows what it's made of in maxYMiser's terms: a good way to learn them." },
};

void start_learn(void)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Learn the YM");
    adw_dialog_set_content_width(d, 760);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    for (size_t i = 0; i < G_N_ELEMENTS(topics); i++) {
        GtkWidget *l = gtk_label_new(topics[i].text);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_yalign(GTK_LABEL(l), 0);
        gtk_label_set_selectable(GTK_LABEL(l), TRUE);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        gtk_widget_set_margin_start(box, 24);
        gtk_widget_set_margin_end(box, 24);
        gtk_widget_set_margin_top(box, 18);
        gtk_widget_set_margin_bottom(box, 18);
        GtkWidget *h = gtk_label_new(topics[i].title);
        gtk_widget_add_css_class(h, "title-2");
        gtk_label_set_xalign(GTK_LABEL(h), 0);
        gtk_box_append(GTK_BOX(box), h);
        gtk_box_append(GTK_BOX(box), l);
        GtkWidget *sc = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), box);
        char name[8];
        g_snprintf(name, sizeof name, "t%zu", i);
        gtk_stack_add_titled(GTK_STACK(stack), sc, name, topics[i].title);
    }
    GtkWidget *side = gtk_stack_sidebar_new();
    gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(side), GTK_STACK(stack));
    gtk_widget_set_size_request(side, 200, -1);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_append(GTK_BOX(row), side);
    gtk_widget_set_hexpand(stack, TRUE);
    gtk_box_append(GTK_BOX(row), stack);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), row);
    adw_dialog_set_child(d, tv);
    adw_dialog_present(d, GTK_WIDGET(ym_window));
}

/* ---------------------------------------------------------------- the welcome screen */
static AdwDialog *welcome;

static void close_welcome(void)
{
    if (welcome) adw_dialog_close(welcome);
}

static void on_beat(AdwActionRow *r, gpointer d) { (void)r; (void)d; close_welcome(); start_with_a_beat(); }
static void on_empty(AdwActionRow *r, gpointer d) { (void)r; (void)d; close_welcome(); ym_song_replaced(starter_empty(), NULL); }
static void on_open(AdwActionRow *r, gpointer d)
{
    (void)r; (void)d;
    close_welcome();
    gtk_widget_activate_action(GTK_WIDGET(ym_window), "win.open", NULL);
}
static void on_learn(AdwActionRow *r, gpointer d) { (void)r; (void)d; close_welcome(); start_learn(); }
static void on_example(AdwActionRow *r, gpointer path)
{
    (void)r;
    char *p = g_strdup(path);
    close_welcome();
    ym_open_path(p);
    g_free(p);
}

static void on_closed(AdwDialog *d, gpointer data) { (void)d; (void)data; welcome = NULL; }

static GtkWidget *action(GtkWidget *group, const char *icon, const char *title, const char *sub, GCallback cb,
                         gpointer data)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (sub) adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    if (icon) adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(icon));
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    g_signal_connect(row, "activated", cb, data);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), row);
    return row;
}

void start_welcome(void)
{
    welcome = adw_dialog_new();
    adw_dialog_set_title(welcome, "Welcome");
    adw_dialog_set_content_width(welcome, 520);
    adw_dialog_set_content_height(welcome, 620);
    g_signal_connect(welcome, "closed", G_CALLBACK(on_closed), NULL);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Make music on the Atari ST");
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g),
                                          "Songs are clips on three voice lanes, notes go in a piano roll, and "
                                          "instruments come from a library of ST sounds. What you save is an "
                                          "ordinary maxYMiser tune.");
    GtkWidget *b = action(g, "media-playback-start-symbolic", "Start with a Beat",
                          "A short tune to play with: chords, bass, drums and a lead", G_CALLBACK(on_beat), NULL);
    gtk_widget_add_css_class(b, "accent");
    action(g, "document-new-symbolic", "Empty Song", "Three empty clips and a lead sound", G_CALLBACK(on_empty), NULL);
    action(g, "document-open-symbolic", "Open a Song…", "A maxYMiser SNDH (.snd)", G_CALLBACK(on_open), NULL);
    action(g, "help-about-symbolic", "Learn the YM", "The ST's sound chip in eight short topics (F1)",
           G_CALLBACK(on_learn), NULL);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));

    char *dir = ym_examples_dir();
    GDir *dd = dir ? g_dir_open(dir, 0, NULL) : NULL;
    if (dd) {
        GtkWidget *ge = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(ge), "Examples");
        GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
        for (const char *n; (n = g_dir_read_name(dd));)
            if (g_str_has_suffix(n, ".SND") || g_str_has_suffix(n, ".snd")) g_ptr_array_add(names, g_strdup(n));
        g_dir_close(dd);
        g_ptr_array_sort_values(names, (GCompareFunc)g_strcmp0);
        for (guint i = 0; i < names->len; i++) {
            char *path = g_build_filename(dir, (char *)g_ptr_array_index(names, i), NULL);
            MymSong *s = mym_new();
            char *title = !mym_load_file(s, path) && s->title[0] ? g_strdup(s->title) : g_strdup(g_ptr_array_index(names, i));
            char *sub = s->artist[0] ? g_strdup(s->artist) : NULL;
            mym_free(s);
            GtkWidget *row = action(ge, "audio-x-generic-symbolic", title, sub, G_CALLBACK(on_example), path);
            g_object_set_data_full(G_OBJECT(row), "path", path, g_free);
            g_free(title);
            g_free(sub);
        }
        g_ptr_array_unref(names);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(ge));
    }
    g_free(dir);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(welcome, tv);
    adw_dialog_present(welcome, GTK_WIDGET(ym_window));
}
