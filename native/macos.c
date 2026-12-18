#include "hilen_ui.h"
#include "typeset.h"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sampling.h"
#include "vector.h"

__asm__(".linker_option \"-framework\", \"CoreText\"");
__asm__(".linker_option \"-framework\", \"ImageIO\"");

HlCanvas hl_canvas_new(int32_t width, int32_t height, double w, double h) {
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

void hl_canvas_clip(HlCanvas canvas, double x, double y, double w, double h) {
    CGContextSaveGState(canvas);
    CGContextTranslateCTM(canvas, x, y);
    CGContextClipToRect(canvas, CGRectMake(0, 0, w, h));
}

void hl_canvas_translate(HlCanvas canvas, double x, double y) {
    CGContextSaveGState(canvas);
    CGContextTranslateCTM(canvas, x, y);
}

void hl_canvas_restore(HlCanvas canvas) {
    CGContextRestoreGState(canvas);
}

void hl_canvas_fill(HlCanvas canvas, double w, double h, double r, double g, double b, double alpha, bool precise) {
    if (alpha <= 0) return;
    if (alpha < 1 && precise) {
        // Core Graphics rounds alpha to a byte before blending. CSS rounds the result.
        CGRect rect = CGRectIntersection(CGContextGetClipBoundingBox(canvas), CGRectMake(0, 0, w, h));
        if (CGRectIsEmpty(rect)) return;
        rect = CGContextConvertRectToDeviceSpace(canvas, rect);
        int width = CGBitmapContextGetWidth(canvas), height = CGBitmapContextGetHeight(canvas);
        int left = fmax(0, round(CGRectGetMinX(rect))), right = fmin(width, round(CGRectGetMaxX(rect)));
        int top = fmax(0, round(CGRectGetMinY(rect))), bottom = fmin(height, round(CGRectGetMaxY(rect)));
        double fg[] = {b, g, r};
        uint8_t *pixels = CGBitmapContextGetData(canvas);
        size_t stride = CGBitmapContextGetBytesPerRow(canvas);
        for (int y = top; y < bottom; y++) {
            uint8_t *p = pixels + y * stride + (size_t)left * 4;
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

void hl_canvas_text(HlCanvas canvas, const char *text, double size, double w, double h, bool button) {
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
    const void *keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    const void *values[] = {font, kCFBooleanTrue};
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
    return hl_gpu_present_bgra(surface, CGBitmapContextGetData(canvas), (size_t)w * h * 4, w, h);
}

int32_t hl_canvas_rgb(HlCanvas canvas, int32_t x, int32_t y) {
    if ((size_t)x >= CGBitmapContextGetWidth(canvas) || (size_t)y >= CGBitmapContextGetHeight(canvas)) return -1;
    const uint8_t *pixels = CGBitmapContextGetData(canvas);
    const uint8_t *p = pixels + y * CGBitmapContextGetBytesPerRow(canvas) + (size_t)x * 4;
    return (p[2] << 16) | (p[1] << 8) | p[0];
}

int32_t hl_color_difference(int32_t a, int32_t b) {
    return abs((a >> 16) - (b >> 16)) + abs(((a >> 8) & 255) - ((b >> 8) & 255)) + abs((a & 255) - (b & 255));
}

bool hl_canvas_png(HlCanvas canvas, const char *path, int32_t x, int32_t y) {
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
        CGContextStrokeEllipseInRect(copy, CGRectMake(x - 7.5, (double)h - y - 8.5, 16, 16));
        image = CGBitmapContextCreateImage(copy);
        CGContextRelease(copy);
        if (!image) return false;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
    CGImageDestinationRef dest = url ? CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL) : NULL;
    if (url) CFRelease(url);
    if (!dest) { CGImageRelease(image); return false; }
    CGImageDestinationAddImage(dest, image, NULL);
    bool saved = CGImageDestinationFinalize(dest);
    CFRelease(dest);
    CGImageRelease(image);
    return saved;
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

// Each test runs in its own process. Let later checkpoints finish before returning failure.
static void fail_test(void) {
    fflush(NULL);
    _Exit(EXIT_FAILURE);
}

bool hl_defer_failure(void) {
    static bool registered;
    if (!registered) registered = atexit(fail_test) == 0;
    return registered;
}

HlImage hl_image_new(const uint8_t *bytes, size_t count) {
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

static HlImage texture_rgba(const uint8_t *bytes, size_t count, int32_t w, int32_t h, bool mipmaps) {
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

HlImage hl_image_raw(const uint8_t *bytes, size_t count, int32_t w, int32_t h) {
    return texture_rgba(bytes, count, w, h, true);
}

HlImage hl_video_rgba(const uint8_t *bytes, size_t count, int32_t w, int32_t h) {
    return texture_rgba(bytes, count, w, h, false);
}

void hl_image_retain(HlImage image) {
    Texture *texture = image;
    atomic_fetch_add(&texture->refs, 1);
}

void hl_image_drop(HlImage image) {
    Texture *texture = image;
    if (atomic_fetch_sub(&texture->refs, 1) != 1) return;
    for (unsigned i = 0; i < texture->count; i++) CGImageRelease(texture->levels[i]);
    drop_vector(texture);
    free(texture);
}

int32_t hl_image_dimension(HlImage image, bool vertical) {
    Texture *texture = image;
    if (texture->tree) return vertical ? texture->height : texture->width;
    image = texture->levels[0];
    return vertical ? CGImageGetHeight(image) : CGImageGetWidth(image);
}

void hl_canvas_image(HlCanvas canvas, HlImage image, double w, double h, bool flip_x, bool flip_y, bool nearest, int32_t tint) {
    if (w <= 0 || h <= 0) return;
    CGRect box = CGContextConvertRectToDeviceSpace(canvas, CGRectMake(0, 0, w, h));
    Texture *texture = image;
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

double hl_text_metric(const char *value, const uint8_t *data, size_t count, double width, double size,
                      double inset, double tracking, double pitch, bool wrap, bool break_words, double weight, int32_t metric, HlRuns runs, int64_t byte) {
    HlTextStyle style = {width, 0, size, inset, tracking, pitch, 0, 0, false, wrap, break_words, weight, byte, 0, runs, 0, 0};
    return hl_typeset(value, data, count, &style, NULL, metric);
}

typedef struct {
    CGContextRef ctx;
    int x, y;
} GlyphTarget;

static void draw_color_glyph(void *context, const uint8_t *data, uint32_t width, uint32_t height,
                             float x, float y, float scale) {
    GlyphTarget *target = context;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, data, (size_t)width * height * 4, NULL);
    CGImageRef image = CGImageCreate(width, height, 8, 32, (size_t)width * 4, space,
                                     kCGImageAlphaPremultipliedLast, provider, NULL, true, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
    if (!image) return;
    CGRect box = CGRectMake(target->x + x, target->y + y, width * scale, height * scale);
    box = CGContextConvertRectToUserSpace(target->ctx, box);
    Texture *texture = texture_new(image);
    if (!texture) return;
    CGContextSaveGState(target->ctx);
    CGContextTranslateCTM(target->ctx, box.origin.x, box.origin.y);
    hl_canvas_image(target->ctx, texture, box.size.width, box.size.height, false, false, false, -1);
    CGContextRestoreGState(target->ctx);
    hl_image_drop(texture);
}

void hl_canvas_type(HlCanvas canvas, const char *value, const uint8_t *data, size_t count, double w, double h,
                    double size, double inset, double tracking, double pitch, int32_t align, int32_t color,
                    bool top, bool wrap, bool break_words, double weight, int64_t start, int64_t end, HlRuns runs, int32_t pass, double spread) {
    if (color < 0) CGContextSaveGState(canvas);
    CGRect clip = CGRectIntersection(CGContextGetClipBoundingBox(canvas), CGRectMake(0, 0, w, h));
    if (CGRectIsEmpty(clip)) return;
    clip = CGContextConvertRectToDeviceSpace(canvas, clip);
    CGRect frame = CGContextConvertRectToDeviceSpace(canvas, CGRectMake(0, 0, w, h));
    double scale = frame.size.width / w;
    int left = floor(CGRectGetMinX(clip)), top_px = floor(CGRectGetMinY(clip));
    int width = ceil(CGRectGetMaxX(clip)) - left, height = ceil(CGRectGetMaxY(clip)) - top_px;
    if (width <= 0 || height <= 0) return;
    size_t stride = (size_t)width * 4;
    uint8_t *pixels = calloc(height, stride);
    if (!pixels) return;
    GlyphTarget glyphs = {canvas, left, top_px};
    HlSurfacePixels target = {
        pixels, height * stride, stride, frame.origin.x - left, frame.origin.y - top_px,
        0, 0, width, height, &glyphs, draw_color_glyph
    };
    HlTextStyle style = {
        frame.size.width, frame.size.height, size * scale, inset * scale, tracking * scale, pitch * scale,
        align, 0xffffff, top, wrap, break_words, weight, start, end, runs, pass, spread * scale
    };
    hl_typeset(value, data, count, &style, &target, 0);
    for (size_t i = 0; i < (size_t)height * width; i++) pixels[i] = pixels[4 * i];
    CFDataRef data_mask = CFDataCreate(NULL, pixels, (size_t)height * width);
    free(pixels);
    if (!data_mask) return;
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data_mask);
    CFRelease(data_mask);
    if (!provider) return;
    CGFloat decode[] = {1, 0};
    CGImageRef mask = CGImageMaskCreate(width, height, 8, 8, width, provider, decode, false);
    CGDataProviderRelease(provider);
    if (!mask) return;
    CGRect box = CGContextConvertRectToUserSpace(canvas, CGRectMake(left, top_px, width, height));
    if (color >= 0) CGContextSaveGState(canvas);
    CGContextTranslateCTM(canvas, box.origin.x, CGRectGetMaxY(box));
    CGContextScaleCTM(canvas, 1, -1);
    CGContextClipToMask(canvas, CGRectMake(0, 0, box.size.width, box.size.height), mask);
    CGImageRelease(mask);
    CGContextScaleCTM(canvas, 1, -1);
    CGContextTranslateCTM(canvas, -box.origin.x, -CGRectGetMaxY(box));
    if (color < 0) return;
    CGContextSetRGBFillColor(canvas, (color >> 16) / 255., ((color >> 8) & 255) / 255., (color & 255) / 255., 1);
    CGContextFillRect(canvas, box);
    CGContextRestoreGState(canvas);
}

double hl_monotonic(void) {
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) * 1e-9;
}

static void blur_pass(CGContextRef source, CGContextRef dest, double sigma, bool vertical, const uint8_t *outside) {
    int w = CGBitmapContextGetWidth(source), h = CGBitmapContextGetHeight(source);
    size_t stride = CGBitmapContextGetBytesPerRow(source);
    size_t output_stride = CGBitmapContextGetBytesPerRow(dest);
    const uint8_t *input = CGBitmapContextGetData(source);
    uint8_t *output = CGBitmapContextGetData(dest);
    int taps = fmin(32, ceil(3 * sigma));
    double weights[33], total = 0;
    for (int i = 0; i <= taps; i++) {
        weights[i] = exp(-0.5 * i * i / (sigma * sigma));
        total += weights[i] * (i == 0 ? 1 : 2);
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            double channels[4] = {0};
            for (int i = -taps; i <= taps; i++) {
                int px = vertical ? x : fmin(w - 1, fmax(0, x + i));
                int py = vertical ? fmin(h - 1, fmax(0, y + i)) : y;
                const uint8_t *p = input + py * stride + 4 * px;
                if (outside && (vertical ? y + i >= h : x + i >= w)) p = outside;
                for (int j = 0; j < 4; j++) channels[j] += weights[abs(i)] * p[j];
            }
            for (int j = 0; j < 4; j++)
                output[y * output_stride + 4 * x + j] = lround(channels[j] / total);
        }
    }
}

static void canvas_blur(HlCanvas canvas, double radius, const uint8_t *outside) {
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
    double sigma = fmax(0.5, radius * fabs(CGContextGetCTM(canvas).a) / 4);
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

void hl_canvas_blur(HlCanvas canvas, double radius) {
    canvas_blur(canvas, radius, NULL);
}

void hl_canvas_blur_in_frame(HlCanvas canvas, double radius, double r, double g, double b) {
    const uint8_t clear[] = {lround(r * 255), lround(g * 255), lround(b * 255), 255};
    canvas_blur(canvas, radius, clear);
}

void hl_canvas_cut(HlCanvas canvas, HlImage image, double w, double h, bool vertical,
                   double start, double end, bool flip_x, bool flip_y, bool nearest) {
    double length = vertical ? h : w;
    double pixels = hl_image_dimension(image, vertical);
    double unit = (vertical ? w : h) / hl_image_dimension(image, !vertical);
    if (unit <= 0 || length <= 0) return;
    start = fmax(0, fmin(start, pixels));
    end = fmax(0, fmin(end, pixels - start));
    double ends = (start + end) * unit;
    double fit = ends > length ? unit * length / ends : unit;
    CGAffineTransform matrix = CGContextGetCTM(canvas);
    double origin = vertical ? matrix.ty : matrix.tx;
    double scale = vertical ? matrix.d : matrix.a;
    double first = (round(origin + start * fit * scale) - origin) / scale;
    double last = (round(origin + (length - end * fit) * scale) - origin) / scale;
    first = fmax(0, fmin(first, length));
    last = fmax(first, fmin(last, length));
    double cuts[] = {0, first, last, length};
    double from[] = {0, start, pixels - end};
    double sampled_length[] = {start, fmin((last - first) / unit, pixels - start - end), end};
    for (int i = 0; i < 3; i++) {
        double span = cuts[i + 1] - cuts[i];
        if (span <= 0 || sampled_length[i] <= 0) continue;
        double factor = span / sampled_length[i];
        double offset = cuts[i] - from[i] * factor;
        CGContextSaveGState(canvas);
        CGContextClipToRect(canvas, vertical ? CGRectMake(0, cuts[i], w, span) : CGRectMake(cuts[i], 0, span, h));
        CGContextTranslateCTM(canvas, vertical ? 0 : offset, vertical ? offset : 0);
        hl_canvas_image(canvas, image, vertical ? w : pixels * factor, vertical ? pixels * factor : h,
                        flip_x, flip_y, nearest, -1);
        CGContextRestoreGState(canvas);
    }
}

HlFrames hl_frames_new(const uint8_t *bytes, size_t count) {
    if (count < 6 || (memcmp(bytes, "GIF89a", 6) && memcmp(bytes, "GIF87a", 6))) return NULL;
    CFDataRef data = CFDataCreate(NULL, bytes, count);
    if (!data) return NULL;
    CGImageSourceRef source = CGImageSourceCreateWithData(data, NULL);
    CFRelease(data);
    return (HlFrames)source;
}

void hl_frames_drop(HlFrames frames) {
    CFRelease(frames);
}

int64_t hl_frames_count(HlFrames frames) {
    return CGImageSourceGetCount(frames);
}

double hl_frame_delay(HlFrames frames, int64_t index) {
    CFDictionaryRef meta = CGImageSourceCopyPropertiesAtIndex(frames, index, NULL);
    double delay = 0;
    if (meta) {
        CFDictionaryRef gif = CFDictionaryGetValue(meta, kCGImagePropertyGIFDictionary);
        if (gif) {
            CFNumberRef seconds = CFDictionaryGetValue(gif, kCGImagePropertyGIFUnclampedDelayTime);
            if (!seconds) seconds = CFDictionaryGetValue(gif, kCGImagePropertyGIFDelayTime);
            if (seconds) CFNumberGetValue(seconds, kCFNumberDoubleType, &delay);
        }
        CFRelease(meta);
    }
    return fmax(0.01, delay);
}

HlImage hl_frame_image(HlFrames frames, int64_t index) {
    return texture_new(CGImageSourceCreateImageAtIndex(frames, index, NULL));
}

bool hl_image_set_svg(HlImage image, const uint8_t *bytes, size_t count) {
    Texture *texture = image;
    uint32_t width, height;
    void *tree = hl_svg_parse(bytes, count, &width, &height);
    if (!tree) return false;
    for (unsigned i = 0; i < texture->count; i++) CGImageRelease(texture->levels[i]);
    texture->count = 0;
    drop_vector(texture);
    texture->tree = tree;
    texture->width = width;
    texture->height = height;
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
HlPng hl_canvas_jpeg(HlCanvas canvas) { return encode_canvas(canvas, CFSTR("public.jpeg")); }

int64_t hl_png_size(HlPng data) { return CFDataGetLength(data); }
uint8_t hl_png_byte(HlPng data, int64_t index) {
    if (index < 0 || index >= CFDataGetLength(data)) return 0;
    return CFDataGetBytePtr(data)[index];
}
void hl_png_drop(HlPng data) { CFRelease(data); }

int32_t hl_canvas_alpha(HlCanvas canvas, int32_t x, int32_t y) {
    if ((size_t)x >= CGBitmapContextGetWidth(canvas) || (size_t)y >= CGBitmapContextGetHeight(canvas)) return -1;
    const uint8_t *pixels = CGBitmapContextGetData(canvas);
    return pixels[y * CGBitmapContextGetBytesPerRow(canvas) + (size_t)x * 4 + 3];
}

void hl_canvas_scale(HlCanvas canvas, double scale) {
    CGContextScaleCTM(canvas, scale, scale);
}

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

int64_t hl_image_drawn_at(HlImage image) {
    return ((Texture *)image)->drawn_at;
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

void hl_canvas_clear(HlCanvas canvas, double w, double h) {
    CGContextClearRect(canvas, CGRectMake(0, 0, w, h));
}

bool hl_image_same(HlImage first, HlImage second) { return first == second; }

void hl_canvas_repeat(HlCanvas canvas, HlImage image, double w, double h, double period) {
    Texture *texture = image;
    if (texture->tree || period <= 0) return;
    CGRect box = CGRectMake(w / 2, h / 2 - period, period, period);
    texture->drawn_at = frame_number;
    fractional_image(canvas, texture, CGContextConvertRectToDeviceSpace(canvas, box), false, false, true);
}
