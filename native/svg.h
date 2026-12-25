#ifndef HILEN_SVG_H
#define HILEN_SVG_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../../libs/images/native/images.h"

static inline void *hl_svg_parse(const uint8_t *bytes, size_t count, uint32_t *width, uint32_t *height) {
    ImgVector doc = img_svg_open(bytes, count);
    if (!doc) return NULL;
    int64_t size = img_svg_size(doc);
    if (!size) {
        img_svg_close(doc);
        return NULL;
    }
    *width = size >> 32;
    *height = (uint32_t)size;
    return doc;
}

static inline bool hl_svg_render(void *tree, uint8_t *pixels, size_t len, uint32_t w, uint32_t h) {
    return img_svg_render(tree, w, h, pixels, len);
}

#define hl_svg_drop img_svg_close
#endif
