#define _POSIX_C_SOURCE 200809L
#include "pixels.h"
#include "svg.h"
#include "typeset.h"
#include <cairo.h>
#include <SDL3/SDL.h>
#include <hilen_window_linux.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

bool hl_ui_resize_preview(HlWindow window, bool enabled) {
    return hl_window_resize_preview(window, enabled);
}

bool hl_ui_wait_input(int32_t milliseconds) {
    SDL_WaitEventTimeout(NULL, milliseconds);
    return true;
}

static cairo_surface_t *bitmap(int w, int h) {
    if (w <= 0 || h <= 0) return NULL;
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (!cairo_surface_status(s)) return s;
    cairo_surface_destroy(s);
    return NULL;
}

size_t hl_pixels_width(HlCanvas c) { return cairo_image_surface_get_width(cairo_get_target(c)); }
size_t hl_pixels_height(HlCanvas c) { return cairo_image_surface_get_height(cairo_get_target(c)); }
size_t hl_pixels_stride(HlCanvas c) { return cairo_image_surface_get_stride(cairo_get_target(c)); }
const uint8_t *hl_pixels_data(HlCanvas c) {
    cairo_surface_t *s = cairo_get_target(c);
    cairo_surface_flush(s);
    return cairo_image_surface_get_data(s);
}

HlCanvas hl_canvas_new(int32_t width, int32_t height, float w, float h) {
    if (!(w > 0 && h > 0)) return NULL;
    cairo_surface_t *s = bitmap(width, height);
    if (!s) return NULL;
    cairo_t *c = cairo_create(s);
    cairo_surface_destroy(s);
    cairo_scale(c, width / w, height / h);
    cairo_set_source_rgb(c, .96, .96, .99);
    cairo_paint(c);
    if (!cairo_status(c)) return c;
    cairo_destroy(c);
    return NULL;
}

void hl_canvas_drop(HlCanvas c) { cairo_destroy(c); }
int32_t hl_canvas_extent(HlCanvas c, bool vertical) { return vertical ? hl_pixels_height(c) : hl_pixels_width(c); }
int32_t hl_canvas_present(HlCanvas c, HlSurface surface) {
    return hl_gpu_present_bgra(surface, hl_pixels_data(c), hl_pixels_stride(c) * hl_pixels_height(c),
                               hl_pixels_width(c), hl_pixels_height(c));
}

static const uint8_t *pixel(HlCanvas c, int x, int y) {
    if ((size_t)x >= hl_pixels_width(c) || (size_t)y >= hl_pixels_height(c)) return NULL;
    return hl_pixels_data(c) + y * hl_pixels_stride(c) + 4 * x;
}

int32_t hl_canvas_rgb(HlCanvas c, int32_t x, int32_t y) {
    const uint8_t *p = pixel(c, x, y);
    return p ? (p[2] << 16) | (p[1] << 8) | p[0] : -1;
}

int32_t hl_canvas_alpha(HlCanvas c, int32_t x, int32_t y) {
    const uint8_t *p = pixel(c, x, y);
    return p ? p[3] : -1;
}

double hl_monotonic(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

typedef struct Bytes {
    uint8_t *data;
    size_t size;
    size_t offset;
} Bytes;

static cairo_status_t append(void *ctx, const uint8_t *src, unsigned len) {
    Bytes *b = ctx;
    if (len > SIZE_MAX - b->size) return CAIRO_STATUS_NO_MEMORY;
    uint8_t *p = realloc(b->data, b->size + len);
    if (!p) return CAIRO_STATUS_NO_MEMORY;
    memcpy(p + b->size, src, len);
    b->data = p;
    b->size += len;
    return CAIRO_STATUS_SUCCESS;
}

HlPng hl_png_copy(const uint8_t *src, size_t count) {
    Bytes *b = calloc(1, sizeof(*b));
    if (!b || count > UINT32_MAX || append(b, src, count)) {
        free(b);
        return NULL;
    }
    return b;
}

int64_t hl_png_size(HlPng handle) { return ((const Bytes *)handle)->size; }
const uint8_t *hl_png_bytes(HlPng handle) { return ((const Bytes *)handle)->data; }
uint8_t hl_png_byte(HlPng handle, int64_t i) {
    return i >= 0 && i < hl_png_size(handle) ? hl_png_bytes(handle)[i] : 0;
}
void hl_png_drop(HlPng handle) {
    free(((const Bytes *)handle)->data);
    free((void *)handle);
}

HlPng hl_canvas_encode(HlCanvas c) {
    Bytes *b = calloc(1, sizeof(*b));
    if (b && cairo_surface_write_to_png_stream(cairo_get_target(c), append, b)) {
        hl_png_drop(b);
        return NULL;
    }
    return b;
}

bool hl_canvas_png(HlCanvas c, const char *path, int32_t x, int32_t y) {
    if (x < 0 || y < 0) return !cairo_surface_write_to_png(cairo_get_target(c), path);
    cairo_surface_t *s = bitmap(hl_pixels_width(c), hl_pixels_height(c));
    if (!s) return false;
    cairo_t *copy = cairo_create(s);
    cairo_set_source_surface(copy, cairo_get_target(c), 0, 0);
    cairo_paint(copy);
    cairo_set_source_rgb(copy, 1, 0, 0);
    cairo_arc(copy, x + .5, y + .5, 8, 0, 2 * acos(-1));
    cairo_stroke(copy);
    bool ok = !cairo_surface_write_to_png(s, path);
    cairo_destroy(copy);
    cairo_surface_destroy(s);
    return ok;
}

static cairo_status_t read_png(void *ctx, uint8_t *dst, unsigned len) {
    Bytes *b = ctx;
    if (len > b->size - b->offset) return CAIRO_STATUS_READ_ERROR;
    memcpy(dst, b->data + b->offset, len);
    b->offset += len;
    return CAIRO_STATUS_SUCCESS;
}

static void rgba(cairo_surface_t *s, const uint8_t *src, bool premultiplied) {
    uint8_t *p = cairo_image_surface_get_data(s);
    size_t n = (size_t)cairo_image_surface_get_width(s) * cairo_image_surface_get_height(s);
    for (size_t i = 0; i < n; i++, p += 4, src += 4) {
        unsigned a = premultiplied ? 255 : src[3];
        uint8_t red = src[0];
        p[0] = (src[2] * a + 127) / 255;
        p[1] = (src[1] * a + 127) / 255;
        p[2] = (red * a + 127) / 255;
        p[3] = src[3];
    }
    cairo_surface_mark_dirty(s);
}

HlImage hl_image_raw(const uint8_t *bytes, size_t count, int32_t w, int32_t h) {
    if (w <= 0 || h <= 0 || count != (size_t)w * h * 4) return NULL;
    cairo_surface_t *s = bitmap(w, h);
    if (s) rgba(s, bytes, false);
    return s;
}
HlImage hl_video_rgba(const uint8_t *bytes, size_t count, int32_t w, int32_t h) {
    return hl_image_raw(bytes, count, w, h);
}

typedef struct ImageData {
    void *tree;
    uint32_t width, height;
    int64_t drawn;
    cairo_surface_t *raster;
} ImageData;

static cairo_user_data_key_t metadata;
static int64_t frame;

static void release_image(void *ptr) {
    ImageData *data = ptr;
    if (data->tree) hl_svg_drop(data->tree);
    if (data->raster) cairo_surface_destroy(data->raster);
    free(data);
}

static ImageData *image_data(cairo_surface_t *image) {
    ImageData *data = cairo_surface_get_user_data(image, &metadata);
    if (data) return data;
    data = calloc(1, sizeof(*data));
    if (!data) return NULL;
    data->width = cairo_image_surface_get_width(image);
    data->height = cairo_image_surface_get_height(image);
    if (cairo_surface_set_user_data(image, &metadata, data, release_image)) {
        free(data);
        return NULL;
    }
    return data;
}

bool hl_image_set_svg(HlImage image, const uint8_t *bytes, size_t count) {
    ImageData *data = image_data(image);
    if (!data || !count) return false;
    uint32_t w, h;
    void *tree = hl_svg_parse(bytes, count, &w, &h);
    if (!tree) return false;
    if (data->tree) hl_svg_drop(data->tree);
    if (data->raster) cairo_surface_destroy(data->raster);
    *data = (ImageData){.tree = tree, .width = w, .height = h};
    return true;
}

int64_t hl_image_drawn_at(HlImage image) {
    ImageData *data = image_data(image);
    return data ? data->drawn : 0;
}

bool hl_image_cached(HlImage image, int32_t w, int32_t h) {
    ImageData *data = image_data(image);
    return data && data->raster && frame - data->drawn <= 60 &&
        cairo_image_surface_get_width(data->raster) == w && cairo_image_surface_get_height(data->raster) == h;
}

HlImage hl_image_new(const uint8_t *bytes, size_t count) {
    if (count >= 2 && bytes[0] == 255 && bytes[1] == 216) return hl_jpeg_decode(bytes, count);
    if (count >= 6 && !memcmp(bytes, "GIF8", 4)) {
        HlFrames frames = hl_frames_new(bytes, count);
        if (!frames) return NULL;
        HlImage first = hl_frame_image(frames, 0);
        hl_frames_drop(frames);
        return first;
    }
    if (count >= 8 && !memcmp(bytes, "\x89PNG\r\n\x1a\n", 8)) {
        Bytes source = {(uint8_t *)bytes, count, 0};
        cairo_surface_t *s = cairo_image_surface_create_from_png_stream(read_png, &source);
        if (!cairo_surface_status(s)) return s;
        cairo_surface_destroy(s);
        return NULL;
    }
    if (!count) return NULL;
    cairo_surface_t *image = bitmap(1, 1);
    if (!image || hl_image_set_svg(image, bytes, count)) return image;
    cairo_surface_destroy(image);
    return NULL;
}

static cairo_surface_t *rasterize(ImageData *data, int w, int h) {
    if (w < 1 || h < 1 || (size_t)w * h > 67108864) return NULL;
    cairo_surface_t *s = bitmap(w, h);
    if (s) {
        uint8_t *p = cairo_image_surface_get_data(s);
        if (hl_svg_render(data->tree, p, (size_t)w * h * 4, w, h)) rgba(s, p, true);
        else { cairo_surface_destroy(s); s = NULL; }
    }
    if (data->raster) cairo_surface_destroy(data->raster);
    data->raster = s;
    return s;
}

void hl_image_retain(HlImage image) { cairo_surface_reference(image); }
void hl_image_drop(HlImage image) { cairo_surface_destroy(image); }
bool hl_image_same(HlImage a, HlImage b) { return a == b; }
int32_t hl_image_dimension(HlImage image, bool vertical) {
    ImageData *data = image_data(image);
    if (!data) return 0;
    return vertical ? data->height : data->width;
}

int64_t hl_render_frame(bool advance) { return advance ? ++frame : frame; }

static void ink(cairo_t *c, int color) {
    cairo_set_source_rgb(c, ((color >> 16) & 255) / 255., ((color >> 8) & 255) / 255., (color & 255) / 255.);
}

void hl_canvas_image(HlCanvas c, HlImage image, float w, float h, bool fx, bool fy, bool nearest, int32_t tint) {
    if (w <= 0 || h <= 0) return;
    ImageData *data = image_data(image);
    if (!data) return;
    if (data->tree) {
        double dx = w, dy = h;
        cairo_user_to_device_distance(c, &dx, &dy);
        if (fabs(dx) > 32767 || fabs(dy) > 32767) return;
        int width = lround(fabs(dx)), height = lround(fabs(dy));
        if (!hl_image_cached(image, width, height) && !rasterize(data, width, height)) return;
        image = data->raster;
    }
    data->drawn = frame;
    cairo_save(c);
    cairo_rectangle(c, 0, 0, w, h);
    cairo_clip(c);
    cairo_translate(c, fx ? w : 0, fy ? h : 0);
    cairo_scale(c, (fx ? -w : w) / hl_image_dimension(image, false), (fy ? -h : h) / hl_image_dimension(image, true));
    cairo_pattern_t *p = cairo_pattern_create_for_surface(image);
    cairo_pattern_set_filter(p, nearest ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
    cairo_pattern_set_extend(p, CAIRO_EXTEND_PAD);
    if (tint < 0) {
        cairo_set_source(c, p);
        cairo_paint(c);
    } else {
        ink(c, tint);
        cairo_mask(c, p);
    }
    cairo_pattern_destroy(p);
    cairo_restore(c);
}

typedef struct Layer {
    struct Layer *parent;
    double alpha;
    bool group;
    cairo_surface_t *mask;
} Layer;

static cairo_user_data_key_t layers;

static void free_layers(void *data) {
    Layer *top = data;
    while (top) {
        Layer *parent = top->parent;
        if (top->mask) cairo_surface_destroy(top->mask);
        free(top);
        top = parent;
    }
}

static Layer **stack(cairo_t *c) {
    return cairo_get_user_data(c, &layers);
}

static void drop_stack(void *data) {
    free_layers(*(Layer **)data);
    free(data);
}

static Layer *save(cairo_t *c) {
    Layer **slot = stack(c);
    if (!slot) {
        slot = calloc(1, sizeof(*slot));
        if (!slot || cairo_set_user_data(c, &layers, slot, drop_stack)) {
            free(slot);
            return NULL;
        }
    }
    Layer *top = calloc(1, sizeof(*top));
    if (!top) return NULL;
    top->parent = *slot;
    top->alpha = 1;
    *slot = top;
    cairo_save(c);
    return top;
}

void hl_canvas_translate(HlCanvas c, float x, float y) {
    if (save(c)) cairo_translate(c, x, y);
}

void hl_canvas_clip(HlCanvas c, float x, float y, float w, float h) {
    hl_canvas_translate(c, x, y);
    cairo_rectangle(c, 0, 0, w, h);
    cairo_clip(c);
}

void hl_canvas_scale(HlCanvas c, float scale) { if (scale > 0) cairo_scale(c, scale, scale); }

void hl_canvas_opacity(HlCanvas c, float opacity, bool group) {
    Layer **slot = stack(c);
    if (!slot || !*slot) return;
    Layer *top = *slot;
    top->alpha = opacity;
    top->group = true;
    cairo_push_group(c);
}

void hl_canvas_end_group(HlCanvas c) {
    Layer **slot = stack(c);
    if (!slot || !*slot || !(*slot)->group) return;
    Layer *top = *slot;
    cairo_pop_group_to_source(c);
    if (top->mask) cairo_mask_surface(c, top->mask, 0, 0);
    else cairo_paint_with_alpha(c, top->alpha);
    top->group = false;
}

void hl_canvas_restore(HlCanvas c) {
    Layer **slot = stack(c);
    if (!slot || !*slot) return;
    Layer *top = *slot;
    hl_canvas_end_group(c);
    cairo_restore(c);
    *slot = top->parent;
    top->parent = NULL;
    free_layers(top);
}

void hl_canvas_fill(HlCanvas c, float w, float h, float r, float g, float b, float a, bool precise) {
    cairo_set_source_rgba(c, r, g, b, a);
    cairo_rectangle(c, 0, 0, w, h);
    cairo_fill(c);
}

void hl_canvas_clear(HlCanvas c, float w, float h) {
    cairo_save(c);
    cairo_set_operator(c, CAIRO_OPERATOR_CLEAR);
    hl_canvas_fill(c, w, h, 0, 0, 0, 0, false);
    cairo_restore(c);
}

static void rounded(cairo_t *c, double w, double h, double tl, double tr, double bl, double br) {
    double limit = fmin(w, h) / 2, q = acos(-1) / 2;
    tl = fmax(0, fmin(tl, limit)); tr = fmax(0, fmin(tr, limit));
    bl = fmax(0, fmin(bl, limit)); br = fmax(0, fmin(br, limit));
    cairo_new_sub_path(c);
    cairo_arc(c, w - tr, tr, tr, -q, 0);
    cairo_arc(c, w - br, h - br, br, 0, q);
    cairo_arc(c, bl, h - bl, bl, q, 2 * q);
    cairo_arc(c, tl, tl, tl, 2 * q, 3 * q);
    cairo_close_path(c);
}

void hl_canvas_shape(HlCanvas c, float w, float h, float tl, float tr, float bl, float br,
                     float border, float r, float g, float b, float alpha) {
    rounded(c, w, h, tl, tr, bl, br);
    if (border <= 0 || alpha <= 0) {
        cairo_clip(c);
        return;
    }
    cairo_clip_preserve(c);
    cairo_set_line_width(c, border * 2);
    cairo_set_source_rgba(c, r, g, b, alpha);
    cairo_stroke(c);
    if (2 * border >= fmin(w, h)) {
        cairo_rectangle(c, 0, 0, 0, 0);
    } else {
        cairo_translate(c, border, border);
        rounded(c, w - 2 * border, h - 2 * border,
                tl - border, tr - border, bl - border, br - border);
        cairo_translate(c, -border, -border);
    }
    cairo_clip(c);
}

void hl_canvas_gradient(HlCanvas c, float w, float h, float r, float g, float b, float a,
                        float r2, float g2, float b2, float a2, float angle, bool radial,
                        float x, float y, float stop) {
    if (w <= 0 || h <= 0) return;
    cairo_save(c);
    cairo_rectangle(c, 0, 0, w, h);
    cairo_clip(c);
    cairo_pattern_t *p;
    stop = fmax(.001, stop);
    if (radial) {
        cairo_translate(c, w * x, h * y);
        cairo_scale(c, w * fmax(x, 1 - x), h * fmax(y, 1 - y));
        p = cairo_pattern_create_radial(0, 0, 0, 0, 0, sqrt(2) * stop);
    } else {
        double theta = angle * acos(-1) / 180, dx = sin(theta), dy = -cos(theta);
        double length = w * fabs(dx) + h * fabs(dy);
        double sx = (w - dx * length) / 2, sy = (h - dy * length) / 2;
        p = cairo_pattern_create_linear(sx, sy, sx + dx * length * stop, sy + dy * length * stop);
    }
    cairo_pattern_add_color_stop_rgba(p, 0, r, g, b, a);
    cairo_pattern_add_color_stop_rgba(p, 1, r2, g2, b2, a2);
    cairo_set_source(c, p);
    cairo_paint(c);
    cairo_pattern_destroy(p);
    cairo_restore(c);
}

void hl_canvas_vertex(HlCanvas c, float x, float y, bool first) {
    if (first) cairo_move_to(c, x, y);
    else cairo_line_to(c, x, y);
}

void hl_canvas_polygon(HlCanvas c, float r, float g, float b, float a) {
    cairo_set_source_rgba(c, r, g, b, a);
    cairo_fill(c);
}

void hl_exclude_shadow(HlCanvas c, float x, float y, float w, float h, float radius, float blur, float alpha) {
    if (!save(c) || alpha < .004 || blur <= 0) return;
    double edge = blur * 2 * sin(asin(1 - .008 / alpha) / 3);
    double l, t, right, bottom;
    cairo_clip_extents(c, &l, &t, &right, &bottom);
    cairo_rectangle(c, l, t, right - l, bottom - t);
    cairo_translate(c, x - edge, y - edge);
    radius += edge;
    rounded(c, w + 2 * edge, h + 2 * edge, radius, radius, radius, radius);
    cairo_translate(c, edge - x, edge - y);
    cairo_set_fill_rule(c, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_clip(c);
}

void hl_canvas_shadow(HlCanvas c, float w, float h, float radius, float dx, float dy,
                      float blur, float r, float g, float b, float alpha) {
    if (blur <= 0 || alpha <= 0) return;
    cairo_save(c);
    cairo_translate(c, dx, dy);
    for (int i = 16; i >= 0; --i) {
        double d = blur * (i / 8. - 1), a = alpha * (17 - i) / 17.;
        if (w + 2*d <= 0 || h + 2*d <= 0) continue;
        cairo_translate(c, -d, -d);
        rounded(c, w + 2*d, h + 2*d, radius+d, radius+d, radius+d, radius+d);
        cairo_translate(c, d, d);
        cairo_set_source_rgba(c, r, g, b, (alpha / 17.) / (1 - a + alpha / 17.));
        cairo_fill(c);
    }
    cairo_restore(c);
}

static void blur_canvas(cairo_t *c, float radius, const uint8_t *outside) {
    if (radius <= 0) return;
    int w = hl_pixels_width(c), h = hl_pixels_height(c);
    size_t stride = hl_pixels_stride(c);
    cairo_surface_t *s = bitmap(w, h);
    uint8_t *temp = calloc(h, stride);
    if (!s || !temp) {
        free(temp);
        if (s) cairo_surface_destroy(s);
        return;
    }
    const uint8_t *input = hl_pixels_data(c);
    uint8_t *result = cairo_image_surface_get_data(s);
    int taps = fmin(32, ceil(radius * 3));
    double weights[33], total = 0;
    for (int i = 0; i <= taps; i++) {
        weights[i] = exp(-.5 * i * i / (radius * radius));
        total += weights[i] * (i ? 2 : 1);
    }
    for (int pass = 0; pass < 2; pass++) {
        uint8_t *out = pass ? result : temp;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            double channels[4] = {0};
            for (int i = -taps; i <= taps; i++) {
                int px = pass ? x : x + i, py = pass ? y + i : y;
                const uint8_t *p = outside;
                if (!p || (px < w && py < h)) {
                    px = fmax(0, fmin(w - 1, px));
                    py = fmax(0, fmin(h - 1, py));
                    p = input + py * stride + px * 4;
                }
                for (int k = 0; k < 4; k++) channels[k] += p[k] * weights[abs(i)];
            }
            for (int k = 0; k < 4; k++) out[y * stride + x * 4 + k] = lround(channels[k] / total);
        }
        input = temp;
    }
    free(temp);
    cairo_surface_mark_dirty(s);
    cairo_save(c);
    cairo_identity_matrix(c);
    cairo_set_source_surface(c, s, 0, 0);
    cairo_paint(c);
    cairo_restore(c);
    cairo_surface_destroy(s);
}

void hl_canvas_blur(HlCanvas c, float radius) { blur_canvas(c, radius, NULL); }
void hl_canvas_blur_in_frame(HlCanvas c, float radius, float r, float g, float b) {
    uint8_t outside[] = {lround(b * 255), lround(g * 255), lround(r * 255), 255};
    blur_canvas(c, radius, outside);
}

void hl_canvas_cut(HlCanvas c, HlImage image, float w, float h, bool vertical,
                   float start, float end, bool fx, bool fy, bool nearest) {
    float length = vertical ? h : w, pixels = hl_image_dimension(image, vertical);
    float unit = (vertical ? w : h) / hl_image_dimension(image, !vertical);
    if (unit <= 0 || length <= 0) return;
    start = fmax(0, fmin(start, pixels));
    end = fmax(0, fmin(end, pixels - start));
    float fit = (start + end) * unit > length ? length / (start + end) : unit;
    float cuts[] = {0, start * fit, length - end * fit, length};
    float from[] = {0, start, pixels - end, pixels};
    for (int i = 0; i < 3; i++) {
        float span = cuts[i + 1] - cuts[i], sample = from[i + 1] - from[i];
        if (span <= 0 || sample <= 0) continue;
        float factor = span / sample, offset = cuts[i] - from[i] * factor;
        cairo_save(c);
        cairo_rectangle(c, vertical ? 0 : cuts[i], vertical ? cuts[i] : 0, vertical ? w : span, vertical ? span : h);
        cairo_clip(c);
        cairo_translate(c, vertical ? 0 : offset, vertical ? offset : 0);
        hl_canvas_image(c, image, vertical ? w : pixels * factor, vertical ? pixels * factor : h, fx, fy, nearest, -1);
        cairo_restore(c);
    }
}

void hl_canvas_repeat(HlCanvas c, HlImage image, float w, float h, float period) {
    if (period <= 0) return;
    cairo_save(c);
    cairo_rectangle(c, 0, 0, w, h);
    cairo_clip(c);
    cairo_translate(c, w / 2, h / 2 - period);
    cairo_scale(c, period / hl_image_dimension(image, false), period / hl_image_dimension(image, true));
    cairo_set_source_surface(c, image, 0, 0);
    cairo_pattern_set_extend(cairo_get_source(c), CAIRO_EXTEND_REPEAT);
    cairo_paint(c);
    cairo_restore(c);
}

typedef struct GlyphTarget {
    cairo_t *canvas;
    double scale, dx, dy;
} GlyphTarget;

static void glyph(void *ctx, const uint8_t *data, uint32_t w, uint32_t h, float x, float y, float scale) {
    GlyphTarget *target = ctx;
    cairo_t *c = target->canvas;
    cairo_surface_t *s = bitmap(w, h);
    if (!s) return;
    rgba(s, data, true);
    cairo_save(c);
    cairo_scale(c, 1 / target->scale, 1 / target->scale);
    cairo_translate(c, x - target->dx, y - target->dy);
    hl_canvas_image(c, s, w * scale, h * scale, false, false, false, -1);
    cairo_restore(c);
    cairo_surface_destroy(s);
}

void hl_canvas_type(HlCanvas c, const char *value, const uint8_t *data, size_t count, float w, float h,
                    float size, float inset, float tracking, float pitch, int32_t align, int32_t color,
                    bool top, bool wrap, bool break_words, float weight, int64_t start, int64_t end,
                    HlRuns runs, int32_t pass, float spread) {
    Layer *layer = color < 0 ? save(c) : NULL;
    if (w <= 0 || h <= 0 || w > 32767 || h > 32767) return;
    cairo_matrix_t matrix;
    cairo_get_matrix(c, &matrix);
    double scale = hypot(matrix.xx, matrix.yx);
    if (!(scale > 0) || !isfinite(scale)) return;
    // Keep the mask on the pixel grid even when the label starts between pixels.
    double dx = matrix.x0 - floor(matrix.x0), dy = matrix.y0 - floor(matrix.y0);
    if (w * scale + dx > 32767 || h * scale + dy > 32767) return;
    int width = ceil(w * scale + dx), height = ceil(h * scale + dy);
    cairo_surface_t *s = bitmap(width, height);
    if (!s) return;
    cairo_surface_set_device_scale(s, scale, scale);
    cairo_surface_set_device_offset(s, dx, dy);
    size_t stride = cairo_image_surface_get_stride(s);
    uint8_t *p = cairo_image_surface_get_data(s);
    GlyphTarget glyphs = {c, scale, dx, dy};
    HlSurfacePixels target = {p, height * stride, stride, dx, dy, 0, 0, width, height, &glyphs, glyph};
    HlTextStyle style = {w * scale, h * scale, size * scale, inset * scale, tracking * scale,
                         pitch * scale, align, 0xffffff, top, wrap, break_words, weight,
                         start, end, runs, pass, spread * scale};
    hl_typeset(value, data, count, &style, &target, 0);
    for (size_t i = 0; i < height * stride; i += 4) p[i + 3] = p[i];
    cairo_surface_mark_dirty(s);
    if (layer) {
        layer->mask = s;
        layer->group = true;
        cairo_push_group(c);
    } else {
        ink(c, color);
        cairo_mask_surface(c, s, 0, 0);
        cairo_surface_destroy(s);
    }
}

void hl_canvas_text(HlCanvas c, const char *text, float size, float w, float h, bool button) {
    cairo_save(c);
    if (button) {
        rounded(c, w, h, 12, 12, 12, 12);
        cairo_set_source_rgb(c, .31, .25, .82);
        cairo_fill(c);
    }
    HlRuns runs = hl_runs_new(false, false, 0, false);
    hl_canvas_type(c, text, NULL, 0, w, h, size, 0, 0, 0, 1, button ? 0xffffff : 0x17142e,
                   false, false, false, 0, 0, strlen(text), runs, 0, 0);
    hl_runs_drop(runs);
    cairo_restore(c);
}
