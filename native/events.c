#include "hilen_ui.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#ifdef SDL_PLATFORM_IOS
#include <dispatch/dispatch.h>
#include <pthread.h>
#endif

#if defined(SDL_PLATFORM_LINUX)
// SDL dispatches the wheel synchronously. XInput motion can have whole deltas too.
static _Thread_local bool wheel_button;

static bool SDLCALL observe_x11(void* data, XEvent* event) {
    // XGenericEvent prefix. The SDL package does not require Xlib headers.
    struct {
        int type;
        unsigned long serial;
        int sent;
        void* display;
        int extension, subtype;
    } raw;
    SDL_memcpy(&raw, event, sizeof(raw));
    enum { button_press = 4, generic_event = 35, xi_button_press = 4 };
    wheel_button = raw.type == button_press ||
                   (raw.type == generic_event && raw.subtype == xi_button_press);
    return true;
}
#elif defined(SDL_PLATFORM_MACOS)
#include "macos_scroll.h"
#include <objc/message.h>
#include <objc/runtime.h>

char* hl_macos_take_link(void);

static bool cocoa_wheel_button(void) {
    id (*get)(id, SEL) = (void*)objc_msgSend;
    unsigned long (*type)(id, SEL) = (void*)objc_msgSend;
    BOOL (*precise)(id, SEL) = (void*)objc_msgSend;
    id app = get((id)objc_getClass("NSApplication"), sel_registerName("sharedApplication"));
    id event = get(app, sel_registerName("currentEvent"));
    enum { scroll_wheel = 22 };
    return type(event, sel_registerName("type")) == scroll_wheel &&
           !precise(event, sel_registerName("hasPreciseScrollingDeltas"));
}
#endif

// The window poll also consumes the native mouse and key events.
typedef struct Input {
    int kind;
    float x, y, dx, dy;
    double timestamp;
    SDL_Keymod held;
    SDL_Keycode key;
    SDL_Scancode code;
    char* file;
    struct Input* next;
} Input;

typedef struct Events {
    SDL_WindowID window;
    HlWindow owner;
    bool editing;
    SDL_Rect caret;
    SDL_Cursor* cursor;
    int32_t current_icon;
    bool captured, hidden;
    SDL_Mutex* lock;
    Input *first, *last;
    Input current;
    bool failed;
#ifdef SDL_PLATFORM_MACOS
    void* scroll_monitor;
#endif
#ifdef SDL_PLATFORM_LINUX
    bool wayland;
    Uint64 continuous_until;
#endif
#ifdef SDL_PLATFORM_IOS
    bool suspended;
    SDL_AtomicInt measure;
    int left, top;
#endif
} Events;

static float wheel_scale(Events* events, const SDL_MouseWheelEvent* wheel) {
#if defined(SDL_PLATFORM_LINUX)
    if (!events->wayland) return wheel_button ? 60 : 1;
    // SDL divides Wayland finger motion by ten and drops the axis source.
    // Keep whole deltas inside a continuous gesture at the same scale.
    if (wheel->x != SDL_truncf(wheel->x) || wheel->y != SDL_truncf(wheel->y) ||
        wheel->timestamp < events->continuous_until) {
        events->continuous_until = wheel->timestamp + SDL_MS_TO_NS(150);
        return 10;
    }
    return 60;
#elif defined(SDL_PLATFORM_MACOS)
    return SDL_IsMainThread() && cocoa_wheel_button() ? 60 : 10;
#elif defined(SDL_PLATFORM_WINDOWS)
    return 60;
#else
    return 1;
#endif
}

static void enqueue_input(Events* events, Input input) {
    Input* node = malloc(sizeof(*node));
    bool needs_text = input.kind == 14 || (input.kind >= 22 && input.kind <= 27);
    if (node && (!needs_text || input.file)) {
        *node = input;
        if (events->last) events->last->next = node;
        else events->first = node;
        events->last = node;
    } else {
        SDL_free(input.file);
        free(node);
        events->failed = true;
    }
}

#ifdef SDL_PLATFORM_MACOS
static void observe_trackpad(void* data, HlTrackpadPhase phase, float x, float y, float dx, float dy, double time) {
    Events* events = data;
    SDL_LockMutex(events->lock);
    enqueue_input(events, (Input){.kind = phase, .x = x, .y = y, .dx = dx, .dy = dy, .timestamp = time});
    SDL_UnlockMutex(events->lock);
    hl_ui_wake();
}
#endif

static bool SDLCALL observe(void* data, SDL_Event* event) {
    Events* events = data;
    Input input = {0};
    switch (event->type) {
#ifdef SDL_PLATFORM_IOS
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            if (event->tfinger.windowID != events->window || event->tfinger.touchID == SDL_MOUSE_TOUCHID) return true;
            input.kind = event->type == SDL_EVENT_FINGER_DOWN ? 24 :
                event->type == SDL_EVENT_FINGER_MOTION ? 25 : event->type == SDL_EVENT_FINGER_UP ? 26 : 27;
            input.x = event->tfinger.x;
            input.y = event->tfinger.y;
            if (SDL_asprintf(&input.file, "%llu", (unsigned long long)event->tfinger.fingerID) < 0) input.file = NULL;
            break;
        case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (event->window.windowID != events->window) return true;
            SDL_SetAtomicInt(&events->measure, 1);
            return true;
#endif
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
        case SDL_EVENT_MOUSE_WHEEL: {
            if (event->wheel.windowID != events->window) return true;
            input.kind = 12;
            input.x = event->wheel.mouse_x;
            input.y = event->wheel.mouse_y;
            break;
        }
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
        case SDL_EVENT_TEXT_INPUT:
            if (event->text.windowID != events->window || !event->text.text) return true;
            input.kind = 22;
            input.file = SDL_strdup(event->text.text);
            break;
        case SDL_EVENT_TEXT_EDITING:
            if (event->edit.windowID != events->window) return true;
            input.kind = 23;
            input.file = SDL_strdup(event->edit.text ? event->edit.text : "");
            input.x = event->edit.start;
            input.y = event->edit.length;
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
    if (input.kind == 12) {
        float scale = wheel_scale(events, &event->wheel);
        // A rightward SDL wheel event moves the content left.
        input.dx = -event->wheel.x * scale;
        input.dy = event->wheel.y * scale;
    }
    enqueue_input(events, input);
    SDL_UnlockMutex(events->lock);
    return true;
}

HlEvents hl_events_new(HlWindow window) {
#ifdef SDL_PLATFORM_IOS
    if (!pthread_main_np()) {
        __block HlEvents result;
        dispatch_sync(dispatch_get_main_queue(), ^{ result = hl_events_new(window); });
        return result;
    }
#endif
    SDL_Window** windows = SDL_GetWindows(NULL);
    if (!windows) return NULL;
    SDL_WindowID id = 0;
    for (int i = 0; windows[i]; i++) {
        if (SDL_GetPointerProperty(SDL_GetWindowProperties(windows[i]), "hilen.window", NULL) == window)
            id = SDL_GetWindowID(windows[i]);
    }
    SDL_free(windows);
    if (!id) return NULL;
    Events* events = calloc(1, sizeof(*events));
    if (!events) return NULL;
    events->window = id;
    events->owner = window;
#ifdef SDL_PLATFORM_LINUX
    events->wayland = SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
#endif
#ifdef SDL_PLATFORM_IOS
    SDL_SetAtomicInt(&events->measure, 1);
#endif
    hl_window_retain(window);
    events->lock = SDL_CreateMutex();
    if (!events->lock || !SDL_AddEventWatch(observe, events)) {
        SDL_DestroyMutex(events->lock);
        hl_window_drop(window);
        free(events);
        return NULL;
    }
#if defined(SDL_PLATFORM_LINUX)
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0)
        SDL_SetX11EventHook(observe_x11, NULL);
#elif defined(SDL_PLATFORM_MACOS)
    SDL_Window* native = SDL_GetWindowFromID(id);
    void* cocoa = SDL_GetPointerProperty(SDL_GetWindowProperties(native), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    events->scroll_monitor = hl_macos_scroll_watch(cocoa, observe_trackpad, events);
#endif
    return events;
}

bool hl_events_edit(HlEvents handle, bool enabled, int32_t x, int32_t y, int32_t height) {
    Events* events = handle;
#ifndef SDL_PLATFORM_IOS
    SDL_Window* window = SDL_GetWindowFromID(events->window);
    if (!window) return !enabled;
#endif
    if (events->editing != enabled) {
#ifdef SDL_PLATFORM_IOS
        if (!hl_window_text_input(events->owner, enabled)) return false;
#else
        if (!(enabled ? SDL_StartTextInput(window) : SDL_StopTextInput(window))) return false;
#endif
        events->editing = enabled;
        events->caret.h = 0;
    }
    SDL_Rect area = {x, y, 1, height > 0 ? height : 1};
    if (!enabled || SDL_RectsEqual(&area, &events->caret)) return true;
#ifdef SDL_PLATFORM_IOS
    if (!hl_window_text_input_area(events->owner, area.x + events->left, area.y + events->top, area.w, area.h, 0)) return false;
#else
    if (!SDL_SetTextInputArea(window, &area, 0)) return false;
#endif
    events->caret = area;
    return true;
}

void hl_events_drop(HlEvents handle) {
    Events* events = handle;
#ifdef SDL_PLATFORM_MACOS
    hl_macos_scroll_unwatch(events->scroll_monitor);
#endif
    SDL_RemoveEventWatch(observe, events);
    if (events->editing) hl_events_edit(handle, false, 0, 0, 0);
    hl_window_drop(events->owner);
    SDL_free(events->current.file);
    if (events->hidden) SDL_ShowCursor();
    if (events->cursor) SDL_DestroyCursor(events->cursor);
    while (events->first) {
        Input* node = events->first;
        events->first = node->next;
        SDL_free(node->file);
        free(node);
    }
    SDL_DestroyMutex(events->lock);
    free(events);
}

int32_t hl_events_next(HlEvents handle) {
    Events* events = handle;
#ifdef SDL_PLATFORM_IOS
    bool suspended = hl_window_suspended(events->owner);
    if (suspended != events->suspended) {
        events->suspended = suspended;
        SDL_SetAtomicInt(&events->measure, 1);
        return suspended ? 28 : 29;
    }
    if (!suspended && SDL_SetAtomicInt(&events->measure, 0)) {
        SDL_free(events->current.file);
        events->current = (Input){.kind = 30};
        events->left = hl_window_safe_inset(events->owner, 0);
        events->top = hl_window_safe_inset(events->owner, 1);
        events->current.x = events->left;
        events->current.y = events->top;
        events->current.dx = hl_window_safe_inset(events->owner, 2);
        events->current.dy = hl_window_safe_inset(events->owner, 3);
        events->caret.h = 0;
        return 30;
    }
#endif
    SDL_LockMutex(events->lock);
    Input* node = events->first;
    if (node) {
        SDL_free(events->current.file);
        events->current = *node;
        events->first = node->next;
        if (!events->first) events->last = NULL;
        free(node);
    }
    bool failed = events->failed;
    SDL_UnlockMutex(events->lock);
#ifdef SDL_PLATFORM_MACOS
    if (!failed && !node) {
        char* url = hl_macos_take_link();
        if (url) {
            char* text = SDL_strdup(url);
            free(url);
            if (!text) return -1;
            SDL_free(events->current.file);
            events->current = (Input){.kind = 31, .file = text};
            return 31;
        }
    }
#endif
    return failed ? -1 : node ? events->current.kind : 0;
}

float hl_events_coord(HlEvents events, bool y) {
    Input* input = &((Events*)events)->current;
    return y ? input->y : input->x;
}

#if defined(__APPLE__)
double hl_events_scroll_time(HlEvents handle) {
    Events* events = handle;
    return events->current.timestamp;
}
#endif

bool hl_events_modifier(HlEvents handle, int32_t key) {
    SDL_Keymod held = ((Events*)handle)->current.held;
    switch (key) {
        case 0: return held & SDL_KMOD_CTRL;
        case 1: return held & SDL_KMOD_GUI;
        case 2: return held & SDL_KMOD_ALT;
        default: return held & SDL_KMOD_SHIFT;
    }
}

const char* hl_events_key(HlEvents handle, bool physical) {
    Input* input = &((Events*)handle)->current;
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

bool hl_events_set_title(HlEvents handle, const char* title) {
    Events* events = handle;
    SDL_Window* window = SDL_GetWindowFromID(events->window);
    return window && SDL_SetWindowTitle(window, title);
}

const char* hl_events_title(HlEvents handle) {
    Events* events = handle;
    SDL_Window* window = SDL_GetWindowFromID(events->window);
    return window ? SDL_GetWindowTitle(window) : "";
}

bool hl_events_cursor(HlEvents handle, int32_t icon) {
#ifdef SDL_PLATFORM_IOS
    return true;
#endif
    Events* events = handle;
    if (events->current_icon == icon) return true;
    SDL_SystemCursor which;
    switch (icon) {
        case 1: which = SDL_SYSTEM_CURSOR_POINTER; break;
        case 2: which = SDL_SYSTEM_CURSOR_EW_RESIZE; break;
        case 3: which = SDL_SYSTEM_CURSOR_TEXT; break;
        case 4: which = SDL_SYSTEM_CURSOR_NS_RESIZE; break;
        default: which = SDL_SYSTEM_CURSOR_DEFAULT; break;
    }
    SDL_Cursor* cursor = icon ? SDL_CreateSystemCursor(which) : SDL_GetDefaultCursor();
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
    Input* input = &((Events*)events)->current;
    return y ? input->dy : input->dx;
}

bool hl_events_mouse(HlEvents handle, bool captured, bool hidden) {
    Events* events = handle;
    if (captured != events->captured) {
        SDL_Window* window = SDL_GetWindowFromID(events->window);
        if (!window || !SDL_SetWindowRelativeMouseMode(window, captured)) return false;
        events->captured = captured;
    }
    if (events->hidden != hidden) {
        if (!(hidden ? SDL_HideCursor() : SDL_ShowCursor())) return false;
        events->hidden = hidden;
    }
    return true;
}

const char* hl_events_file(HlEvents handle) {
    return ((Events*)handle)->current.file;
}

const char* hl_events_pick(HlEvents handle) { return ""; }
bool hl_events_icon(HlEvents handle, const uint8_t* png, size_t count) {
    SDL_Window* window = SDL_GetWindowFromID(((Events*)handle)->window);
    if (!window || !png || !count) return false;
    SDL_IOStream* input = SDL_IOFromConstMem(png, count);
    if (!input) return false;
    SDL_Surface* surface = SDL_LoadPNG_IO(input, true);
    if (!surface) return false;
    bool ok = SDL_SetWindowIcon(window, surface);
    SDL_DestroySurface(surface);
    return ok;
}

bool hl_events_copy(HlEvents handle, const uint8_t* data, size_t count, bool image) {
    return false;
}

const char* hl_events_problem(void) {
    return "browser file and clipboard services are unavailable on this platform";
}

int64_t hl_ui_thread(void) {
    return (int64_t)SDL_GetCurrentThreadID();
}

void hl_ui_wake(void) {
    SDL_Event event = { .type = SDL_EVENT_USER };
    SDL_PushEvent(&event);
}

bool hl_ui_system_dark(void) {
    return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
}

bool hl_ui_wait_input(int32_t milliseconds) {
    return SDL_WaitEventTimeout(NULL, milliseconds);
}

#include <stdatomic.h>

struct HlFolderDialog {
    atomic_int refs;
    atomic_bool ready;
    char* path;
};

void hl_ui_folder_release(HlFolderDialog* dialog) {
    if (atomic_fetch_sub(&dialog->refs, 1) == 1) {
        SDL_free(dialog->path);
        free(dialog);
    }
}

static void SDLCALL folder_result(void* data, const char* const* files, int filter) {
    HlFolderDialog* dialog = data;
    if (files && files[0]) {
        dialog->path = SDL_strdup(files[0]);
    }
    atomic_store(&dialog->ready, true);
    hl_ui_folder_release(dialog);
}

HlFolderDialog* hl_ui_folder_open(const char* title, const char* location) {
    HlFolderDialog* dialog = calloc(1, sizeof(*dialog));
    if (!dialog) return NULL;
    atomic_store(&dialog->refs, 2);
    atomic_store(&dialog->ready, false);
    SDL_PropertiesID props = SDL_CreateProperties();
    if (!props) {
        free(dialog);
        return NULL;
    }
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title);
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, location);
    SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFOLDER, folder_result, dialog, props);
    SDL_DestroyProperties(props);
    return dialog;
}

bool hl_ui_folder_ready(HlFolderDialog* dialog) {
    return atomic_load(&dialog->ready);
}

const char* hl_ui_folder_path(HlFolderDialog* dialog) {
    return dialog->path ? dialog->path : "";
}

const char* hl_ui_open_url(const char* url) {
    return SDL_OpenURL(url) ? "" : SDL_GetError();
}

#ifndef SDL_PLATFORM_IOS
const char* hl_ui_open_sign_in_page(const char* url) { return hl_ui_open_url(url); }
bool hl_ui_sign_in_page_dismissed(void) { return false; }
void hl_ui_close_sign_in_page(void) {}
#endif

bool hl_events_cover(HlEvents handle, int32_t x, int32_t y, int32_t width, int32_t height) {
    Events* events = handle;
    SDL_Window* window = SDL_GetWindowFromID(events->window);
    if (!window || width <= 0 || height <= 0) return false;
    if (!SDL_SetWindowBordered(window, false) || !SDL_SetWindowResizable(window, false) ||
        !SDL_SetWindowSize(window, width, height) || !SDL_SetWindowPosition(window, x, y) ||
        !SDL_SetWindowAlwaysOnTop(window, true)) return false;
#ifdef SDL_PLATFORM_MACOS
    id native = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    if (native) {
        void (*set_level)(id, SEL, long) = (void*)objc_msgSend;
        set_level(native, sel_registerName("setLevel:"), 1000);
    }
#endif
    return SDL_ShowWindow(window);
}
