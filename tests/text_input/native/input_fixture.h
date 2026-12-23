#pragma once
#include <SDL3/SDL.h>
#include <assert.h>

static bool send_composition(void) {
    SDL_Window **windows = SDL_GetWindows(NULL);
    assert(windows && windows[0]);
    SDL_Window *window = windows[0];
    SDL_free(windows);
    SDL_WindowID id = SDL_GetWindowID(window);
    if (!SDL_TextInputActive(window)) return false;
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = id;
    event.key.key = SDLK_A;
    event.key.scancode = SDL_SCANCODE_A;
    if (!SDL_PushEvent(&event)) return false;
    SDL_zero(event);
    event.type = SDL_EVENT_TEXT_EDITING;
    event.edit.windowID = id;
    event.edit.text = "日本";
    event.edit.start = 1;
    event.edit.length = 1;
    if (!SDL_PushEvent(&event)) return false;
    SDL_zero(event);
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.windowID = id;
    event.text.text = "日本語";
    if (!SDL_PushEvent(&event)) return false;
    return true;
}
