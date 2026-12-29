#include "../native/events.c"
#include <assert.h>
#ifdef SDL_PLATFORM_LINUX
#include <X11/Xlib.h>
#include <X11/extensions/XI2.h>
#endif

static Uint64 time_ns;

static void check_wheel(Events* events, float x, float y, SDL_MouseWheelDirection direction, float scale) {
    SDL_Event event = {0};
    event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.timestamp = time_ns;
    event.wheel.windowID = events->window;
    event.wheel.x = x;
    event.wheel.y = y;
    event.wheel.direction = direction;
    assert(observe(events, &event));
    assert(hl_events_next(events) == 12);
    assert(hl_events_motion(events, false) == -x * scale);
    assert(hl_events_motion(events, true) == y * scale);
}

static int SDLCALL test_wheel(void* data) {
    (void)data;
    Events events = {.window = 1, .lock = SDL_CreateMutex()};
    assert(events.lock);
#ifdef SDL_PLATFORM_MACOS
    check_wheel(&events, 0.25f, -0.5f, SDL_MOUSEWHEEL_NORMAL, 10);
    check_wheel(&events, -0.25f, 0.5f, SDL_MOUSEWHEEL_FLIPPED, 10);
#elif defined(SDL_PLATFORM_LINUX)
    check_wheel(&events, 0.25f, -1, SDL_MOUSEWHEEL_NORMAL, 1);
    XEvent raw = {.type = ButtonPress};
    observe_x11(NULL, &raw);
    check_wheel(&events, 0, -1, SDL_MOUSEWHEEL_NORMAL, 60);
    raw.xgeneric.type = GenericEvent;
    raw.xgeneric.evtype = XI_ButtonPress;
    observe_x11(NULL, &raw);
    check_wheel(&events, 1, 0, SDL_MOUSEWHEEL_NORMAL, 60);
    raw.xgeneric.evtype = XI_Motion;
    observe_x11(NULL, &raw);
    check_wheel(&events, 0, 1, SDL_MOUSEWHEEL_NORMAL, 1);
    check_wheel(&events, -0.5f, 0.125f, SDL_MOUSEWHEEL_NORMAL, 1);
    events.wayland = true;
    check_wheel(&events, 0, 1, SDL_MOUSEWHEEL_NORMAL, 60);
    check_wheel(&events, -2, 0, SDL_MOUSEWHEEL_NORMAL, 60);
    check_wheel(&events, 0.125f, -0.5f, SDL_MOUSEWHEEL_NORMAL, 10);
    time_ns += SDL_MS_TO_NS(16);
    check_wheel(&events, 0, -1, SDL_MOUSEWHEEL_NORMAL, 10);
    time_ns += SDL_MS_TO_NS(200);
    check_wheel(&events, 0, -1, SDL_MOUSEWHEEL_NORMAL, 60);
#endif
    SDL_DestroyMutex(events.lock);
    return 0;
}

int main(void) {
#ifdef SDL_PLATFORM_MACOS
    SDL_Thread* thread = SDL_CreateThread(test_wheel, "wheel test", NULL);
    assert(thread);
    int status;
    SDL_WaitThread(thread, &status);
    return status;
#else
    return test_wheel(NULL);
#endif
}
