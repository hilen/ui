#include "hilen_ui.h"
#include "keyboard.h"
#ifdef __linux__
#include <cairo.h>
#else
#include <CoreGraphics/CoreGraphics.h>
#endif
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static unsigned current, total;
static bool automatic;
static const char *test_name;
static SDL_Window *screen;
static SDL_Renderer *renderer;
static SDL_Texture *frame;
static char name[256];
static unsigned checks;
static bool closed;
static Uint64 last_frame;
static double frame_ms;

typedef struct PreviewProbe {
    int32_t x, y, color;
} PreviewProbe;

static PreviewProbe *probes;
static size_t count, capacity;
static SDL_FRect canvas_rect;

bool hl_preview_probe(int32_t x, int32_t y, int32_t color) {
    if (count == capacity) {
        size_t next = capacity ? capacity * 2 : 64;
        PreviewProbe *grown = SDL_realloc(probes, next * sizeof(*probes));
        if (!grown) {
            count = 0;
            return SDL_OutOfMemory();
        }
        probes = grown;
        capacity = next;
    }
    probes[count++] = (PreviewProbe){x, y, color};
    return true;
}

static bool probe_outline(float x, float y, float side, Uint8 value) {
    SDL_FRect box = {x, y, side, side};
    return SDL_SetRenderDrawColor(renderer, value, value, value, 255) && SDL_RenderRect(renderer, &box);
}

static bool draw_probes(void) {
    const char *clean = getenv("UI_TEST_HUMAN_CLEAN");
    if (clean && strcmp(clean, "1") == 0) return true;
    for (size_t i = 0; i < count; ++i) {
        float x = probes[i].x, y = probes[i].y;
        Uint32 color = probes[i].color;
        SDL_FRect swatch = {x + 6, y - 14, 8, 8};
        if (!probe_outline(x - 6, y - 6, 12, 255) || !probe_outline(x - 5, y - 5, 10, 0) ||
            !SDL_SetRenderDrawColor(renderer, color >> 16, color >> 8, color, 255) ||
            !SDL_RenderFillRect(renderer, &swatch) || !probe_outline(swatch.x, swatch.y, 8, 255)) return false;
    }
    return true;
}

static bool draw(float x, float y, bool show_probes) {
    if (!SDL_SetRenderDrawColor(renderer, 0x59, 0x7c, 0x95, 255) || !SDL_RenderClear(renderer) ||
        !SDL_RenderTexture(renderer, frame, NULL, &canvas_rect)) return false;
    if (show_probes && !draw_probes()) return false;
    if (x >= 0 && y >= 0) {
        SDL_FRect marker = {x - 2, y - 2, 5, 5};
        if (!SDL_SetRenderDrawColor(renderer, 255, 40, 20, 255) || !SDL_RenderFillRect(renderer, &marker)) return false;
    }
    return SDL_RenderPresent(renderer);
}

static bool size_window(int w, int h) {
    float density = SDL_GetWindowPixelDensity(screen);
    if (density <= 0) return false;
    int width = (int)ceilf(w / density), height = (int)ceilf(h / density);
    int current_w, current_h;
    if (!SDL_GetWindowSize(screen, &current_w, &current_h)) return false;
    if (width == current_w && height == current_h) return true;
    return SDL_SetWindowSize(screen, width, height) && SDL_SyncWindow(screen);
}

static bool wait_for_step(const char *label, float x, float y, bool pause) {
    char title[384];
    if (total) {
        snprintf(title, sizeof(title), "%u / %u   %s   %s%s", current, total, test_name, label,
                 !automatic && pause ? ", ctrl to continue" : "");
    } else {
        snprintf(title, sizeof(title), "%s%s%s%s | %.2fms", name, strcmp(label, "OK") == 0 ? ": " : " ",
                 label, pause ? ", ctrl to continue" : "", frame_ms);
    }
    if (!SDL_SetWindowTitle(screen, title) || !draw(x, y, pause)) return false;
    unsigned held = 0;
    Uint64 start = SDL_GetTicks();
    const char *delay = getenv("UI_TEST_HUMAN_DELAY");
    unsigned duration = automatic ? (pause ? 650 : 55) : (delay ? strtoul(delay, NULL, 10) : 50);
    while ((pause && !automatic) || SDL_GetTicks() - start < duration) {
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, 16)) continue;
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            closed = true;
            return SDL_SetError("test preview closed");
        }
        if ((event.type == SDL_EVENT_WINDOW_EXPOSED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) &&
            !draw(x, y, pause)) return false;
        if (!automatic && pause && hl_control_released(&held, &event)) break;
    }
    last_frame = SDL_GetTicksNS();
    return draw(-1, -1, false);
}

static void finish(void) {
    if (!total && !closed && frame && !wait_for_step("OK", -1, -1, true) && !closed)
        fprintf(stderr, "%s\n", SDL_GetError());
    SDL_DestroyTexture(frame);
    SDL_free(probes);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(screen);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void hl_suite_begin(unsigned index, unsigned count, const char *test) {
    current = index;
    total = count;
    test_name = test;
    const char *manual = getenv("UI_TEST_HUMAN");
    automatic = !manual || strcmp(manual, "1") != 0;
    checks = 0;
    SDL_DestroyTexture(frame);
    frame = NULL;
}

bool hl_suite_end(bool passed) {
    if (closed) return false;
    if (frame && (!passed || checks == 0))
        return wait_for_step(passed ? "passed" : "failed", -1, -1, true);
    return true;
}

const char *hl_preview_error(void) {
    return SDL_GetError();
}

static bool present(HlCanvas canvas, const char *test, int32_t w, int32_t h, float x, float y, bool pause) {
    int pw = hl_canvas_extent(canvas, false), ph = hl_canvas_extent(canvas, true);
    if (!screen) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return false;
        if (!SDL_CreateWindowAndRenderer(test, w, h, SDL_WINDOW_HIGH_PIXEL_DENSITY, &screen, &renderer)) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return false;
        }
        atexit(finish);
    }
    Uint64 now = SDL_GetTicksNS();
    if (last_frame) frame_ms = (now - last_frame) / 1000000.0;
    last_frame = now;
    SDL_strlcpy(name, test, sizeof(name));
    name[0] = (char)toupper((unsigned char)name[0]);
    for (char *p = name; *p; ++p) {
        if (*p == '_') *p = ' ';
    }
    if (!size_window(SDL_max(w, pw), SDL_max(h, ph))) return false;
    canvas_rect = (SDL_FRect){0, 0, pw, ph};
    SDL_DestroyTexture(frame);
    frame = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_BGRA32, SDL_TEXTUREACCESS_STATIC, pw, ph);
#ifdef __linux__
    cairo_surface_t *image = cairo_get_target(canvas);
    cairo_surface_flush(image);
    if (!frame || !SDL_UpdateTexture(frame, NULL, cairo_image_surface_get_data(image), cairo_image_surface_get_stride(image))) return false;
#else
    if (!frame || !SDL_UpdateTexture(frame, NULL, CGBitmapContextGetData(canvas), CGBitmapContextGetBytesPerRow(canvas))) return false;
#endif
    if (pause) {
        char label[48];
        snprintf(label, sizeof(label), "check %u", ++checks);
        return wait_for_step(label, -1, -1, true);
    }
    if (x >= 0 && y >= 0) return wait_for_step("tap", x, y, false);
    if (total) {
        char title[384];
        snprintf(title, sizeof(title), "%u / %u   %s", current, total, test_name);
        if (!SDL_SetWindowTitle(screen, title)) return false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                closed = true;
                return SDL_SetError("test preview closed");
            }
        }
    }
    return draw(-1, -1, false);
}

bool hl_preview(HlCanvas canvas, const char *test, int32_t w, int32_t h, float x, float y, bool pause) {
    bool ok = present(canvas, test, w, h, x, y, pause);
    count = 0;
    return ok;
}
