#include "audio.h"

#include <SDL.h>

#include "engine/player.h"

static SDL_AudioDeviceID dev;

static void callback(void *ud, Uint8 *stream, int len)
{
    (void)ud;
    player_render((float *)stream, len / (int)(2 * sizeof(float)));
}

uint32_t audio_open(const char **err)
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        *err = SDL_GetError();
        return 0;
    }
    SDL_AudioSpec want = {0}, have;
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;            /* about 21 ms */
    want.callback = callback;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!dev) {
        *err = SDL_GetError();
        return 0;
    }
    player_open((uint32_t)have.freq);
    SDL_PauseAudioDevice(dev, 0);
    return (uint32_t)have.freq;
}

void audio_pause(int paused)
{
    if (dev) SDL_PauseAudioDevice(dev, paused);
}

void audio_close(void)
{
    if (dev) SDL_CloseAudioDevice(dev);
    dev = 0;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
