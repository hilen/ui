#ifndef TEST_EVENTS_H
#define TEST_EVENTS_H
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <unistd.h>

static atomic_bool released;

static void verify_end(void) {
    assert(atomic_load(&released));
}

static void prepare_preview(void) {
    assert(atexit(verify_end) == 0);
    alarm(10);
    assert(setenv("SDL_VIDEO_DRIVER", "dummy", 1) == 0);
    assert(setenv("UI_TEST_HUMAN", "1", 1) == 0);
}

static void push_key(Uint32 type, SDL_Scancode code) {
    SDL_Event event;
    SDL_zero(event);
    event.type = type;
    event.key.scancode = code;
    event.key.down = type == SDL_EVENT_KEY_DOWN;
    assert(SDL_PushEvent(&event));
}

static void step(void) {
    push_key(SDL_EVENT_KEY_UP, SDL_SCANCODE_LCTRL);
    push_key(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_LCTRL);
    push_key(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_RCTRL);
    push_key(SDL_EVENT_KEY_UP, SDL_SCANCODE_LCTRL);
    push_key(SDL_EVENT_KEY_UP, SDL_SCANCODE_RCTRL);
}

static Uint32 pixel(SDL_Surface *surface, int x, int y) {
    Uint8 r, g, b, a;
    assert(SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a));
    return (r << 16) | (g << 8) | b;
}

static SDL_Surface *preview_pixels(void) {
    SDL_Window **windows = SDL_GetWindows(NULL);
    assert(windows && windows[0]);
    SDL_Renderer *renderer = SDL_GetRenderer(windows[0]);
    SDL_free(windows);
    SDL_Surface *surface = SDL_RenderReadPixels(renderer, NULL);
    assert(surface && surface->w == 1200 && surface->h == 1000);
    return surface;
}

static void inspect_preview(void *data) {
    SDL_Surface *surface = preview_pixels();
    assert(pixel(surface, 639, 479) == 0x112233);
    assert(pixel(surface, 640, 479) == 0x597c95);
    assert(pixel(surface, 639, 480) == 0x597c95);
    assert(pixel(surface, 40, 40) == 0x112233);
    if (getenv("UI_TEST_HUMAN_CLEAN")) {
        assert(pixel(surface, 34, 40) == 0x112233);
        assert(pixel(surface, 46, 26) == 0x112233);
    } else {
        assert(pixel(surface, 34, 40) == 0xffffff);
        assert(pixel(surface, 35, 40) == 0);
        assert(pixel(surface, 46, 26) == 0xffffff);
        assert(pixel(surface, 47, 27) == 0x122334);
        assert(pixel(surface, 94, 40) == 0xffffff);
    }
    SDL_DestroySurface(surface);
    step();
}

static Uint32 queue_inspection(void *data, SDL_TimerID id, Uint32 interval) {
    assert(SDL_RunOnMainThread(inspect_preview, NULL, false));
    return 0;
}

static void inspect_step(bool clean) {
    if (clean) assert(setenv("UI_TEST_HUMAN_CLEAN", "1", 1) == 0);
    else assert(unsetenv("UI_TEST_HUMAN_CLEAN") == 0);
    assert(SDL_AddTimer(40, queue_inspection, NULL));
}

static void check_unmarked(void) {
    SDL_Surface *surface = preview_pixels();
    assert(pixel(surface, 34, 40) == 0x112233);
    assert(pixel(surface, 46, 26) == 0x112233);
    SDL_DestroySurface(surface);
}

static Uint32 release_end(void *data, SDL_TimerID id, Uint32 interval) {
    atomic_store(&released, true);
    step();
    return 0;
}

static void schedule_end(void) {
    assert(SDL_AddTimer(150, release_end, NULL));
}

static bool consumed_step(void) {
    return !SDL_HasEvent(SDL_EVENT_KEY_UP);
}
static void prepare_input(void) {
    assert(setenv("SDL_VIDEO_DRIVER", "dummy", 1) == 0);
}

static void send_input(void) {
    SDL_Window **windows = SDL_GetWindows(NULL);
    assert(windows && windows[0]);
    SDL_WindowID id = SDL_GetWindowID(windows[0]);
    SDL_free(windows);
    SDL_Event event = {.type = SDL_EVENT_KEY_DOWN};
    event.key.windowID = id;
    event.key.key = SDLK_B;
    event.key.scancode = SDL_SCANCODE_B;
    event.key.mod = SDL_KMOD_CTRL;
    assert(SDL_PushEvent(&event));
    event = (SDL_Event){.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    event.button.windowID = id;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 135;
    event.button.y = 121;
    assert(SDL_PushEvent(&event));
    SDL_Event move = {.type = SDL_EVENT_MOUSE_MOTION};
    move.motion.windowID = id;
    move.motion.x = 147;
    move.motion.y = 121;
    assert(SDL_PushEvent(&move));
    event.button.x = 147;
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(SDL_PushEvent(&event));
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_RIGHT;
    assert(SDL_PushEvent(&event));
}

#endif
