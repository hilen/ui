#include "hilen_ui.h"
#include <SDL3/SDL.h>
#include <stdlib.h>

// The window poll also consumes the native mouse and key events.
typedef struct Input {
    int kind;
    float x, y, dx, dy;
    SDL_Keymod held;
    SDL_Keycode key;
    SDL_Scancode code;
    char *file;
    struct Input *next;
} Input;

typedef struct Events {
    SDL_WindowID window;
    SDL_Cursor *cursor;
    int32_t current_icon;
    bool captured, hidden;
    SDL_Mutex *lock;
    Input *first, *last;
    Input current;
    bool failed;
} Events;

static bool SDLCALL observe(void *data, SDL_Event *event) {
    Events *events = data;
    Input input = {0};
    switch (event->type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event->button.windowID != events->window) return true;
            if (event->type == SDL_EVENT_MOUSE_BUTTON_UP && event->button.button != SDL_BUTTON_LEFT) return true;
            switch (event->button.button) {
                case SDL_BUTTON_LEFT: input.kind = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 2; break;
                case SDL_BUTTON_RIGHT: input.kind = 4; break;
                case SDL_BUTTON_MIDDLE: input.kind = 5; break;
                case SDL_BUTTON_X1: input.kind = 6; break;
                case SDL_BUTTON_X2: input.kind = 7; break;
                default: return true;
            }
            input.x = event->button.x;
            input.y = event->button.y;
            break;
        case SDL_EVENT_PINCH_UPDATE:
            if (event->pinch.windowID != events->window) return true;
            input.kind = 13;
            input.dx = event->pinch.scale;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (event->wheel.windowID != events->window) return true;
            input.kind = 12;
            input.x = event->wheel.mouse_x;
            input.y = event->wheel.mouse_y;
            input.dx = event->wheel.x;
            input.dy = event->wheel.y;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (event->motion.windowID != events->window) return true;
            input.kind = 3;
            input.x = event->motion.x;
            input.y = event->motion.y;
            input.dx = event->motion.xrel;
            input.dy = event->motion.yrel;
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (event->key.windowID != events->window) return true;
            input.kind = event->type == SDL_EVENT_KEY_DOWN ? 8 : 9;
            input.key = event->key.key;
            input.held = event->key.mod;
            input.code = event->key.scancode;
            break;
        case SDL_EVENT_DROP_FILE:
            if (event->drop.windowID != events->window || !event->drop.data) return true;
            input.kind = 14;
            input.file = SDL_strdup(event->drop.data);
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_HIDDEN:
        case SDL_EVENT_WINDOW_SHOWN:
            if (event->window.windowID != events->window) return true;
            input.kind = event->type == SDL_EVENT_WINDOW_FOCUS_GAINED ? 15 :
                event->type == SDL_EVENT_WINDOW_HIDDEN ? 16 : 17;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            if (event->window.windowID != events->window) return true;
            input.kind = event->type == SDL_EVENT_WINDOW_FOCUS_LOST ? 10 : 11;
            break;
        default: return true;
    }
    SDL_LockMutex(events->lock);
    Input *node = malloc(sizeof(*node));
    if (node && (input.kind != 14 || input.file)) {
        *node = input;
        if (events->last) events->last->next = node;
        else events->first = node;
        events->last = node;
    } else {
        SDL_free(input.file);
        free(node);
        events->failed = true;
    }
    SDL_UnlockMutex(events->lock);
    return true;
}

HlEvents hl_events_new(HlWindow window) {
    SDL_Window **windows = SDL_GetWindows(NULL);
    if (!windows) return NULL;
    SDL_WindowID id = 0;
    for (int i = 0; windows[i]; i++) {
        if (SDL_GetPointerProperty(SDL_GetWindowProperties(windows[i]), "hilen.window", NULL) == window)
            id = SDL_GetWindowID(windows[i]);
    }
    SDL_free(windows);
    if (!id) return NULL;
    Events *events = calloc(1, sizeof(*events));
    if (!events) return NULL;
    events->window = id;
    events->lock = SDL_CreateMutex();
    if (!events->lock || !SDL_AddEventWatch(observe, events)) {
        SDL_DestroyMutex(events->lock);
        free(events);
        return NULL;
    }
    return events;
}

void hl_events_drop(HlEvents handle) {
    Events *events = handle;
    SDL_RemoveEventWatch(observe, events);
    SDL_free(events->current.file);
    if (events->hidden) SDL_ShowCursor();
    if (events->cursor) SDL_DestroyCursor(events->cursor);
    while (events->first) {
        Input *node = events->first;
        events->first = node->next;
        SDL_free(node->file);
        free(node);
    }
    SDL_DestroyMutex(events->lock);
    free(events);
}

int32_t hl_events_next(HlEvents handle) {
    Events *events = handle;
    SDL_LockMutex(events->lock);
    Input *node = events->first;
    if (node) {
        SDL_free(events->current.file);
        events->current = *node;
        events->first = node->next;
        if (!events->first) events->last = NULL;
        free(node);
    }
    bool failed = events->failed;
    SDL_UnlockMutex(events->lock);
    return failed ? -1 : node ? events->current.kind : 0;
}

float hl_events_coord(HlEvents events, bool y) {
    Input *input = &((Events *)events)->current;
    return y ? input->y : input->x;
}

bool hl_events_modifier(HlEvents handle, int32_t key) {
    SDL_Keymod held = ((Events *)handle)->current.held;
    switch (key) {
        case 0: return held & SDL_KMOD_CTRL;
        case 1: return held & SDL_KMOD_GUI;
        case 2: return held & SDL_KMOD_ALT;
        default: return held & SDL_KMOD_SHIFT;
    }
}

const char *hl_events_key(HlEvents handle, bool physical) {
    Input *input = &((Events *)handle)->current;
    SDL_Keycode code = physical ? SDL_GetKeyFromScancode(input->code, SDL_KMOD_NONE, false) : input->key;
    if (physical) {
        if (input->code >= SDL_SCANCODE_1 && input->code <= SDL_SCANCODE_9) {
            code = '1' + input->code - SDL_SCANCODE_1;
        } else if (input->code == SDL_SCANCODE_0) {
            code = '0';
        } else if (code > 126 && input->code >= SDL_SCANCODE_A && input->code <= SDL_SCANCODE_Z) {
            code = 'a' + input->code - SDL_SCANCODE_A;
        }
    }
    switch (code) {
        case SDLK_LEFT: return "ArrowLeft";
        case SDLK_RIGHT: return "ArrowRight";
        case SDLK_DOWN: return "ArrowDown";
        case SDLK_UP: return "ArrowUp";
        case SDLK_RETURN: case SDLK_KP_ENTER: return "Enter";
        case SDLK_LCTRL: case SDLK_RCTRL: return "Control";
        case SDLK_LGUI: case SDLK_RGUI: return "Meta";
        case SDLK_LALT: case SDLK_RALT: return "Alt";
        case SDLK_SPACE: return " ";
        default: break;
    }
    if (code >= 'a' && code <= 'z' && (input->held & SDL_KMOD_SHIFT)) code -= 'a' - 'A';
    if (code >= 32 && code < 127) {
        static _Thread_local char key[2];
        key[0] = (char)code;
        return key;
    }
    return SDL_GetKeyName(code);
}

bool hl_events_cursor(HlEvents handle, int32_t icon) {
    Events *events = handle;
    if (events->current_icon == icon) return true;
    SDL_SystemCursor which;
    switch (icon) {
        case 1: which = SDL_SYSTEM_CURSOR_POINTER; break;
        case 2: which = SDL_SYSTEM_CURSOR_EW_RESIZE; break;
        case 3: which = SDL_SYSTEM_CURSOR_TEXT; break;
        case 4: which = SDL_SYSTEM_CURSOR_NS_RESIZE; break;
        default: which = SDL_SYSTEM_CURSOR_DEFAULT; break;
    }
    SDL_Cursor *cursor = icon ? SDL_CreateSystemCursor(which) : SDL_GetDefaultCursor();
    if (!cursor || !SDL_SetCursor(cursor)) {
        if (icon && cursor) SDL_DestroyCursor(cursor);
        return false;
    }
    if (events->cursor) SDL_DestroyCursor(events->cursor);
    events->cursor = icon ? cursor : NULL;
    events->current_icon = icon;
    return true;
}

float hl_events_motion(HlEvents events, bool y) {
    Input *input = &((Events *)events)->current;
    return y ? input->dy : input->dx;
}

bool hl_events_mouse(HlEvents handle, bool captured, bool hidden) {
    Events *events = handle;
    if (captured != events->captured) {
        SDL_Window *window = SDL_GetWindowFromID(events->window);
        if (!window || !SDL_SetWindowRelativeMouseMode(window, captured)) return false;
        events->captured = captured;
    }
    if (events->hidden != hidden) {
        if (!(hidden ? SDL_HideCursor() : SDL_ShowCursor())) return false;
        events->hidden = hidden;
    }
    return true;
}

const char *hl_events_file(HlEvents handle) {
    return ((Events *)handle)->current.file;
}

const char *hl_events_pick(HlEvents handle) { return ""; }

bool hl_events_copy(HlEvents handle, const uint8_t *data, size_t count, bool image) {
    return false;
}

const char *hl_events_problem(void) {
    return "browser file and clipboard services are unavailable on this platform";
}
