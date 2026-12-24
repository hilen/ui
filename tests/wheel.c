#include "../native/events.c"
#include <X11/Xlib.h>
#include <X11/extensions/XI2.h>
#include <assert.h>

static Uint64 time_ns;

static void check_wheel(Events *events, float x, float y, float scale) {
    SDL_Event event = {0};
    event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.timestamp = time_ns;
    event.wheel.windowID = events->window;
    event.wheel.x = x;
    event.wheel.y = y;
    assert(observe(events, &event));
    assert(hl_events_next(events) == 12);
    assert(hl_events_motion(events, false) == x * scale);
    assert(hl_events_motion(events, true) == y * scale);
}

int main(void) {
    Events events = {.window = 1, .lock = SDL_CreateMutex()};
    assert(events.lock);
    check_wheel(&events, 0.25f, -1, 1);
    XEvent raw = {.type = ButtonPress};
    observe_x11(NULL, &raw);
    check_wheel(&events, 0, -1, 60);
    raw.xgeneric.type = GenericEvent;
    raw.xgeneric.evtype = XI_ButtonPress;
    observe_x11(NULL, &raw);
    check_wheel(&events, 1, 0, 60);
    raw.xgeneric.evtype = XI_Motion;
    observe_x11(NULL, &raw);
    check_wheel(&events, 0, 1, 1);
    check_wheel(&events, -0.5f, 0.125f, 1);
    events.wayland = true;
    check_wheel(&events, 0, 1, 60);
    check_wheel(&events, -2, 0, 60);
    check_wheel(&events, 0.125f, -0.5f, 10);
    time_ns += SDL_MS_TO_NS(16);
    check_wheel(&events, 0, -1, 10);
    time_ns += SDL_MS_TO_NS(200);
    check_wheel(&events, 0, -1, 60);
    SDL_DestroyMutex(events.lock);
}
