/* (temporary: the parts of ymonkey still to come) */
#include "ym.h"
GtkWidget *roll_view_new(void) { return gtk_label_new("The piano roll"); }
void roll_view_show(int track, int pos) { (void)track; (void)pos; }
void roll_view_refresh(void) {}
void roll_view_tick(int pos, int row, bool playing) { (void)pos; (void)row; (void)playing; }
void roll_view_instruments_changed(void) {}
void roll_view_set_instrument(int inst) { (void)inst; }
int roll_view_instrument(void) { return 1; }
void roll_view_release_all(void) {}
void roll_view_midi_note(int note, int velocity) { (void)note; (void)velocity; }
GtkWidget *sound_view_new(void) { return gtk_label_new("Instruments"); }
void sound_view_refresh(void) {}
void sound_view_select(int inst) { (void)inst; }
const char *sound_view_warnings(void) { return NULL; }
void start_welcome(void) {}
void start_with_a_beat(void) {}
void start_learn(void) {}
MymSong *start_empty_song(void)
{
    MymSong *s = mym_new();
    mym_clear_song(s);
    mym_clear_voices(s);
    s->state[ST_DMAMODE] = 0;
    uint8_t e[4] = { 0, 1, 2, MYM_PAT_EMPTY };
    memcpy(s->songlist[0], e, 4);
    return s;
}
void export_audio(void) {}
void export_sndh(void) {}
void export_mys_myv(void) {}
