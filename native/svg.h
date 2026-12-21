#ifndef HILEN_SVG_H
#define HILEN_SVG_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void *hl_svg_parse(const uint8_t *bytes, size_t count, uint32_t *width, uint32_t *height);
bool hl_svg_render(const void *tree, uint8_t *pixels, size_t len, uint32_t w, uint32_t h);
void hl_svg_drop(void *tree);
#endif
