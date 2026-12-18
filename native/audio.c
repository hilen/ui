#include <math.h>
#include "hilen_ui.h"
#include <SDL3/SDL.h>
#include <stdlib.h>

const uint8_t *hl_pcm_data(HlVideo video, size_t *bytes);

typedef struct {
    SDL_AudioStream *stream;
    int64_t queued;
} Playback;

HlPlayback hl_playback_new(double volume) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return NULL;
    SDL_AudioSpec spec = { .format = SDL_AUDIO_S16LE, .channels = 2, .freq = 48000 };
    Playback *sound = calloc(1, sizeof(*sound));
    if (sound) {
        sound->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
        if (sound->stream && SDL_SetAudioStreamGain(sound->stream, volume)) return sound;
        if (sound->stream) SDL_DestroyAudioStream(sound->stream);
        free(sound);
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return NULL;
}

void hl_playback_drop(HlPlayback handle) {
    Playback *sound = handle;
    SDL_DestroyAudioStream(sound->stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    free(sound);
}

bool hl_playback_append(HlPlayback handle, HlVideo video, double start, double end) {
    Playback *sound = handle;
    size_t size;
    const uint8_t *pcm = hl_pcm_data(video, &size);
    if (start < 0 || end <= start || end > 86400) return false;
    int64_t first = llround(start * 48000) * 4;
    int64_t left = llround(end * 48000) * 4 - first;
    static const uint8_t zero[4096] = {0};
    while (left > 0) {
        bool silent = first >= size;
        int n = (int)SDL_min(left, silent ? sizeof(zero) : SDL_min(size - first, 65536));
        if (!SDL_PutAudioStreamData(sound->stream, silent ? zero : pcm + first, n)) return false;
        first += n;
        left -= n;
        sound->queued += n;
    }
    return true;
}

bool hl_playback_start(HlPlayback handle) {
    Playback *sound = handle;
    return SDL_FlushAudioStream(sound->stream) && SDL_ResumeAudioStreamDevice(sound->stream);
}

double hl_playback_time(HlPlayback handle) {
    Playback *sound = handle;
    int queued = SDL_GetAudioStreamQueued(sound->stream);
    return queued < 0 ? -1 : (sound->queued - queued) / 192000.0;
}
