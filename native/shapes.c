#include "hilen_ui.h"
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdlib.h>

void hl_canvas_opacity(HlCanvas canvas, double opacity, bool group) {
    CGContextSetAlpha(canvas, opacity);
    if (group) CGContextBeginTransparencyLayer(canvas, NULL);
}

void hl_canvas_end_group(HlCanvas canvas) {
    CGContextEndTransparencyLayer(canvas);
}

static void box_path(CGContextRef ctx, double w, double h, double inset,
                     double tl, double tr, double bl, double br) {
    double x = w - inset, y = h - inset;
    double limit = fmin(w, h) / 2 - inset;
    if (limit <= 0) return;
    tl = fmax(0, fmin(limit, tl - inset));
    tr = fmax(0, fmin(limit, tr - inset));
    bl = fmax(0, fmin(limit, bl - inset));
    br = fmax(0, fmin(limit, br - inset));
    CGContextMoveToPoint(ctx, w / 2, inset);
    CGContextAddArcToPoint(ctx, x, inset, x, y, tr);
    CGContextAddArcToPoint(ctx, x, y, inset, y, br);
    CGContextAddArcToPoint(ctx, inset, y, inset, inset, bl);
    CGContextAddArcToPoint(ctx, inset, inset, x, inset, tl);
    CGContextClosePath(ctx);
}

void hl_canvas_shape(HlCanvas ctx, double w, double h, double tl, double tr, double bl, double br,
                     double border, double r, double g, double b, double alpha) {
    if (tl > 0 || tr > 0 || bl > 0 || br > 0) {
        box_path(ctx, w, h, 0, tl, tr, bl, br);
        CGContextClip(ctx);
    }
    if (border <= 0 || alpha <= 0) return;
    CGContextSetRGBFillColor(ctx, r, g, b, alpha);
    CGContextAddRect(ctx, CGRectMake(0, 0, w, h));
    box_path(ctx, w, h, border, tl, tr, bl, br);
    CGContextEOFillPath(ctx);
    if (2 * border >= fmin(w, h)) {
        CGContextClipToRect(ctx, CGRectZero);
    } else {
        box_path(ctx, w, h, border, tl, tr, bl, br);
        CGContextClip(ctx);
    }
}

void hl_canvas_gradient(HlCanvas ctx, double w, double h, double r, double g, double b, double a,
                        double r2, double g2, double b2, double a2, double angle, bool radial,
                        double x, double y, double stop) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (a == 0) { r = r2; g = g2; b = b2; }
    if (a2 == 0) { r2 = r; g2 = g; b2 = b; }
    CGFloat components[] = {r, g, b, a, r2, g2, b2, a2};
    CGGradientRef gradient = CGGradientCreateWithColorComponents(space, components, NULL, 2);
    CGColorSpaceRelease(space);
    if (!gradient) return;
    CGContextSaveGState(ctx);
    CGContextClipToRect(ctx, CGRectMake(0, 0, w, h));
    stop = fmax(0.001, stop);
    if (radial) {
        CGContextTranslateCTM(ctx, w * x, h * y);
        CGContextScaleCTM(ctx, w * fmax(x, 1 - x), h * fmax(y, 1 - y));
        CGContextDrawRadialGradient(ctx, gradient, CGPointZero, 0, CGPointZero, sqrt(2) * stop,
                                    kCGGradientDrawsAfterEndLocation);
    } else {
        double radians = angle * acos(-1) / 180;
        double dx = sin(radians), dy = -cos(radians);
        double length = w * fabs(dx) + h * fabs(dy);
        CGPoint start = CGPointMake((w - dx * length) / 2, (h - dy * length) / 2);
        CGPoint end = CGPointMake(start.x + dx * length * stop, start.y + dy * length * stop);
        CGContextDrawLinearGradient(ctx, gradient, start, end, kCGGradientDrawsAfterEndLocation);
    }
    CGContextRestoreGState(ctx);
    CGGradientRelease(gradient);
}

void hl_canvas_vertex(HlCanvas canvas, double x, double y, bool first) {
    if (first) CGContextMoveToPoint(canvas, x, y);
    else CGContextAddLineToPoint(canvas, x, y);
}

void hl_canvas_polygon(HlCanvas canvas, double r, double g, double b, double alpha) {
    CGContextSetRGBFillColor(canvas, r, g, b, alpha);
    CGContextFillPath(canvas);
}

void hl_exclude_shadow(HlCanvas canvas, double x, double y, double w, double h, double radius, double blur, double alpha) {
    CGContextSaveGState(canvas);
    if (alpha < 0.004 || blur <= 0) return;
    // The shadow writes depth wherever the shader keeps its fragment.
    double edge = blur * (2 * sin(asin(1 - 0.008 / alpha) / 3));
    CGRect outer = CGContextGetClipBoundingBox(canvas);
    CGRect inner = CGRectInset(CGRectMake(x, y, w, h), -edge, -edge);
    if (!CGRectIntersectsRect(outer, inner)) return;
    CGPathRef path = CGPathCreateWithRoundedRect(inner, radius + edge, radius + edge, NULL);
    CGContextAddRect(canvas, outer);
    CGContextAddPath(canvas, path);
    CGContextEOClip(canvas);
    CGPathRelease(path);
}

void hl_canvas_shadow(HlCanvas canvas, double w, double h, double radius, double dx, double dy,
                      double blur, double r, double g, double b, double alpha) {
    if (blur <= 0 || alpha <= 0) return;
    double scale = fabs(CGContextGetCTM(canvas).a);
    CGRect area = CGRectMake(dx - blur, dy - blur, w + 2 * blur, h + 2 * blur);
    area = CGRectIntersection(area, CGContextGetClipBoundingBox(canvas));
    if (CGRectIsEmpty(area)) return;
    int width = ceil(area.size.width * scale), height = ceil(area.size.height * scale);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef layer = CGBitmapContextCreate(NULL, width, height, 8, 0, space, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    if (!layer) return;
    uint8_t *pixels = CGBitmapContextGetData(layer);
    size_t stride = CGBitmapContextGetBytesPerRow(layer);
    for (int y = 0; y < height; y++) {
        double qy = fabs(area.origin.y + (y + 0.5) / scale - dy - h / 2) - h / 2 + radius;
        for (int x = 0; x < width; x++) {
            double qx = fabs(area.origin.x + (x + 0.5) / scale - dx - w / 2) - w / 2 + radius;
            double distance = hypot(fmax(qx, 0), fmax(qy, 0)) + fmin(fmax(qx, qy), 0) - radius;
            double t = fmax(0, fmin(1, (blur - distance) / (2 * blur)));
            double a = 255 * alpha * t * t * (3 - 2 * t);
            uint8_t *p = pixels + y * stride + 4 * x;
            p[0] = lround(r * a);
            p[1] = lround(g * a);
            p[2] = lround(b * a);
            p[3] = lround(a);
        }
    }
    CGImageRef image = CGBitmapContextCreateImage(layer);
    CGContextRelease(layer);
    if (!image) return;
    CGContextSaveGState(canvas);
    CGContextAddRect(canvas, CGContextGetClipBoundingBox(canvas));
    box_path(canvas, w, h, 0, radius, radius, radius, radius);
    CGContextEOClip(canvas);
    CGContextTranslateCTM(canvas, area.origin.x, CGRectGetMaxY(area));
    CGContextScaleCTM(canvas, 1, -1);
    CGContextDrawImage(canvas, CGRectMake(0, 0, area.size.width, area.size.height), image);
    CGContextRestoreGState(canvas);
    CGImageRelease(image);
}

void hl_path_curve(HlCanvas canvas, double x1, double y1, double x2, double y2, double x, double y) {
    CGContextAddCurveToPoint(canvas, x1, y1, x2, y2, x, y);
}

void hl_path_circle(HlCanvas canvas, double x, double y, double radius) {
    CGContextAddEllipseInRect(canvas, CGRectMake(x - radius, y - radius, radius * 2, radius * 2));
}

void hl_path_close(HlCanvas canvas) {
    CGContextClosePath(canvas);
}

static bool stroke_samples(CGContextRef canvas, double r, double g, double b, double alpha) {
    CGPathRef outline = CGContextCopyPath(canvas);
    if (!outline) return false;
    CGRect box = CGRectIntersection(CGPathGetBoundingBox(outline), CGContextGetClipBoundingBox(canvas));
    CGRect device = CGRectIntegral(CGContextConvertRectToDeviceSpace(canvas, box));
    if (CGRectIsEmpty(device) || device.size.width * device.size.height > 4194304) {
        CGPathRelease(outline);
        return false;
    }
    box = CGContextConvertRectToUserSpace(canvas, device);
    size_t w = device.size.width, h = device.size.height;
    CGContextRef samples = CGBitmapContextCreate(NULL, 4 * w, 4 * h, 8, 4 * w, NULL, kCGImageAlphaOnly);
    if (!samples) {
        CGPathRelease(outline);
        return false;
    }
    CGContextSetShouldAntialias(samples, false);
    CGContextScaleCTM(samples, 4 * w / box.size.width, 4 * h / box.size.height);
    CGContextTranslateCTM(samples, -box.origin.x, -box.origin.y);
    CGContextAddPath(samples, outline);
    CGPathRelease(outline);
    CGContextFillPath(samples);
    uint8_t *pixels = CGBitmapContextGetData(samples);
    for (size_t j = 0; j < h; j++) {
        for (size_t i = 0; i < w; i++) {
            // Resolve the four rotated sample positions in each device pixel.
            uint8_t *p = pixels + 16 * w * j + 4 * i;
            pixels[j * w + i] = (p[2] + p[4 * w] + p[8 * w + 3] + p[12 * w + 1] + 2) / 4;
        }
    }
    CGContextRef mask = CGBitmapContextCreate(pixels, w, h, 8, w, NULL, kCGImageAlphaOnly);
    CGImageRef image = mask ? CGBitmapContextCreateImage(mask) : NULL;
    if (mask) CGContextRelease(mask);
    if (image) {
        CGContextBeginPath(canvas);
        CGContextClipToMask(canvas, box, image);
        CGContextSetRGBFillColor(canvas, r, g, b, alpha);
        CGContextFillRect(canvas, box);
        CGImageRelease(image);
    }
    CGContextRelease(samples);
    return image != NULL;
}

void hl_path_finish(HlCanvas canvas, double width, int32_t cap, int32_t join, bool even_odd,
                    double r, double g, double b, double alpha) {
    CGContextSaveGState(canvas);
    if (width > 0) {
        CGContextSetLineWidth(canvas, width);
        CGContextSetLineCap(canvas, cap);
        CGContextSetLineJoin(canvas, join);
        CGContextReplacePathWithStrokedPath(canvas);
        if (!stroke_samples(canvas, r, g, b, alpha)) {
            CGContextSetRGBFillColor(canvas, r, g, b, alpha);
            CGContextFillPath(canvas);
        }
    } else {
        CGContextSetRGBFillColor(canvas, r, g, b, alpha);
        if (even_odd) CGContextEOFillPath(canvas);
        else CGContextFillPath(canvas);
    }
    CGContextRestoreGState(canvas);
}

typedef struct {
    double at, rgba[4];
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

void hl_ramp_stop(HlPathRamp handle, double at, double r, double g, double b, double a) {
    PathRamp *ramp = handle;
    if (!ramp || ramp->count == ramp->capacity) return;
    ramp->stops[ramp->count++] = (PaintStop){at, {r * a, g * a, b * a, a}};
}

static uint32_t grain_hash(uint32_t input) {
    uint32_t state = input * 747796405u + 2891336453u;
    uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

static void sample_ramp(PathRamp *ramp, double t, double light, uint8_t *pixel) {
    int i = 1;
    while (i + 1 < ramp->count && t > ramp->stops[i].at) i++;
    PaintStop *a = &ramp->stops[i - 1], *b = &ramp->stops[i];
    double k = fmin(1, fmax(0, (t - a->at) / fmax(0.0001, b->at - a->at)));
    for (int c = 3; c >= 0; c--) {
        double value = a->rgba[c] * (1 - k) + b->rgba[c] * k;
        pixel[c] = lround(fmax(0, fmin(c == 3 ? 255 : pixel[3], 255 * value * (c == 3 ? 1 : light))));
    }
}

void hl_ramp_draw(HlCanvas canvas, HlPathRamp handle, int32_t kind, double x, double y, double u, double v,
                  double grain, double width, int32_t cap, int32_t join, bool even_odd) {
    PathRamp *ramp = handle;
    CGContextSaveGState(canvas);
    if (width > 0) {
        CGContextSetLineWidth(canvas, width);
        CGContextSetLineCap(canvas, cap);
        CGContextSetLineJoin(canvas, join);
        CGContextReplacePathWithStrokedPath(canvas);
    }
    if (even_odd) CGContextEOClip(canvas);
    else CGContextClip(canvas);
    CGRect box = CGContextGetClipBoundingBox(canvas);
    CGRect device = CGRectIntegral(CGContextConvertRectToDeviceSpace(canvas, box));
    if (ramp && ramp->count >= 2 && !CGRectIsEmpty(device) && device.size.width * device.size.height <= 67108864) {
        int w = device.size.width, h = device.size.height;
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef bitmap = CGBitmapContextCreate(NULL, w, h, 8, 4 * w, space, kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(space);
        if (bitmap) {
            uint8_t *pixels = CGBitmapContextGetData(bitmap);
            double ax = u - x, ay = v - y;
            for (int j = 0; j < h; j++) {
                for (int i = 0; i < w; i++) {
                    double px = box.origin.x + (i + 0.5) * box.size.width / w;
                    double py = box.origin.y + (j + 0.5) * box.size.height / h;
                    double dx = px - x, dy = py - y, t;
                    int32_t sx = floor(px * 4), sy = floor(py * 4);
                    if (kind == 2) {
                        double angle = atan2(dy, dx);
                        double turns = angle * u / (2 * M_PI);
                        t = fabs((turns - floor(turns)) * 2 - 1);
                        sx = floor(angle * 1000);
                        sy = 0;
                    } else if (kind == 1) {
                        t = hypot(dx, dy) / fmax(u, 1e-9);
                    } else {
                        t = (dx * ax + dy * ay) / fmax(ax * ax + ay * ay, 1e-9);
                    }
                    double noise = (grain_hash(sx ^ grain_hash(sy)) & 65535) / 65535.0 - 0.5;
                    sample_ramp(ramp, t, 1 + noise * grain, pixels + 4 * (j * w + i));
                }
            }
            CGImageRef image = CGBitmapContextCreateImage(bitmap);
            if (image) {
                CGContextTranslateCTM(canvas, box.origin.x, CGRectGetMaxY(box));
                CGContextScaleCTM(canvas, 1, -1);
                CGContextDrawImage(canvas, CGRectMake(0, 0, box.size.width, box.size.height), image);
                CGImageRelease(image);
            }
            CGContextRelease(bitmap);
        }
    }
    CGContextRestoreGState(canvas);
    free(ramp);
}
