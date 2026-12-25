#include "hilen_ui.h"
#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

static unsigned requests;
static bool active = true;
static bool held;
static bool restore_saver;

static bool display_hold(void) {
    bool wanted = requests && active;
    if (held == wanted) return true;
    if (wanted) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return false;
        restore_saver = SDL_ScreenSaverEnabled();
        if (restore_saver && !SDL_DisableScreenSaver()) {
            SDL_EnableScreenSaver();
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return false;
        }
    } else {
        if (restore_saver) SDL_EnableScreenSaver();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    held = wanted;
    return true;
}

bool hl_screen_acquire(void) {
    requests++;
    if (display_hold()) return true;
    requests--;
    return false;
}

void hl_screen_release(void) {
    if (requests) requests--;
    display_hold();
}

bool hl_screen_awake(void) { return held; }
void hl_screen_active(bool value) { active = value; display_hold(); }

typedef struct Command {
    int32_t kind;
    double position;
    struct Command *next;
} Command;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Command *first, *last;
static char *title, *artist, *album;
static double duration, position;
static bool playing;

void hl_media_command(int32_t kind, double at) {
    pthread_mutex_lock(&lock);
    if (title) {
        Command *item = malloc(sizeof(*item));
        if (item) {
            *item = (Command){kind, at, NULL};
            if (last) last->next = item;
            else first = item;
            last = item;
        }
    }
    pthread_mutex_unlock(&lock);
}

static bool SDLCALL media_key(void *context, SDL_Event *event) {
    if (event->type != SDL_EVENT_KEY_DOWN || event->key.repeat) return true;
    switch (event->key.scancode) {
        case SDL_SCANCODE_MEDIA_PLAY: hl_media_command(1, 0); break;
        case SDL_SCANCODE_MEDIA_PAUSE: hl_media_command(2, 0); break;
        case SDL_SCANCODE_MEDIA_PLAY_PAUSE: hl_media_command(3, 0); break;
        case SDL_SCANCODE_MEDIA_STOP: hl_media_command(4, 0); break;
        case SDL_SCANCODE_MEDIA_NEXT_TRACK: hl_media_command(5, 0); break;
        case SDL_SCANCODE_MEDIA_PREVIOUS_TRACK: hl_media_command(6, 0); break;
    }
    return true;
}

void hl_media_set(const char *name, const char *who, const char *record, double seconds) {
    bool watch = !title;
    pthread_mutex_lock(&lock);
    free(title); free(artist); free(album);
    title = strdup(name);
    artist = strdup(who);
    album = strdup(record);
    duration = seconds;
    playing = false;
    position = 0;
    pthread_mutex_unlock(&lock);
    if (watch) SDL_AddEventWatch(media_key, NULL);
}

void hl_media_playback(bool running, double at) {
    playing = running;
    position = at;
}

int32_t hl_media_next(void) {
    pthread_mutex_lock(&lock);
    int kind = first ? first->kind : 0;
    pthread_mutex_unlock(&lock);
    return kind;
}

double hl_media_take(void) {
    pthread_mutex_lock(&lock);
    double at = 0;
    if (first) {
        Command *item = first;
        at = item->position;
        first = item->next;
        if (!first) last = NULL;
        free(item);
    }
    pthread_mutex_unlock(&lock);
    return at;
}

bool hl_media_matches(const char *name, double seconds, double at, bool running) {
    return title && !strcmp(name, title) && duration == seconds && position == at && playing == running;
}

void hl_media_clear(void) {
    SDL_RemoveEventWatch(media_key, NULL);
    pthread_mutex_lock(&lock);
    free(title); free(artist); free(album);
    title = artist = album = NULL;
    while (first) {
        Command *item = first;
        first = item->next;
        free(item);
    }
    last = NULL;
    pthread_mutex_unlock(&lock);
}

bool hl_media_empty(void) { return !title; }
