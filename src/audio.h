/* Sound out through SDL2: the player rendered on SDL's audio thread. */
#ifndef MYM_AUDIO_H
#define MYM_AUDIO_H

#include <stdint.h>

/* opens the default output (float stereo); returns its rate, or 0 with *err set */
uint32_t audio_open(const char **err);
void audio_close(void);
void audio_pause(int paused);       /* (while a WAV export uses the machine) */

#endif
