#include "hilen_ui.h"
#include "keyboard.h"
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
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

static bool draw(double x, double y) {
    if (!SDL_RenderTexture(renderer, frame, NULL, NULL)) return false;
    if (x >= 0 && y >= 0) {
        int w, h, pw, ph;
        if (!SDL_GetWindowSize(screen, &w, &h) || !SDL_GetRenderOutputSize(renderer, &pw, &ph)) return false;
        float px = x * pw / w, py = y * ph / h;
        SDL_FRect marker = {px - 10, py - 10, 20, 20};
        if (!SDL_SetRenderDrawColor(renderer, 255, 40, 20, 255) || !SDL_RenderRect(renderer, &marker)) return false;
    }
    return SDL_RenderPresent(renderer);
}

static bool wait_for_step(const char *label, double x, double y, bool pause) {
    char title[384];
    if (automatic) {
        snprintf(title, sizeof(title), "%u / %u   %s   %s", current, total, test_name, label);
    } else {
        snprintf(title, sizeof(title), "%s - %s%s", name, label, pause ? " - press Ctrl" : "");
    }
    if (!SDL_SetWindowTitle(screen, title) || !draw(x, y)) return false;
    unsigned held = 0;
    Uint64 start = SDL_GetTicks();
    unsigned duration = automatic ? (pause ? 650 : 55) : 180;
    while ((pause && !automatic) || SDL_GetTicks() - start < duration) {
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, 16)) continue;
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            closed = true;
            return SDL_SetError("test preview closed");
        }
        if (event.type == SDL_EVENT_WINDOW_EXPOSED && !draw(x, y)) return false;
        if (!automatic && pause && hl_control_released(&held, &event)) return true;
    }
    return draw(-1, -1);
}

static void finish(void) {
    if (!automatic && !closed && frame && !wait_for_step("end", -1, -1, true) && !closed)
        fprintf(stderr, "%s\n", SDL_GetError());
    SDL_DestroyTexture(frame);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(screen);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void hl_suite_begin(unsigned index, unsigned count, const char *test) {
    current = index;
    total = count;
    test_name = test;
    automatic = true;
    checks = 0;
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

bool hl_preview(HlCanvas canvas, const char *test, int32_t w, int32_t h, double x, double y, bool pause) {
    int pw = CGBitmapContextGetWidth(canvas), ph = CGBitmapContextGetHeight(canvas);
    if (!screen) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return false;
        if (!SDL_CreateWindowAndRenderer(test, w, h, SDL_WINDOW_HIGH_PIXEL_DENSITY, &screen, &renderer)) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return false;
        }
        atexit(finish);
    }
    SDL_strlcpy(name, test, sizeof(name));
    int old_w, old_h;
    if (!SDL_GetWindowSize(screen, &old_w, &old_h)) return false;
    if ((old_w != w || old_h != h) && !SDL_SetWindowSize(screen, w, h)) return false;
    SDL_DestroyTexture(frame);
    frame = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_BGRA32, SDL_TEXTUREACCESS_STATIC, pw, ph);
    if (!frame || !SDL_UpdateTexture(frame, NULL, CGBitmapContextGetData(canvas), CGBitmapContextGetBytesPerRow(canvas))) return false;
    if (pause) {
        char label[48];
        snprintf(label, sizeof(label), "check %u", ++checks);
        return wait_for_step(label, x, y, true);
    }
    if (x >= 0 && y >= 0) return wait_for_step("tap", x, y, false);
    if (automatic) {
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
    return draw(-1, -1);
}
