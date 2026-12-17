#ifndef HILEN_UI_H
#define HILEN_UI_H
#include <hilen_gpu.h>

typedef void *HlCanvas;
HlCanvas hl_canvas_new(int32_t width, int32_t height, double w, double h);
void hl_canvas_drop(HlCanvas canvas);
void hl_canvas_clip(HlCanvas canvas, double x, double y, double w, double h);
void hl_canvas_restore(HlCanvas canvas);
void hl_canvas_text(HlCanvas canvas, const char *text, double size, double w, double h, bool button);
int32_t hl_canvas_present(HlCanvas canvas, HlSurface surface);
#endif
