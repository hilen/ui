#ifndef HILEN_RAMP_H
#define HILEN_RAMP_H
#include "hilen_ui.h"
#include <math.h>
#include <stdlib.h>
typedef struct {
    float at, rgba[4];
} PaintStop;

typedef struct {
    int count, capacity;
    PaintStop stops[];
} PathRamp;

HlPathRamp hl_ramp_new(int64_t count) {
    if (count < 2 || count > 65536) return NULL;
    PathRamp *ramp = calloc(1, sizeof(PathRamp) + sizeof(PaintStop) * count);
    if (ramp) ramp->capacity = (int)count;
    return ramp;
}

void hl_ramp_stop(HlPathRamp handle, float at, float r, float g, float b, float a) {
    PathRamp *ramp = handle;
    if (!ramp || ramp->count == ramp->capacity) return;
    ramp->stops[ramp->count++] = (PaintStop){at, {r * a, g * a, b * a, a}};
}

static uint32_t grain_hash(uint32_t input) {
    uint32_t state = input * 747796405u + 2891336453u;
    uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

static void sample_ramp(PathRamp *ramp, float t, float light, uint8_t *pixel) {
    int i = 1;
    while (i + 1 < ramp->count && t > ramp->stops[i].at) i++;
    PaintStop *a = &ramp->stops[i - 1], *b = &ramp->stops[i];
    float k = fmin(1, fmax(0, (t - a->at) / fmax(0.0001, b->at - a->at)));
    for (int c = 3; c >= 0; c--) {
        float value = a->rgba[c] * (1 - k) + b->rgba[c] * k;
        pixel[c] = lround(fmax(0, fmin(c == 3 ? 255 : pixel[3], 255 * value * (c == 3 ? 1 : light))));
    }
}

#endif
