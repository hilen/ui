#ifndef HILEN_PIXELS_H
#define HILEN_PIXELS_H
#include "hilen_ui.h"

size_t hl_pixels_width(HlCanvas canvas);
size_t hl_pixels_height(HlCanvas canvas);
size_t hl_pixels_stride(HlCanvas canvas);
const uint8_t *hl_pixels_data(HlCanvas canvas);
HlPng hl_png_copy(const uint8_t *bytes, size_t count);
const uint8_t *hl_png_bytes(HlPng data);
HlImage hl_video_rgba(const uint8_t *bytes, size_t count, int32_t w, int32_t h);
#ifdef __linux__
HlImage hl_jpeg_decode(const uint8_t *bytes, size_t count);
#endif
#endif
