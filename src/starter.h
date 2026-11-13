/* ymonkey's new songs (docs/ymonkey.md), made in code from presets (recipe.h) and notes (roll.h). No GTK. */
#ifndef MYM_STARTER_H
#define MYM_STARTER_H

#include "model.h"

/* an empty song: one position, an empty clip in each voice, a Square Lead as instrument 1; plain ST, speed 6 */
MymSong *starter_empty(void);
/* "My First Tune": chords, a bass, drums and a lead over four positions (Am F C G), from presets */
MymSong *starter_beat(void);
/* the STe drum kit into samples 1-4 (kick, snare, closed hat, open hat) for the drums lane */
void starter_ste_kit(MymSong *s);

#endif
