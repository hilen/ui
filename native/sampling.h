#ifndef HILEN_SAMPLING_H
#define HILEN_SAMPLING_H
#include <stdatomic.h>

typedef struct Raster {
    CGImageRef image;
    int64_t last;
    struct Raster* next;
} Raster;

typedef struct {
    atomic_uint refs;
    int64_t drawn_at;
    uint64_t revision;
    void* tree;
    uint32_t width, height;
    Raster* rasters;
    unsigned count;
    CGImageRef levels[32];
} Texture;

static CGContextRef rgba_bitmap(size_t width, size_t height) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(NULL, width, height, 8, 0, space, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    return ctx;
}

static CGContextRef half_size(CGContextRef source) {
    size_t width = CGBitmapContextGetWidth(source), height = CGBitmapContextGetHeight(source);
    size_t w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1;
    CGContextRef dest = rgba_bitmap(w, h);
    if (!dest) return NULL;
    const uint8_t* input = CGBitmapContextGetData(source);
    uint8_t* output = CGBitmapContextGetData(dest);
    size_t stride = CGBitmapContextGetBytesPerRow(source);
    bool bgra = CGBitmapContextGetAlphaInfo(source) == kCGImageAlphaPremultipliedFirst;
    size_t right = width > 1 ? 4 : 0, below = height > 1 ? stride : 0;
    for (size_t y = 0; y < h; y++) {
        uint8_t* row = output + y * CGBitmapContextGetBytesPerRow(dest);
        for (size_t x = 0; x < w; x++) {
            const uint8_t* p = input + 2 * y * stride + 8 * x;
            for (int i = 0; i < 4; i++)
                row[4 * x + (bgra && i < 3 ? 2 - i : i)] = (p[i] + p[right+i] + p[below+i] + p[below+right+i] + 2) / 4;
        }
    }
    return dest;
}

static Texture* texture_from_image(CGImageRef image, bool mipmaps) {
    if (!image) return NULL;
    Texture* texture = calloc(1, sizeof(Texture));
    if (!texture) {
        CGImageRelease(image);
        return NULL;
    }
    texture->refs = 1;
    texture->levels[texture->count++] = image;
    if (!mipmaps) return texture;
    size_t w = CGImageGetWidth(image), h = CGImageGetHeight(image);
    CGContextRef layer = rgba_bitmap(w, h);
    if (!layer) return texture;
    CGContextDrawImage(layer, CGRectMake(0, 0, w, h), image);
    while (texture->count < 32 && (w > 1 || h > 1)) {
        CGContextRef next = half_size(layer);
        if (!next) break;
        CGContextRelease(layer);
        layer = next;
        CGImageRef level = CGBitmapContextCreateImage(layer);
        if (!level) break;
        texture->levels[texture->count++] = level;
        w = CGImageGetWidth(level);
        h = CGImageGetHeight(level);
    }
    CGContextRelease(layer);
    return texture;
}

static Texture* texture_new(CGImageRef image) { return texture_from_image(image, true); }

static CGImageRef sampled(Texture* texture, float w, float h, bool nearest) {
    CGImageRef base = texture->levels[0];
    float ratio = fmax(CGImageGetWidth(base) / w, CGImageGetHeight(base) / h);
    float level = fmin(texture->count - 1, log2(fmax(1, ratio)));
    if (nearest) return CGImageRetain(texture->levels[lround(level)]);
    unsigned index = floor(level);
    CGImageRef first = texture->levels[index];
    if (level == index) return CGImageRetain(first);
    size_t width = ceil(w), height = ceil(h);
    CGContextRef mix = rgba_bitmap(width, height);
    if (!mix) return CGImageRetain(first);
    CGRect frame = CGRectMake(0, 0, width, height);
    CGContextSetInterpolationQuality(mix, kCGInterpolationLow);
    CGContextSetBlendMode(mix, kCGBlendModePlusLighter);
    CGContextSetAlpha(mix, 1 - (level - index));
    CGContextDrawImage(mix, frame, first);
    CGContextSetAlpha(mix, level - index);
    CGContextDrawImage(mix, frame, texture->levels[index + 1]);
    CGImageRef result = CGBitmapContextCreateImage(mix);
    CGContextRelease(mix);
    return result;
}

static void blend_sample(CGContextRef layer, float u, float v, float weight, float* out, bool repeat) {
    int w = CGBitmapContextGetWidth(layer), h = CGBitmapContextGetHeight(layer);
    float x = repeat ? (u - floor(u)) * w - 0.5 : fmax(0, fmin(w - 1, u * w - 0.5));
    float y = repeat ? (v - floor(v)) * h - 0.5 : fmax(0, fmin(h - 1, v * h - 0.5));
    size_t stride = CGBitmapContextGetBytesPerRow(layer);
    uint8_t* pixels = CGBitmapContextGetData(layer);
    for (int dy = 0; dy <= 1; dy++) {
        for (int dx = 0; dx <= 1; dx++) {
            int px = (int)floor(x) + dx, py = (int)floor(y) + dy;
            if (!repeat && (px >= w || py >= h)) continue;
            const uint8_t* p = pixels + ((py + h) % h) * stride + ((px + w) % w) * 4;
            float part = weight * (1 - fabs(y - py)) * (1 - fabs(x - px));
            if (p[3] == 0) continue;
            for (int i = 0; i < 3; i++) out[i] += part * fmin(255, p[i] * 255.0 / p[3]);
            out[3] += part * p[3];
        }
    }
}

static CGContextRef unpack_level(CGImageRef image) {
    size_t w = CGImageGetWidth(image), h = CGImageGetHeight(image);
    CGContextRef layer = rgba_bitmap(w, h);
    if (layer) CGContextDrawImage(layer, CGRectMake(0, 0, w, h), image);
    return layer;
}

static void fractional_image(CGContextRef canvas, Texture* texture, CGRect box, bool flip_x, bool flip_y, bool repeat) {
    CGRect clip = CGContextConvertRectToDeviceSpace(canvas, CGContextGetClipBoundingBox(canvas));
    CGRect area = CGRectIntegral(repeat ? clip : CGRectIntersection(box, clip));
    if (CGRectIsEmpty(area)) return;
    CGImageRef base = texture->levels[0];
    float ratio = fmax(CGImageGetWidth(base) / box.size.width, CGImageGetHeight(base) / box.size.height);
    float level = fmin(texture->count - 1, log2(fmax(1, ratio)));
    float mix = level - floor(level);
    CGContextRef low = unpack_level(texture->levels[(int)floor(level)]);
    CGContextRef high = mix > 0 ? unpack_level(texture->levels[(int)ceil(level)]) : NULL;
    CGContextRef dest = rgba_bitmap(area.size.width, area.size.height);
    if (low && dest && (mix == 0 || high)) {
        uint8_t* pixels = CGBitmapContextGetData(dest);
        size_t stride = CGBitmapContextGetBytesPerRow(dest);
        for (int y = 0; y < area.size.height; y++) {
            float v = (area.origin.y - box.origin.y + y + 0.5) / box.size.height;
            if (flip_y) v = 1 - v;
            for (int x = 0; x < area.size.width; x++) {
                float u = (area.origin.x - box.origin.x + x + 0.5) / box.size.width;
                if (flip_x) u = 1 - u;
                float color[4] = {0};
                blend_sample(low, u, v, 1 - mix, color, repeat);
                if (high) blend_sample(high, u, v, mix, color, repeat);
                for (int i = 0; i < 3; i++) pixels[y * stride + 4 * x + i] = lround(color[i] * color[3] / 255);
                pixels[y * stride + 4 * x + 3] = lround(color[3]);
            }
        }
        CGImageRef frame = CGBitmapContextCreateImage(dest);
        if (frame) {
            CGContextSaveGState(canvas);
            if (!repeat) CGContextClipToRect(canvas, CGContextConvertRectToUserSpace(canvas, box));
            CGRect dst = CGContextConvertRectToUserSpace(canvas, area);
            CGContextTranslateCTM(canvas, dst.origin.x, CGRectGetMaxY(dst));
            CGContextScaleCTM(canvas, 1, -1);
            CGContextDrawImage(canvas, CGRectMake(0, 0, dst.size.width, dst.size.height), frame);
            CGContextRestoreGState(canvas);
            CGImageRelease(frame);
        }
    }
    if (dest) CGContextRelease(dest);
    if (high) CGContextRelease(high);
    if (low) CGContextRelease(low);
}
#endif
