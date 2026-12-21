#include "typeset.h"
#include <stdio.h>
#include <stdlib.h>

HlCamera hl_camera_open(void) { return NULL; }
HlImage hl_camera_next(HlCamera handle) { return NULL; }
void hl_camera_drop(HlCamera handle) {}
const char *hl_camera_error(void) { return "camera capture requires a browser"; }

int32_t hl_color_difference(int32_t a, int32_t b) {
    return abs((a >> 16) - (b >> 16)) + abs(((a >> 8) & 255) - ((b >> 8) & 255)) + abs((a & 255) - (b & 255));
}

int32_t hl_canvas_stability(HlCanvas canvas, int32_t x, int32_t y) {
    int32_t color = hl_canvas_rgb(canvas, x, y);
    int score = 0;
    for (int axis = 0; axis < 2; axis++) {
        for (int d = 1; d <= 4; d++) {
            int dx = axis ? d : 0, dy = axis ? 0 : d;
            if (hl_canvas_rgb(canvas, x - dx, y - dy) != color ||
                hl_canvas_rgb(canvas, x + dx, y + dy) != color) break;
            score++;
        }
    }
    return score;
}

static void fail_test(void) {
    fflush(NULL);
    _Exit(EXIT_FAILURE);
}

bool hl_defer_failure(void) {
    static bool registered;
    if (!registered) registered = atexit(fail_test) == 0;
    return registered;
}

float hl_text_metric(const char *value, const uint8_t *data, size_t count, float width, float size,
                      float inset, float tracking, float pitch, bool wrap, bool break_words, float weight, int32_t metric, HlRuns runs, int64_t byte) {
    HlTextStyle style = {width, 0, size, inset, tracking, pitch, 0, 0, false, wrap, break_words, weight, byte, 0, runs, 0, 0};
    return hl_typeset(value, data, count, &style, NULL, metric);
}
