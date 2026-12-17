#ifndef HILEN_TYPESET_H
#define HILEN_TYPESET_H
#include "hilen_ui.h"

typedef struct HlSurfacePixels {
    uint8_t *pixels;
    size_t len, stride;
    float x, y;
    int32_t left, top, right, bottom;
    void *context;
    void (*picture)(void *, const uint8_t *, uint32_t, uint32_t, float, float, float);
} HlSurfacePixels;

typedef struct HlTextStyle {
    float width, height, size, inset, tracking, pitch;
    int32_t align, color;
    bool top, wrap, break_words;
    float weight;
    size_t start, end;
    HlRuns runs;
    int32_t pass;
    float spread;
} HlTextStyle;

double hl_typeset(const char *text, const uint8_t *data, size_t count,
                  const HlTextStyle *style, const HlSurfacePixels *surface, int32_t metric);
#endif
