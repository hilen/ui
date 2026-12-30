#ifndef HILEN_UI_H
#define HILEN_UI_H
#include <hilen_gpu.h>
typedef struct HlFolderDialog HlFolderDialog;
typedef HlFolderDialog* HlFolderHandle;
HlFolderDialog* hl_ui_folder_open(const char* title, const char* location);
bool hl_ui_folder_ready(HlFolderDialog* dialog);
const char* hl_ui_folder_path(HlFolderDialog* dialog);
void hl_ui_folder_release(HlFolderDialog* dialog);
const char* hl_ui_open_url(const char* url);
const char* hl_ui_open_sign_in_page(const char* url);
bool hl_ui_sign_in_page_dismissed(void);
void hl_ui_close_sign_in_page(void);

void hl_media_set(const char* title, const char* artist, const char* album, double duration);
void hl_media_playback(bool playing, double position);
void hl_media_command(int32_t kind, double position);
int32_t hl_media_next(void);
double hl_media_take(void);
bool hl_media_matches(const char* title, double duration, double position, bool playing);
void hl_media_clear(void);
bool hl_media_empty(void);
bool hl_screen_acquire(void);
void hl_screen_release(void);
bool hl_screen_awake(void);
void hl_screen_active(bool active);



typedef void* HlCanvas;
bool hl_ui_wait_input(int32_t milliseconds);
bool hl_ui_system_dark(void);
void hl_ui_wake(void);
int64_t hl_ui_thread(void);
#if defined(__linux__) && !defined(__ANDROID__)
bool hl_ui_resize_preview(HlWindow window, bool enabled);
#else
static inline bool hl_ui_resize_preview(HlWindow window, bool enabled) { return false; }
#endif
HlCanvas hl_canvas_new(int32_t width, int32_t height, float w, float h);
void hl_canvas_smooth(HlCanvas canvas, bool enabled);
void hl_canvas_drop(HlCanvas canvas);
void hl_canvas_clip(HlCanvas canvas, float x, float y, float w, float h);
float hl_canvas_origin(HlCanvas canvas, bool vertical);
float hl_canvas_density(HlCanvas canvas);
void hl_canvas_scale(HlCanvas canvas, float scale);
void hl_canvas_translate(HlCanvas canvas, float x, float y);
void hl_canvas_vertex(HlCanvas canvas, float x, float y, bool first);
typedef void* HlPathRamp;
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
void hl_canvas_text(HlCanvas canvas, const char* text, float size, float w, float h, bool button);
int32_t hl_canvas_present(HlCanvas canvas, HlSurface surface);
int32_t hl_canvas_rgb(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_canvas_stability(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_color_difference(int32_t a, int32_t b);
typedef const void* HlPng;
HlPng hl_canvas_encode(HlCanvas canvas);
int64_t hl_png_size(HlPng data);
uint8_t hl_png_byte(HlPng data, int64_t index);
void hl_png_drop(HlPng data);
int32_t hl_canvas_alpha(HlCanvas canvas, int32_t x, int32_t y);
int32_t hl_canvas_extent(HlCanvas canvas, bool vertical);
void hl_canvas_clear(HlCanvas canvas, float w, float h);
bool hl_canvas_matches(HlCanvas first, HlCanvas second);
bool hl_canvas_png(HlCanvas canvas, const char* path, int32_t x, int32_t y);
const char* hl_preview_error(void);
bool hl_preview_probe(int32_t x, int32_t y, int32_t color);
bool hl_preview(HlCanvas canvas, const char* test, int32_t w, int32_t h, float x, float y, bool pause);
bool hl_defer_failure(void);
typedef void* HlImage;
typedef void* HlDrawList;
typedef void* HlDrawPath;
HlDrawList hl_ui_list_new(HlDevice device);
HlDrawList hl_ui_list_new_samples(HlDevice device, uint32_t samples);
void hl_ui_list_drop(HlDrawList list);
bool hl_ui_list_begin(HlDrawList list, int32_t width, int32_t height, float w, float h);
void hl_ui_list_translate(HlDrawList list, float x, float y);
void hl_ui_list_scale(HlDrawList list, float scale);
void hl_ui_list_clip(HlDrawList list, float x, float y, float w, float h);
void hl_ui_list_opacity(HlDrawList list, float alpha);
void hl_ui_list_exclude_shadow(HlDrawList list, float x, float y, float w, float h,
                               float radius, float blur, float alpha);
void hl_ui_list_restore(HlDrawList list);
void hl_ui_list_require_software(HlDrawList list);
float hl_ui_list_origin(HlDrawList list, bool vertical);
float hl_ui_list_density(HlDrawList list);
void hl_ui_list_fill(HlDrawList list, float w, float h, float r, float g, float b, float a);
void hl_ui_list_shape(HlDrawList list, float w, float h, float tl, float tr, float bl, float br,
                      float border, float r, float g, float b, float a);
void hl_ui_list_gradient(HlDrawList list, float w, float h, float r, float g, float b, float a,
                         float r2, float g2, float b2, float a2, float angle, bool radial,
                         float x, float y, float stop);
void hl_ui_list_shadow(HlDrawList list, float w, float h, float radius, float dx, float dy, float blur,
                       float r, float g, float b, float alpha);
void hl_ui_list_image(HlDrawList list, HlImage image, float w, float h, bool flip_x, bool flip_y, int32_t tint);
int32_t hl_ui_list_present(HlDrawList list, HlSurface surface);
const char* hl_ui_list_error(HlDrawList list);
HlDrawPath hl_ui_path_new(void);
void hl_ui_path_drop(HlDrawPath path);
void hl_ui_path_move(HlDrawPath path, float x, float y);
void hl_ui_path_line(HlDrawPath path, float x, float y);
void hl_ui_path_curve(HlDrawPath path, float x1, float y1, float x2, float y2, float x, float y);
void hl_ui_path_circle(HlDrawPath path, float x, float y, float radius);
void hl_ui_path_close(HlDrawPath path);
void hl_ui_path_draw(HlDrawList list, HlDrawPath path, float width, int32_t cap, int32_t join, bool even_odd,
                     float r, float g, float b, float a);
typedef void* HlCamera;
HlCamera hl_camera_open(void);
HlImage hl_camera_next(HlCamera handle);
void hl_camera_drop(HlCamera handle);
const char* hl_camera_error(void);
typedef void* HlPlayback;
HlPlayback hl_playback_new(double volume);
void hl_playback_drop(HlPlayback handle);
bool hl_playback_append(HlPlayback handle, const uint8_t* pcm, size_t size, double start, double end);
bool hl_playback_start(HlPlayback handle);
double hl_playback_time(HlPlayback handle);
bool hl_image_same(HlImage first, HlImage second);
HlImage hl_image_new(const uint8_t* bytes, size_t count);
HlImage hl_image_raw(const uint8_t* bytes, size_t count, int32_t w, int32_t h);
HlImage hl_image_frame(const uint8_t* bytes, size_t count, int32_t w, int32_t h);
int64_t hl_render_frame(bool advance);
bool hl_image_cached(HlImage image, int32_t width, int32_t height);
bool hl_image_set_svg(HlImage image, const uint8_t* bytes, size_t count);
void hl_image_retain(HlImage image);
void hl_image_drop(HlImage image);
int64_t hl_image_drawn_at(HlImage image);
int32_t hl_image_dimension(HlImage image, bool vertical);
void hl_canvas_cut(HlCanvas canvas, HlImage image, float w, float h, bool vertical,
                   float start, float end, bool flip_x, bool flip_y, bool nearest);
void hl_canvas_repeat(HlCanvas canvas, HlImage image, float w, float h, float period);
void hl_canvas_image(HlCanvas canvas, HlImage image, float w, float h, bool flip_x, bool flip_y, bool nearest, int32_t tint);
double hl_monotonic(void);
typedef void* HlEvents;
HlEvents hl_events_new(HlWindow window);
bool hl_events_cover(HlEvents handle, int32_t x, int32_t y, int32_t width, int32_t height);
bool hl_events_icon(HlEvents handle, const uint8_t* png, size_t count);
#ifdef __wasm__
static inline bool hl_events_edit(HlEvents handle, bool enabled, int32_t x, int32_t y, int32_t height) { return true; }
#else
bool hl_events_edit(HlEvents handle, bool enabled, int32_t x, int32_t y, int32_t height);
#endif
void hl_events_drop(HlEvents handle);
int32_t hl_events_next(HlEvents handle);
float hl_events_coord(HlEvents events, bool y);
#if defined(__APPLE__)
double hl_events_scroll_time(HlEvents handle);
#else
static inline double hl_events_scroll_time(HlEvents handle) { return 0; }
#endif
bool hl_events_modifier(HlEvents handle, int32_t key);
const char* hl_events_key(HlEvents handle, bool physical);
const char* hl_events_file(HlEvents handle);
const char* hl_events_pick(HlEvents handle);
bool hl_events_copy(HlEvents handle, const uint8_t* data, size_t count, bool image);
const char* hl_events_problem(void);
bool hl_events_set_title(HlEvents handle, const char* title);
const char* hl_events_title(HlEvents handle);
bool hl_events_cursor(HlEvents handle, int32_t icon);
bool hl_events_mouse(HlEvents handle, bool captured, bool hidden);
float hl_events_motion(HlEvents events, bool y);
typedef void* HlSurfaceScene;
HlSurfaceScene hl_surface_scene(int32_t w,int32_t h,float x,float y,float z,int64_t count,bool dark);
void hl_surface_vertex(HlSurfaceScene handle,int64_t i,float x,float y,float z,float nx,float ny,float nz,float r,float g,float b);
void hl_surface_triangle(HlSurfaceScene handle,int64_t i,int64_t j,int64_t k);
HlImage hl_surface_finish(HlSurfaceScene handle,bool dark);
typedef void* HlBatch;
int32_t hl_batch_capacity(void);
bool hl_batch_supports(int32_t count);
HlBatch hl_batch_new(int64_t count);
void hl_batch_rect(HlBatch handle,int64_t index,float x,float y,float w,float h,float r,float g,float b);
bool hl_batch_finish(HlBatch handle,HlCanvas ctx,int32_t count,bool triangle,float ax,float ay,float bx,float by,float cx,float cy,float r,float g,float b);
bool hl_canvas_near(HlCanvas a,HlCanvas b,int32_t tolerance);
#endif
