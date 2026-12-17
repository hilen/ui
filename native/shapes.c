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
