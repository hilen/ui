#include "hilen_ui.h"
#include "text_input/native/input_fixture.h"
#include <assert.h>
#include <string.h>

int main(void) {
    HlWindow screen = hl_window_open("Typing", 320, 100, false);
    assert(screen);
    HlEvents events = hl_events_new(screen);
    assert(events);
    assert(hl_events_edit(events, true, 10, 12, 16));
    while (hl_events_next(events) > 0) {}
    assert(send_composition());
    assert(hl_events_next(events) == 8);
    assert(!strcmp(hl_events_key(events, false), "a"));
    assert(hl_events_next(events) == 23);
    assert(!strcmp(hl_events_file(events), "日本"));
    assert(hl_events_coord(events, false) == 1 && hl_events_coord(events, true) == 1);
    assert(hl_events_next(events) == 22);
    assert(!strcmp(hl_events_file(events), "日本語"));
    assert(hl_events_next(events) == 0);
    assert(hl_events_edit(events, false, 0, 0, 0));
    assert(!send_composition());
    hl_events_drop(events);
    hl_window_drop(screen);
}
