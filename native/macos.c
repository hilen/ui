#include "hilen_ui.h"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <stdlib.h>

__asm__(".linker_option \"-framework\", \"CoreText\"");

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

void hl_canvas_restore(HlCanvas canvas) {
    CGContextRestoreGState(canvas);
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
