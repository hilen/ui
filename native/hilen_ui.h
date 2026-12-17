#ifndef HILEN_UI_H
#define HILEN_UI_H
#include <hilen_gpu.h>

typedef void *HlCanvas;
HlCanvas hl_canvas_new(int32_t width, int32_t height, double w, double h);
void hl_canvas_drop(HlCanvas canvas);
void hl_canvas_clip(HlCanvas canvas, double x, double y, double w, double h);
void hl_canvas_translate(HlCanvas canvas, double x, double y);
void hl_canvas_vertex(HlCanvas canvas, double x, double y, bool first);
void hl_canvas_polygon(HlCanvas canvas, double r, double g, double b, double alpha);
void hl_canvas_shadow(HlCanvas canvas, double w, double h, double radius, double dx, double dy,
                      double blur, double r, double g, double b, double alpha);
void hl_canvas_shape(HlCanvas ctx, double w, double h, double tl, double tr, double bl, double br,
                     double border, double r, double g, double b, double alpha);
void hl_canvas_gradient(HlCanvas ctx, double w, double h, double r, double g, double b, double a,
                        double r2, double g2, double b2, double a2, double angle, bool radial,
                        double x, double y, double stop);
void hl_canvas_opacity(HlCanvas canvas, double opacity, bool group);
void hl_canvas_end_group(HlCanvas canvas);
void hl_canvas_blur(HlCanvas canvas, double radius);
void hl_canvas_restore(HlCanvas canvas);
void hl_canvas_fill(HlCanvas canvas, double w, double h, double r, double g, double b, double alpha, bool precise);
void hl_canvas_text(HlCanvas canvas, const char *text, double size, double w, double h, bool button);
int32_t hl_canvas_present(HlCanvas canvas, HlSurface surface);
int32_t hl_canvas_rgb(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_canvas_stability(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_color_difference(int32_t a, int32_t b);
bool hl_canvas_png(HlCanvas canvas, const char *path, int32_t x, int32_t y);
const char *hl_preview_error(void);
bool hl_preview(HlCanvas canvas, const char *test, int32_t w, int32_t h, double x, double y, bool pause);
bool hl_defer_failure(void);
typedef void *HlImage;
typedef void *HlFrames;
HlFrames hl_frames_new(const uint8_t *bytes, size_t count);
void hl_frames_drop(HlFrames frames);
int64_t hl_frames_count(HlFrames frames);
double hl_frame_delay(HlFrames frames, int64_t index);
HlImage hl_frame_image(HlFrames frames, int64_t index);
HlImage hl_image_new(const uint8_t *bytes, size_t count);
HlImage hl_image_raw(const uint8_t *bytes, size_t count, int32_t w, int32_t h);
int64_t hl_render_frame(bool advance);
bool hl_image_cached(HlImage image, int32_t width, int32_t height);
void hl_image_retain(HlImage image);
void hl_image_drop(HlImage image);
int32_t hl_image_dimension(HlImage image, bool vertical);
void hl_canvas_cut(HlCanvas canvas, HlImage image, double w, double h, bool vertical,
                   double start, double end, bool flip_x, bool flip_y, bool nearest);
void hl_canvas_image(HlCanvas canvas, HlImage image, double w, double h, bool flip_x, bool flip_y, bool nearest, int32_t tint);
typedef void *HlRuns;
bool hl_font_fallback(const uint8_t *bytes, size_t count);
void hl_system_fallback(bool enabled);
bool hl_emoji_fallback(bool enabled);
const char *hl_font_info(const uint8_t *bytes, size_t count, const char *text, int64_t byte, int32_t field);
HlRuns hl_runs_new(bool grid, double darkening, bool emoji);
void hl_runs_add(HlRuns runs, int64_t start, int64_t end, const uint8_t *bytes, size_t count, double weight);
void hl_runs_drop(HlRuns runs);
double hl_text_metric(const char *value, const uint8_t *data, size_t count, double width, double size,
                      double inset, double tracking, double pitch, bool wrap, bool break_words, double weight, int32_t metric, HlRuns runs, int64_t byte);
void hl_canvas_type(HlCanvas canvas, const char *value, const uint8_t *data, size_t count, double w, double h,
                    double size, double inset, double tracking, double pitch, int32_t align, int32_t color,
                    bool top, bool wrap, bool break_words, double weight, int64_t start, int64_t end, HlRuns runs, int32_t pass, double spread);
double hl_monotonic(void);
typedef void *HlEvents;
HlEvents hl_events_new(HlWindow window);
void hl_events_drop(HlEvents handle);
int32_t hl_events_next(HlEvents handle);
double hl_events_coord(HlEvents events, bool y);
bool hl_events_modifier(HlEvents handle, int32_t key);
const char *hl_events_key(HlEvents handle, bool physical);
bool hl_events_cursor(HlEvents handle, int32_t icon);
bool hl_events_mouse(HlEvents handle, bool captured, bool hidden);
double hl_events_motion(HlEvents events, bool y);
#endif
