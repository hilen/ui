#ifndef HILEN_VECTOR_H
#define HILEN_VECTOR_H

#include "svg.h"

static int64_t frame_number;

int64_t hl_render_frame(bool advance) {
    if (advance) frame_number++;
    return frame_number;
}

static Texture *vector_new(const uint8_t *bytes, size_t count) {
    Texture *texture = calloc(1, sizeof(Texture));
    if (!texture) return NULL;
    texture->refs = 1;
    texture->tree = hl_svg_parse(bytes, count, &texture->width, &texture->height);
    if (!texture->tree) {
        free(texture);
        return NULL;
    }
    return texture;
}

static Raster *find_raster(Texture *texture, int width, int height) {
    Raster *found = NULL;
    Raster **link = &texture->rasters;
    while (*link) {
        Raster *entry = *link;
        if (frame_number - entry->last > 60) {
            *link = entry->next;
            CGImageRelease(entry->image);
            free(entry);
            continue;
        }
        if (CGImageGetWidth(entry->image) == width && CGImageGetHeight(entry->image) == height)
            found = entry;
        link = &entry->next;
    }
    return found;
}

bool hl_image_cached(HlImage image, int32_t width, int32_t height) {
    return find_raster(image, width, height) != NULL;
}

static CGImageRef vector_image(Texture *texture, int w, int h) {
    Raster *entry = find_raster(texture, w, h);
    if (!entry) {
        if (w < 1 || h < 1 || (size_t)w * h > 67108864) return NULL;
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx = CGBitmapContextCreate(NULL, w, h, 8, (size_t)w * 4, space, kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(space);
        if (!ctx) return NULL;
        uint8_t *pixels = CGBitmapContextGetData(ctx);
        size_t bytes = (size_t)w * h * 4;
        bool ok = hl_svg_render(texture->tree, pixels, bytes, w, h);
        if (ok) {
            for (size_t i = 0; i < bytes; i += 4) {
                unsigned alpha = pixels[i + 3];
                for (int channel = 0; channel < 3; channel++) {
                    pixels[i + channel] = (pixels[i + channel] * alpha + 127) / 255;
                }
            }
        }
        CGImageRef raster = ok ? CGBitmapContextCreateImage(ctx) : NULL;
        CGContextRelease(ctx);
        if (!raster) return NULL;
        entry = calloc(1, sizeof(Raster));
        if (!entry) {
            CGImageRelease(raster);
            return NULL;
        }
        entry->image = raster;
        entry->next = texture->rasters;
        texture->rasters = entry;
    }
    entry->last = frame_number;
    return CGImageRetain(entry->image);
}

static void drop_vector(Texture *texture) {
    while (texture->rasters) {
        Raster *entry = texture->rasters;
        texture->rasters = entry->next;
        CGImageRelease(entry->image);
        free(entry);
    }
    if (texture->tree) hl_svg_drop(texture->tree);
}
#endif
