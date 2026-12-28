#include "pixels.h"
#include "hilen_ui.h"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <TargetConditionals.h>
#if !TARGET_OS_IOS
#include <IOKit/pwr_mgt/IOPMLib.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sampling.h"
#include "vector.h"
#include "atlas.h"

__asm__(".linker_option \"-framework\", \"CoreText\"");
__asm__(".linker_option \"-framework\", \"ImageIO\"");

HlCanvas hl_canvas_new(int32_t width, int32_t height, float w, float h) {
    if (width <= 0 || height <= 0 || w <= 0 || h <= 0) return NULL;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(NULL, width, height, 8, (size_t)width * 4,
        space, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(space);
    if (!ctx) return NULL;
    CGContextTranslateCTM(ctx, 0, height);
    CGContextScaleCTM(ctx, width / w, -height / h);
    CGContextSetRGBFillColor(ctx, 0.96, 0.96, 0.99, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    return ctx;
}

void hl_canvas_drop(HlCanvas canvas) {
    CGContextRelease(canvas);
}

void hl_canvas_clip(HlCanvas canvas, float x, float y, float w, float h) {
    CGContextSaveGState(canvas);
    CGContextTranslateCTM(canvas, x, y);
    CGContextClipToRect(canvas, CGRectMake(0, 0, w, h));
}

void hl_canvas_translate(HlCanvas canvas, float x, float y) {
    CGContextSaveGState(canvas);
    CGContextTranslateCTM(canvas, x, y);
}

void hl_canvas_restore(HlCanvas canvas) {
    CGContextRestoreGState(canvas);
}

void hl_canvas_fill(HlCanvas canvas, float w, float h, float r, float g, float b, float alpha, bool precise) {
    if (alpha <= 0) return;
    if (alpha < 1 && precise) {
        // Core Graphics rounds alpha to a byte before blending. CSS rounds the result.
        CGRect rect = CGRectIntersection(CGContextGetClipBoundingBox(canvas), CGRectMake(0, 0, w, h));
        if (CGRectIsEmpty(rect)) return;
        rect = CGContextConvertRectToDeviceSpace(canvas, rect);
        int width = CGBitmapContextGetWidth(canvas), height = CGBitmapContextGetHeight(canvas);
        int left = fmax(0, round(CGRectGetMinX(rect))), right = fmin(width, round(CGRectGetMaxX(rect)));
        int top = fmax(0, round(CGRectGetMinY(rect))), bottom = fmin(height, round(CGRectGetMaxY(rect)));
        float fg[] = {b, g, r};
        uint8_t* pixels = CGBitmapContextGetData(canvas);
        size_t stride = CGBitmapContextGetBytesPerRow(canvas);
        for (int y = top; y < bottom; y++) {
            uint8_t* p = pixels + y * stride + (size_t)left * 4;
            for (int x = left; x < right; x++, p += 4) {
                for (int i = 0; i < 3; i++)
                    p[i] = lround(fmin(255, fmax(0, fg[i] * 255 * alpha + p[i] * (1 - alpha))));
            }
        }
        return;
    }
    CGContextSetRGBFillColor(canvas, r, g, b, alpha);
    CGContextFillRect(canvas, CGRectMake(0, 0, w, h));
}

void hl_canvas_text(HlCanvas canvas, const char* text, float size, float w, float h, bool button) {
    CGContextRef ctx = canvas;
    if (button) {
        CGPathRef path = CGPathCreateWithRoundedRect(CGRectMake(0, 0, w, h), 12, 12, NULL);
        CGContextSetRGBFillColor(ctx, 0.31, 0.25, 0.82, 1);
        CGContextAddPath(ctx, path);
        CGContextFillPath(ctx);
        CGPathRelease(path);
        CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    } else {
        CGContextSetRGBFillColor(ctx, 0.09, 0.08, 0.18, 1);
    }
    CFStringRef string = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    if (!string) return;
    CTFontRef font = CTFontCreateUIFontForLanguage(button ? kCTFontUIFontEmphasizedSystem : kCTFontUIFontSystem, size, NULL);
    const void* keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    const void* values[] = {font, kCFBooleanTrue};
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 2, NULL, NULL);
    CFAttributedStringRef styled = CFAttributedStringCreate(NULL, string, attributes);
    CTLineRef line = CTLineCreateWithAttributedString(styled);
    CGFloat ascent, descent;
    double width = CTLineGetTypographicBounds(line, &ascent, &descent, NULL);
    CGContextSetTextMatrix(ctx, CGAffineTransformMakeScale(1, -1));
    CGContextSetTextPosition(ctx, (w - width) / 2, (h + ascent - descent) / 2);
    CTLineDraw(line, ctx);
    CFRelease(line);
    CFRelease(styled);
    CFRelease(attributes);
    CFRelease(font);
    CFRelease(string);
}

int32_t hl_canvas_present(HlCanvas canvas, HlSurface surface) {
    int w = CGBitmapContextGetWidth(canvas);
    int h = CGBitmapContextGetHeight(canvas);
    size_t stride = CGBitmapContextGetBytesPerRow(canvas);
#if TARGET_OS_IOS
    return hl_gpu_present_bgra_rows(surface, CGBitmapContextGetData(canvas), stride * h, w, h, stride);
#else
    return hl_gpu_write_offscreen_bgra_rows(surface, CGBitmapContextGetData(canvas), stride * h, w, h, stride);
#endif
}

int32_t hl_canvas_rgb(HlCanvas canvas, int32_t x, int32_t y) {
    if ((size_t)x >= CGBitmapContextGetWidth(canvas) || (size_t)y >= CGBitmapContextGetHeight(canvas)) return -1;
    const uint8_t* pixels = CGBitmapContextGetData(canvas);
    const uint8_t* p = pixels + y * CGBitmapContextGetBytesPerRow(canvas) + (size_t)x * 4;
    return (p[2] << 16) | (p[1] << 8) | p[0];
}

bool hl_canvas_png(HlCanvas canvas, const char* path, int32_t x, int32_t y) {
    CGImageRef image = CGBitmapContextCreateImage(canvas);
    if (!image) return false;
    if (x >= 0 && y >= 0) {
        size_t w = CGImageGetWidth(image), h = CGImageGetHeight(image);
        CGContextRef copy = CGBitmapContextCreate(NULL, w, h, 8, 0, CGImageGetColorSpace(image),
            kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        if (!copy) { CGImageRelease(image); return false; }
        CGContextDrawImage(copy, CGRectMake(0, 0, w, h), image);
        CGImageRelease(image);
        CGContextSetRGBStrokeColor(copy, 1, 0, 0, 1);
        CGContextSetLineWidth(copy, 2);
        CGContextStrokeEllipseInRect(copy, CGRectMake(x - 7.5, (float)h - y - 8.5, 16, 16));
        image = CGBitmapContextCreateImage(copy);
        CGContextRelease(copy);
        if (!image) return false;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*)path, strlen(path), false);
    CGImageDestinationRef dest = url ? CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL) : NULL;
    if (url) CFRelease(url);
    if (!dest) { CGImageRelease(image); return false; }
    CGImageDestinationAddImage(dest, image, NULL);
    bool saved = CGImageDestinationFinalize(dest);
    CFRelease(dest);
    CGImageRelease(image);
    return saved;
}

HlImage hl_image_new(const uint8_t* bytes, size_t count) {
    if (count >= 5 && (!memcmp(bytes, "<svg", 4) || !memcmp(bytes, "<?xml", 5)))
        return vector_new(bytes, count);
    CFDataRef data = CFDataCreate(NULL, bytes, count);
    if (!data) return NULL;
    CGImageSourceRef source = CGImageSourceCreateWithData(data, NULL);
    CFRelease(data);
    if (!source) return NULL;
    CGImageRef image = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    CFRelease(source);
    if (image && CGColorSpaceGetModel(CGImageGetColorSpace(image)) == kCGColorSpaceModelRGB) {
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGImageRef raw = CGImageCreateCopyWithColorSpace(image, space);
        CGColorSpaceRelease(space);
        if (raw) {
            CGImageRelease(image);
            image = raw;
        }
    }
    return texture_new(image);
}

static HlImage texture_rgba(const uint8_t* bytes, size_t count, int32_t w, int32_t h, bool mipmaps) {
    if (w <= 0 || h <= 0 || count != (size_t)w * h * 4) return NULL;
    CFDataRef data = CFDataCreate(NULL, bytes, count);
    if (!data) return NULL;
    CGDataProviderRef source = CGDataProviderCreateWithCFData(data);
    CFRelease(data);
    if (!source) return NULL;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef image = CGImageCreate(w, h, 8, 32, (size_t)w * 4, space, kCGImageAlphaLast,
                                     source, NULL, true, kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(source);
    return texture_from_image(image, mipmaps);
}

HlImage hl_image_raw(const uint8_t* bytes, size_t count, int32_t w, int32_t h) {
    return texture_rgba(bytes, count, w, h, true);
}

HlImage hl_image_frame(const uint8_t* bytes, size_t count, int32_t w, int32_t h) {
    return texture_rgba(bytes, count, w, h, false);
}


void hl_image_retain(HlImage image) {
    Texture* texture = image;
    atomic_fetch_add(&texture->refs, 1);
}

void hl_image_drop(HlImage image) {
    Texture* texture = image;
    if (atomic_fetch_sub(&texture->refs, 1) != 1) return;
    for (unsigned i = 0; i < texture->count; i++) CGImageRelease(texture->levels[i]);
    drop_vector(texture);
    free(texture);
}

int32_t hl_image_dimension(HlImage image, bool vertical) {
    Texture* texture = image;
    if (texture->tree) return vertical ? texture->height : texture->width;
    image = texture->levels[0];
    return vertical ? CGImageGetHeight(image) : CGImageGetWidth(image);
}

void hl_canvas_image(HlCanvas canvas, HlImage image, float w, float h, bool flip_x, bool flip_y, bool nearest, int32_t tint) {
    if (w <= 0 || h <= 0) return;
    CGRect box = CGContextConvertRectToDeviceSpace(canvas, CGRectMake(0, 0, w, h));
    Texture* texture = image;
    texture->drawn_at = frame_number;
    bool enlarged = box.size.width > hl_image_dimension(image, false) || box.size.height > hl_image_dimension(image, true);
    bool reduced = box.size.width < hl_image_dimension(image, false) || box.size.height < hl_image_dimension(image, true);
    if (!texture->tree && tint < 0 && !nearest && (enlarged || reduced || !CGRectEqualToRect(box, CGRectIntegral(box)))) {
        fractional_image(canvas, image, box, flip_x, flip_y, false);
        return;
    }
    CGImageRef sample = texture->tree
        ? vector_image(texture, lround(box.size.width), lround(box.size.height))
        : sampled(image, box.size.width, box.size.height, nearest);
    if (!sample) return;
    CGContextSaveGState(canvas);
    CGContextTranslateCTM(canvas, flip_x ? w : 0, flip_y ? 0 : h);
    CGContextScaleCTM(canvas, flip_x ? -1 : 1, flip_y ? 1 : -1);
    CGContextSetInterpolationQuality(canvas, nearest ? kCGInterpolationNone : kCGInterpolationLow);
    CGRect frame = CGRectMake(0, 0, w, h);
    if (tint < 0) {
        CGContextDrawImage(canvas, frame, sample);
    } else {
        CGContextClipToMask(canvas, frame, sample);
        CGContextSetRGBFillColor(canvas, (tint >> 16) / 255., ((tint >> 8) & 255) / 255., (tint & 255) / 255., 1);
        CGContextFillRect(canvas, frame);
    }
    CGImageRelease(sample);
    CGContextRestoreGState(canvas);
}



double hl_monotonic(void) {
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) * 1e-9;
}

static void blur_pass(CGContextRef source, CGContextRef dest, float sigma, bool vertical, const uint8_t* outside) {
    int w = CGBitmapContextGetWidth(source), h = CGBitmapContextGetHeight(source);
    size_t stride = CGBitmapContextGetBytesPerRow(source);
    size_t output_stride = CGBitmapContextGetBytesPerRow(dest);
    const uint8_t* input = CGBitmapContextGetData(source);
    uint8_t* output = CGBitmapContextGetData(dest);
    int taps = fmin(32, ceil(3 * sigma));
    float weights[33], total = 0;
    for (int i = 0; i <= taps; i++) {
        weights[i] = exp(-0.5 * i * i / (sigma * sigma));
        total += weights[i] * (i == 0 ? 1 : 2);
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            float channels[4] = {0};
            for (int i = -taps; i <= taps; i++) {
                int px = vertical ? x : fmin(w - 1, fmax(0, x + i));
                int py = vertical ? fmin(h - 1, fmax(0, y + i)) : y;
                const uint8_t* p = input + py * stride + 4 * px;
                if (outside && (vertical ? y + i >= h : x + i >= w)) p = outside;
                for (int j = 0; j < 4; j++) channels[j] += weights[abs(i)] * p[j];
            }
            for (int j = 0; j < 4; j++)
                output[y * output_stride + 4 * x + j] = lround(channels[j] / total);
        }
    }
}

static void canvas_blur(HlCanvas canvas, float radius, const uint8_t* outside) {
    size_t w = CGBitmapContextGetWidth(canvas), h = CGBitmapContextGetHeight(canvas);
    CGContextRef half = half_size(canvas);
    if (!half) return;
    CGContextRef quarter = half_size(half);
    CGContextRelease(half);
    if (!quarter) return;
    CGContextRef temp = rgba_bitmap(CGBitmapContextGetWidth(quarter), CGBitmapContextGetHeight(quarter));
    if (!temp) {
        CGContextRelease(quarter);
        return;
    }
    float sigma = fmax(0.5, radius * fabs(CGContextGetCTM(canvas).a) / 4);
    blur_pass(quarter, temp, sigma, false, outside);
    blur_pass(temp, quarter, sigma, true, outside);
    CGContextRelease(temp);
    CGImageRef image = CGBitmapContextCreateImage(quarter);
    CGContextRelease(quarter);
    if (!image) return;
    CGContextSaveGState(canvas);
    CGContextConcatCTM(canvas, CGAffineTransformInvert(CGContextGetCTM(canvas)));
    CGContextSetInterpolationQuality(canvas, kCGInterpolationLow);
    CGContextDrawImage(canvas, CGRectMake(0, 0, w, h), image);
    CGContextRestoreGState(canvas);
    CGImageRelease(image);
}

void hl_canvas_blur(HlCanvas canvas, float radius) {
    canvas_blur(canvas, radius, NULL);
}

void hl_canvas_blur_in_frame(HlCanvas canvas, float radius, float r, float g, float b) {
    const uint8_t clear[] = {lround(r * 255), lround(g * 255), lround(b * 255), 255};
    canvas_blur(canvas, radius, clear);
}

void hl_canvas_cut(HlCanvas canvas, HlImage image, float w, float h, bool vertical,
                   float start, float end, bool flip_x, bool flip_y, bool nearest) {
    float length = vertical ? h : w;
    float pixels = hl_image_dimension(image, vertical);
    float unit = (vertical ? w : h) / hl_image_dimension(image, !vertical);
    if (unit <= 0 || length <= 0) return;
    start = fmax(0, fmin(start, pixels));
    end = fmax(0, fmin(end, pixels - start));
    float ends = (start + end) * unit;
    float fit = ends > length ? unit * length / ends : unit;
    CGAffineTransform matrix = CGContextGetCTM(canvas);
    float origin = vertical ? matrix.ty : matrix.tx;
    float scale = vertical ? matrix.d : matrix.a;
    float first = (round(origin + start * fit * scale) - origin) / scale;
    float last = (round(origin + (length - end * fit) * scale) - origin) / scale;
    first = fmax(0, fmin(first, length));
    last = fmax(first, fmin(last, length));
    float cuts[] = {0, first, last, length};
    float from[] = {0, start, pixels - end};
    float sampled_length[] = {start, fmin((last - first) / unit, pixels - start - end), end};
    for (int i = 0; i < 3; i++) {
        float span = cuts[i + 1] - cuts[i];
        if (span <= 0 || sampled_length[i] <= 0) continue;
        float factor = span / sampled_length[i];
        float offset = cuts[i] - from[i] * factor;
        CGContextSaveGState(canvas);
        CGContextClipToRect(canvas, vertical ? CGRectMake(0, cuts[i], w, span) : CGRectMake(cuts[i], 0, span, h));
        CGContextTranslateCTM(canvas, vertical ? 0 : offset, vertical ? offset : 0);
        hl_canvas_image(canvas, image, vertical ? w : pixels * factor, vertical ? pixels * factor : h,
                        flip_x, flip_y, nearest, -1);
        CGContextRestoreGState(canvas);
    }
}

bool hl_image_set_svg(HlImage image, const uint8_t* bytes, size_t count) {
    Texture* texture = image;
    uint32_t width, height;
    void* tree = hl_svg_parse(bytes, count, &width, &height);
    if (!tree) return false;
    for (unsigned i = 0; i < texture->count; i++) CGImageRelease(texture->levels[i]);
    texture->count = 0;
    drop_vector(texture);
    texture->tree = tree;
    texture->width = width;
    texture->height = height;
    texture->revision++;
    return true;
}

bool hl_image_vector(HlImage image) { return ((Texture*)image)->tree != NULL; }
uint64_t hl_image_revision(HlImage image) { return ((Texture*)image)->revision; }

bool hl_image_pixels(HlImage image, int width, int height, bool mask, uint8_t* pixels) {
    Texture* texture = image;
    CGImageRef source = texture->tree
        ? vector_image(texture, width, height)
        : CGImageRetain(texture->levels[0]);
    if (!source) return false;
    CGContextRef layer = rgba_bitmap(width, height);
    if (!layer) {
        CGImageRelease(source);
        return false;
    }
    CGContextDrawImage(layer, CGRectMake(0, 0, width, height), source);
    CGImageRelease(source);
    size_t stride = CGBitmapContextGetBytesPerRow(layer);
    const uint8_t* data = CGBitmapContextGetData(layer);
    for (int y = 0; y < height; y++) {
        const uint8_t* row = data + y * stride;
        for (int x = 0; x < width; x++) {
            const uint8_t* pixel = row + x * 4;
            unsigned alpha = pixel[3];
            if (mask) {
                *pixels++ = alpha;
            } else {
                for (int channel = 0; channel < 3; channel++)
                    *pixels++ = alpha ? (pixel[channel] * 255 + alpha / 2) / alpha : 0;
                *pixels++ = alpha;
            }
        }
    }
    CGContextRelease(layer);
    return true;
}

static HlPng encode_canvas(HlCanvas canvas, CFStringRef type) {
    CGImageRef image = CGBitmapContextCreateImage(canvas);
    if (!image) return NULL;
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dest = data ? CGImageDestinationCreateWithData(data, type, 1, NULL) : NULL;
    if (dest) CGImageDestinationAddImage(dest, image, NULL);
    bool saved = dest && CGImageDestinationFinalize(dest);
    if (dest) CFRelease(dest);
    CGImageRelease(image);
    if (!saved && data) CFRelease(data);
    return saved ? data : NULL;
}

HlPng hl_canvas_encode(HlCanvas canvas) { return encode_canvas(canvas, CFSTR("public.png")); }

int64_t hl_png_size(HlPng data) { return CFDataGetLength(data); }
uint8_t hl_png_byte(HlPng data, int64_t index) {
    if (index < 0 || index >= CFDataGetLength(data)) return 0;
    return CFDataGetBytePtr(data)[index];
}
void hl_png_drop(HlPng data) { CFRelease(data); }

int32_t hl_canvas_alpha(HlCanvas canvas, int32_t x, int32_t y) {
    if ((size_t)x >= CGBitmapContextGetWidth(canvas) || (size_t)y >= CGBitmapContextGetHeight(canvas)) return -1;
    const uint8_t* pixels = CGBitmapContextGetData(canvas);
    return pixels[y * CGBitmapContextGetBytesPerRow(canvas) + (size_t)x * 4 + 3];
}

float hl_canvas_origin(HlCanvas canvas, bool vertical) {
    CGAffineTransform transform = CGContextGetCTM(canvas);
    return vertical ? CGBitmapContextGetHeight(canvas) - transform.ty : transform.tx;
}

float hl_canvas_density(HlCanvas canvas) {
    CGAffineTransform transform = CGContextGetCTM(canvas);
    return hypot(transform.a, transform.b);
}

void hl_canvas_scale(HlCanvas canvas, float scale) {
    CGContextScaleCTM(canvas, scale, scale);
}

#if !TARGET_OS_IOS
__asm__(".linker_option \"-framework\", \"IOKit\"");

static IOPMAssertionID display_hold = kIOPMNullAssertionID;
static unsigned display_requests;
static bool app_active = true;

static bool apply_display_hold(void) {
    if (display_requests && app_active) {
        if (display_hold != kIOPMNullAssertionID) return true;
        return IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep,
            kIOPMAssertionLevelOn, CFSTR("hilen app keeps the screen on"), &display_hold) == kIOReturnSuccess;
    }
    if (display_hold == kIOPMNullAssertionID) return true;
    if (IOPMAssertionRelease(display_hold) != kIOReturnSuccess) return false;
    display_hold = kIOPMNullAssertionID;
    return true;
}

bool hl_screen_acquire(void) {
    display_requests++;
    if (apply_display_hold()) return true;
    display_requests--;
    return false;
}

void hl_screen_release(void) {
    if (display_requests) display_requests--;
    apply_display_hold();
}

bool hl_screen_awake(void) {
    return display_hold != kIOPMNullAssertionID;
}

void hl_screen_active(bool active) {
    app_active = active;
    apply_display_hold();
}

#endif

int64_t hl_image_drawn_at(HlImage image) {
    return ((Texture*)image)->drawn_at;
}

bool hl_canvas_matches(HlCanvas first, HlCanvas second) {
    size_t width = CGBitmapContextGetWidth(first), height = CGBitmapContextGetHeight(first);
    if (width != CGBitmapContextGetWidth(second) || height != CGBitmapContextGetHeight(second)) return false;
    const uint8_t *a = CGBitmapContextGetData(first), *b = CGBitmapContextGetData(second);
    for (size_t y = 0; y < height; ++y) {
        if (memcmp(a, b, 4 * width)) return false;
        a += CGBitmapContextGetBytesPerRow(first);
        b += CGBitmapContextGetBytesPerRow(second);
    }
    return true;
}

int32_t hl_canvas_extent(HlCanvas canvas, bool vertical) {
    return vertical ? CGBitmapContextGetHeight(canvas) : CGBitmapContextGetWidth(canvas);
}

void hl_canvas_clear(HlCanvas canvas, float w, float h) {
    CGContextClearRect(canvas, CGRectMake(0, 0, w, h));
}

bool hl_image_same(HlImage first, HlImage second) { return first == second; }

void hl_canvas_repeat(HlCanvas canvas, HlImage image, float w, float h, float period) {
    Texture* texture = image;
    if (texture->tree || period <= 0) return;
    CGRect box = CGRectMake(w / 2, h / 2 - period, period, period);
    texture->drawn_at = frame_number;
    fractional_image(canvas, texture, CGContextConvertRectToDeviceSpace(canvas, box), false, false, true);
}

size_t hl_pixels_width(HlCanvas canvas) { return CGBitmapContextGetWidth(canvas); }
size_t hl_pixels_height(HlCanvas canvas) { return CGBitmapContextGetHeight(canvas); }
size_t hl_pixels_stride(HlCanvas canvas) { return CGBitmapContextGetBytesPerRow(canvas); }
const uint8_t* hl_pixels_data(HlCanvas canvas) { return CGBitmapContextGetData(canvas); }
HlPng hl_png_copy(const uint8_t* bytes, size_t count) { return CFDataCreate(NULL, bytes, count); }
const uint8_t* hl_png_bytes(HlPng data) { return CFDataGetBytePtr(data); }

void hl_canvas_smooth(HlCanvas canvas, bool enabled) {
    CGContextSetShouldAntialias(canvas, enabled);
}
