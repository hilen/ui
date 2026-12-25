#ifndef HILEN_PIXELS_H
#define HILEN_PIXELS_H
#include "hilen_ui.h"
#ifdef __linux__
double hl_paint_alpha(HlCanvas canvas);
#endif

size_t hl_pixels_width(HlCanvas canvas);
size_t hl_pixels_height(HlCanvas canvas);
size_t hl_pixels_stride(HlCanvas canvas);
const uint8_t *hl_pixels_data(HlCanvas canvas);
HlPng hl_png_copy(const uint8_t *bytes, size_t count);
const uint8_t *hl_png_bytes(HlPng data);
#endif
