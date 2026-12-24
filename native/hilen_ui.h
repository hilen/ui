#ifndef HILEN_UI_H
#define HILEN_UI_H
#include <hilen_gpu.h>

void hl_media_set(const char *title, const char *artist, const char *album, double duration);
void hl_media_playback(bool playing, double position);
void hl_media_command(int32_t kind, double position);
int32_t hl_media_next(void);
double hl_media_take(void);
bool hl_media_matches(const char *title, double duration, double position, bool playing);
void hl_media_clear(void);
bool hl_media_empty(void);
bool hl_screen_acquire(void);
void hl_screen_release(void);
bool hl_screen_awake(void);
void hl_screen_active(bool active);
typedef void *HlEditor;
HlEditor hl_editor_new(void);
const char *hl_editor_wrap(HlEditor handle, const char *message, int64_t room);
void hl_editor_drop(HlEditor handle);
const char *hl_editor_text(HlEditor handle, int64_t line);
int64_t hl_editor_info(HlEditor handle, int32_t key, int64_t line);
void hl_editor_action(HlEditor handle, const char *action, const char *value, int64_t start_line, int64_t start_byte, int64_t end_line, int64_t end_byte, int64_t argument);
void hl_editor_scope(HlEditor handle, int64_t start, int64_t end, bool comment);

typedef void *HlMarkdown;
HlMarkdown hl_md_new(const char *text, bool breaks, bool copy, bool hosts, const char *own, bool boxes);
int64_t hl_md_size(HlMarkdown doc);
int64_t hl_md_field(HlMarkdown doc, int64_t row, int64_t part, int32_t field);
const char *hl_md_text(HlMarkdown doc, int64_t row, int64_t part);
void hl_md_drop(HlMarkdown doc);

typedef void *HlSyntax;
HlSyntax hl_syntax_new(const char *name, bool file);
int64_t hl_syntax_parse(HlSyntax syntax, const char *code);
int64_t hl_syntax_part(HlSyntax syntax, int64_t index, int32_t field);
void hl_syntax_drop(HlSyntax syntax);

typedef void *HlCanvas;
#if defined(__linux__) && !defined(__ANDROID__)
bool hl_ui_resize_preview(HlWindow window, bool enabled);
bool hl_ui_wait_input(int32_t milliseconds);
#else
static inline bool hl_ui_resize_preview(HlWindow window, bool enabled) { return false; }
static inline bool hl_ui_wait_input(int32_t milliseconds) { return false; }
#endif
HlCanvas hl_canvas_new(int32_t width, int32_t height, float w, float h);
void hl_canvas_drop(HlCanvas canvas);
void hl_canvas_clip(HlCanvas canvas, float x, float y, float w, float h);
void hl_canvas_scale(HlCanvas canvas, float scale);
void hl_canvas_translate(HlCanvas canvas, float x, float y);
void hl_canvas_vertex(HlCanvas canvas, float x, float y, bool first);
typedef void *HlPathRamp;
HlPathRamp hl_ramp_new(int64_t count);
void hl_ramp_stop(HlPathRamp handle, float at, float r, float g, float b, float a);
void hl_ramp_draw(HlCanvas canvas, HlPathRamp handle, int32_t kind, float x, float y, float u, float v, float grain, float width, int32_t cap, int32_t join, bool even_odd);
void hl_path_curve(HlCanvas canvas, float x1, float y1, float x2, float y2, float x, float y);
void hl_path_circle(HlCanvas canvas, float x, float y, float radius);
void hl_path_close(HlCanvas canvas);
void hl_path_finish(HlCanvas canvas, float width, int32_t cap, int32_t join, bool even_odd, float r, float g, float b, float alpha);
void hl_canvas_polygon(HlCanvas canvas, float r, float g, float b, float alpha);
void hl_exclude_shadow(HlCanvas canvas, float x, float y, float w, float h, float radius, float blur, float alpha);
void hl_canvas_shadow(HlCanvas canvas, float w, float h, float radius, float dx, float dy,
                      float blur, float r, float g, float b, float alpha);
void hl_canvas_shape(HlCanvas ctx, float w, float h, float tl, float tr, float bl, float br,
                     float border, float r, float g, float b, float alpha);
void hl_canvas_gradient(HlCanvas ctx, float w, float h, float r, float g, float b, float a,
                        float r2, float g2, float b2, float a2, float angle, bool radial,
                        float x, float y, float stop);
void hl_canvas_opacity(HlCanvas canvas, float opacity, bool group);
void hl_canvas_end_group(HlCanvas canvas);
void hl_canvas_blur(HlCanvas canvas, float radius);
void hl_canvas_blur_in_frame(HlCanvas canvas, float radius, float r, float g, float b);
void hl_canvas_restore(HlCanvas canvas);
void hl_canvas_fill(HlCanvas canvas, float w, float h, float r, float g, float b, float alpha, bool precise);
void hl_canvas_text(HlCanvas canvas, const char *text, float size, float w, float h, bool button);
int32_t hl_canvas_present(HlCanvas canvas, HlSurface surface);
int32_t hl_canvas_rgb(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_canvas_stability(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_color_difference(int32_t a, int32_t b);
typedef const void *HlPng;
HlPng hl_canvas_encode(HlCanvas canvas);
HlPng hl_canvas_jpeg(HlCanvas canvas);
int64_t hl_png_size(HlPng data);
uint8_t hl_png_byte(HlPng data, int64_t index);
void hl_png_drop(HlPng data);
int32_t hl_canvas_alpha(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_canvas_extent(HlCanvas canvas, bool vertical);
void hl_canvas_clear(HlCanvas canvas, float w, float h);
bool hl_canvas_matches(HlCanvas first, HlCanvas second);
bool hl_canvas_png(HlCanvas canvas, const char *path, int32_t x, int32_t y);
const char *hl_preview_error(void);
bool hl_preview_probe(int32_t x, int32_t y, int32_t color);
bool hl_preview(HlCanvas canvas, const char *test, int32_t w, int32_t h, float x, float y, bool pause);
bool hl_defer_failure(void);
typedef void *HlImage;
typedef void *HlCamera;
HlCamera hl_camera_open(void);
HlImage hl_camera_next(HlCamera handle);
void hl_camera_drop(HlCamera handle);
const char *hl_camera_error(void);
typedef const void *HlVideo;
typedef void *HlPlayback;
HlPlayback hl_playback_new(double volume);
void hl_playback_drop(HlPlayback handle);
bool hl_playback_append(HlPlayback handle, HlVideo video, double start, double end);
bool hl_playback_start(HlPlayback handle);
double hl_playback_time(HlPlayback handle);
bool hl_image_same(HlImage first, HlImage second);
HlVideo hl_video_open(const char *path, int32_t track);
void hl_video_retain(HlVideo video);
void hl_video_drop(HlVideo video);
const char *hl_video_decoder(HlVideo video);
double hl_video_info(HlVideo video, int32_t field);
HlImage hl_video_frame(HlVideo video, int64_t index, int32_t width, int32_t height);
HlPng hl_picture_pack(HlCanvas canvas, bool qoi);
HlImage hl_picture_unpack(const uint8_t *bytes, size_t count, bool qoi);
HlImage hl_qr_image(const char *text);
bool hl_qr_matches(HlCanvas canvas, int32_t x, int32_t y, int32_t side, const char *text);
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
bool hl_image_set_svg(HlImage image, const uint8_t *bytes, size_t count);
void hl_image_retain(HlImage image);
void hl_image_drop(HlImage image);
int64_t hl_image_drawn_at(HlImage image);
int32_t hl_image_dimension(HlImage image, bool vertical);
void hl_canvas_cut(HlCanvas canvas, HlImage image, float w, float h, bool vertical,
                   float start, float end, bool flip_x, bool flip_y, bool nearest);
void hl_canvas_repeat(HlCanvas canvas, HlImage image, float w, float h, float period);
void hl_canvas_image(HlCanvas canvas, HlImage image, float w, float h, bool flip_x, bool flip_y, bool nearest, int32_t tint);
typedef void *HlRuns;
bool hl_font_fallback(const uint8_t *bytes, size_t count);
void hl_system_fallback(bool enabled);
bool hl_emoji_fallback(bool enabled);
const char *hl_font_info(const uint8_t *bytes, size_t count, const char *text, int64_t byte, int32_t field);
typedef void *HlMath;
float hl_math_ratio(const uint8_t *data, size_t count);
HlMath hl_math_new(const char *text, float size, bool display);
float hl_math_field(HlMath formula, int64_t index, int32_t field);
void hl_math_drop(HlMath formula);
void hl_runs_room(HlRuns runs, int64_t start, int64_t end, float width, float above, float below);
void hl_runs_glyph(HlRuns runs, int32_t glyph);
HlRuns hl_runs_new(bool grid, bool boxes, float darkening, bool emoji);
void hl_runs_add(HlRuns runs, int64_t start, int64_t end, const uint8_t *bytes, size_t count, float weight);
void hl_runs_drop(HlRuns runs);
float hl_text_metric(const char *value, const uint8_t *data, size_t count, float width, float size,
                      float inset, float tracking, float pitch, bool wrap, bool break_words, float weight, int32_t metric, HlRuns runs, int64_t byte);
void hl_canvas_type(HlCanvas canvas, const char *value, const uint8_t *data, size_t count, float w, float h,
                    float size, float inset, float tracking, float pitch, int32_t align, int32_t color,
                    bool top, bool wrap, bool break_words, float weight, int64_t start, int64_t end, HlRuns runs, int32_t pass, float spread);
double hl_monotonic(void);
typedef void *HlEvents;
HlEvents hl_events_new(HlWindow window);
#ifdef __wasm__
static inline bool hl_events_edit(HlEvents handle, bool enabled, int32_t x, int32_t y, int32_t height) { return true; }
#else
bool hl_events_edit(HlEvents handle, bool enabled, int32_t x, int32_t y, int32_t height);
#endif
void hl_events_drop(HlEvents handle);
int32_t hl_events_next(HlEvents handle);
float hl_events_coord(HlEvents events, bool y);
bool hl_events_modifier(HlEvents handle, int32_t key);
const char *hl_events_key(HlEvents handle, bool physical);
const char *hl_events_file(HlEvents handle);
const char *hl_events_pick(HlEvents handle);
bool hl_events_copy(HlEvents handle, const uint8_t *data, size_t count, bool image);
const char *hl_events_problem(void);
bool hl_events_cursor(HlEvents handle, int32_t icon);
bool hl_events_mouse(HlEvents handle, bool captured, bool hidden);
float hl_events_motion(HlEvents events, bool y);
typedef void *HlSurfaceScene;
HlSurfaceScene hl_surface_scene(int32_t w,int32_t h,float x,float y,float z,int64_t count,bool dark);
void hl_surface_vertex(HlSurfaceScene handle,int64_t i,float x,float y,float z,float nx,float ny,float nz,float r,float g,float b);
void hl_surface_triangle(HlSurfaceScene handle,int64_t i,int64_t j,int64_t k);
HlImage hl_surface_finish(HlSurfaceScene handle,bool dark);
typedef void *HlBatch;
int32_t hl_batch_capacity(void);
bool hl_batch_supports(int32_t count);
HlBatch hl_batch_new(int64_t count);
void hl_batch_rect(HlBatch handle,int64_t index,float x,float y,float w,float h,float r,float g,float b);
bool hl_batch_finish(HlBatch handle,HlCanvas ctx,int32_t count,bool triangle,float ax,float ay,float bx,float by,float cx,float cy,float r,float g,float b);
bool hl_canvas_near(HlCanvas a,HlCanvas b,int32_t tolerance);
#endif
