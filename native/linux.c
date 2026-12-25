#define _POSIX_C_SOURCE 200809L
#include "pixels.h"
#include "svg.h"
#include "hilen_ui.h"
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

static void rgba(cairo_surface_t *s, const uint8_t *src) {
    uint8_t *p = cairo_image_surface_get_data(s);
    size_t n = (size_t)cairo_image_surface_get_width(s) * cairo_image_surface_get_height(s);
    for (size_t i = 0; i < n; i++, p += 4, src += 4) {
        unsigned a = src[3];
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
    if (s) rgba(s, bytes);
    return s;
}

typedef struct Raster {
    cairo_surface_t *surface;
    int64_t last;
    struct Raster *next;
} Raster;

typedef struct ImageData {
    void *tree;
    uint32_t width, height;
    int64_t drawn;
    Raster *rasters;
    bool stream;
    cairo_surface_t *smaller;
} ImageData;

static cairo_user_data_key_t metadata;
static int64_t frame;

static void clear_image(ImageData *data) {
    if (data->tree) hl_svg_drop(data->tree);
    while (data->rasters) {
        Raster *entry = data->rasters;
        data->rasters = entry->next;
        cairo_surface_destroy(entry->surface);
        free(entry);
    }
    if (data->smaller) cairo_surface_destroy(data->smaller);
}

static void release_image(void *ptr) {
    clear_image(ptr);
    free(ptr);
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

HlImage hl_image_frame(const uint8_t *bytes, size_t count, int32_t w, int32_t h) {
    HlImage image = hl_image_raw(bytes, count, w, h);
    if (!image) return NULL;
    ImageData *data = image_data(image);
    if (!data) {
        cairo_surface_destroy(image);
        return NULL;
    }
    data->stream = true;
    return image;
}

bool hl_image_set_svg(HlImage image, const uint8_t *bytes, size_t count) {
    ImageData *data = image_data(image);
    if (!data || !count) return false;
    uint32_t w, h;
    void *tree = hl_svg_parse(bytes, count, &w, &h);
    if (!tree) return false;
    clear_image(data);
    *data = (ImageData){.tree = tree, .width = w, .height = h};
    return true;
}

int64_t hl_image_drawn_at(HlImage image) {
    ImageData *data = image_data(image);
    return data ? data->drawn : 0;
}

static Raster *find_raster(ImageData *data, int w, int h) {
    Raster *match = NULL;
    Raster **link = &data->rasters;
    while (*link) {
        Raster *entry = *link;
        if (frame - entry->last > 60) {
            *link = entry->next;
            cairo_surface_destroy(entry->surface);
            free(entry);
            continue;
        }
        if (cairo_image_surface_get_width(entry->surface) == w &&
            cairo_image_surface_get_height(entry->surface) == h) match = entry;
        link = &entry->next;
    }
    return match;
}

bool hl_image_cached(HlImage image, int32_t w, int32_t h) {
    ImageData *data = image_data(image);
    return data && find_raster(data, w, h);
}

HlImage hl_image_new(const uint8_t *bytes, size_t count) {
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
    Raster *entry = find_raster(data, w, h);
    if (entry) {
        entry->last = frame;
        return entry->surface;
    }
    cairo_surface_t *s = bitmap(w, h);
    if (s) {
        uint8_t *p = cairo_image_surface_get_data(s);
        if (hl_svg_render(data->tree, p, (size_t)w * h * 4, w, h)) rgba(s, p);
        else { cairo_surface_destroy(s); s = NULL; }
    }
    if (!s) return NULL;
    entry = malloc(sizeof(*entry));
    if (!entry) {
        cairo_surface_destroy(s);
        return NULL;
    }
    *entry = (Raster){s, frame, data->rasters};
    data->rasters = entry;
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
    cairo_set_source_rgba(c, ((color >> 16) & 255) / 255., ((color >> 8) & 255) / 255., (color & 255) / 255., hl_paint_alpha(c));
}

static cairo_surface_t *half_image(cairo_surface_t *image) {
    ImageData *data = image_data(image);
    if (!data || data->smaller) return data ? data->smaller : NULL;
    int w = cairo_image_surface_get_width(image), h = cairo_image_surface_get_height(image);
    if (w == 1 && h == 1) return NULL;
    int cols = w > 1 ? w / 2 : 1, rows = h > 1 ? h / 2 : 1;
    cairo_surface_t *small = bitmap(cols, rows);
    if (!small) return NULL;
    cairo_surface_flush(image);
    const uint8_t *input = cairo_image_surface_get_data(image);
    int stride = cairo_image_surface_get_stride(image);
    bool opaque = cairo_image_surface_get_format(image) == CAIRO_FORMAT_RGB24;
    int right = w > 1 ? 4 : 0, below = h > 1 ? stride : 0;
    uint8_t *out = cairo_image_surface_get_data(small);
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < cols; x++) {
            const uint8_t *p = input + 2 * y * stride + 8 * x;
            for (int i = 0; i < 4; i++)
                *out++ = opaque && i == 3 ? 255 : (p[i] + p[right+i] + p[below+i] + p[below+right+i] + 2) / 4;
        }
    }
    cairo_surface_mark_dirty(small);
    data->smaller = small;
    return small;
}

static void paint_level(cairo_t *c, cairo_surface_t *image, double alpha, bool nearest, int32_t tint) {
    cairo_save(c);
    cairo_scale(c, 1.0 / cairo_image_surface_get_width(image), 1.0 / cairo_image_surface_get_height(image));
    cairo_pattern_t *p = cairo_pattern_create_for_surface(image);
    cairo_pattern_set_filter(p, nearest ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
    cairo_pattern_set_extend(p, CAIRO_EXTEND_PAD);
    if (tint < 0) {
        cairo_set_source(c, p);
        cairo_paint_with_alpha(c, alpha);
    } else {
        cairo_set_source_rgba(c, (tint >> 16) / 255., ((tint >> 8) & 255) / 255., (tint & 255) / 255., alpha);
        cairo_mask(c, p);
    }
    cairo_pattern_destroy(p);
    cairo_restore(c);
}

static void sample_level(cairo_surface_t *image, double u, double v, double weight, double color[4]) {
    int w = cairo_image_surface_get_width(image), h = cairo_image_surface_get_height(image);
    double x = fmax(0, fmin(w - 1, u * w - .5));
    double y = fmax(0, fmin(h - 1, v * h - .5));
    int stride = cairo_image_surface_get_stride(image);
    const uint8_t *pixels = cairo_image_surface_get_data(image);
    bool opaque = cairo_image_surface_get_format(image) == CAIRO_FORMAT_RGB24;
    for (int j = (int)y; j <= (int)y + 1 && j < h; j++) {
        for (int i = (int)x; i <= (int)x + 1 && i < w; i++) {
            double part = weight * (1 - fabs(y - j)) * (1 - fabs(x - i));
            const uint8_t *p = pixels + j * stride + i * 4;
            int alpha = opaque ? 255 : p[3];
            if (!alpha) continue;
            for (int k = 0; k < 3; k++) color[k] += part * fmin(255, p[k] * 255.0 / alpha);
            color[3] += part * alpha;
        }
    }
}

static bool blend_levels(cairo_t *c, cairo_surface_t *low, cairo_surface_t *high, double mix) {
    cairo_matrix_t inverse;
    cairo_get_matrix(c, &inverse);
    if (cairo_matrix_invert(&inverse)) return false;
    cairo_save(c);
    cairo_identity_matrix(c);
    double x0, y0, x1, y1;
    cairo_clip_extents(c, &x0, &y0, &x1, &y1);
    int left = floor(x0), top = floor(y0);
    int width = ceil(x1) - left, height = ceil(y1) - top;
    cairo_surface_t *dest = bitmap(width, height);
    if (!dest) {
        cairo_restore(c);
        return false;
    }
    cairo_surface_flush(low);
    cairo_surface_flush(high);
    uint8_t *out = cairo_image_surface_get_data(dest);
    // The texture sampler interpolates straight colors. Cairo stores them premultiplied.
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            double u = left + x + .5, v = top + y + .5, color[4] = {0};
            cairo_matrix_transform_point(&inverse, &u, &v);
            sample_level(low, u, v, 1 - mix, color);
            sample_level(high, u, v, mix, color);
            for (int k = 0; k < 3; k++) *out++ = lround(color[k] * color[3] / 255);
            *out++ = lround(color[3]);
        }
    }
    cairo_surface_mark_dirty(dest);
    cairo_set_source_surface(c, dest, left, top);
    cairo_paint_with_alpha(c, hl_paint_alpha(c));
    cairo_restore(c);
    cairo_surface_destroy(dest);
    return true;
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
        image = rasterize(data, width, height);
        if (!image) return;
    }
    data->drawn = frame;
    cairo_save(c);
    cairo_rectangle(c, 0, 0, w, h);
    cairo_clip(c);
    cairo_translate(c, fx ? w : 0, fy ? h : 0);
    cairo_scale(c, fx ? -w : w, fy ? -h : h);
    cairo_matrix_t m;
    cairo_get_matrix(c, &m);
    double ratio = fmax(data->width / hypot(m.xx, m.yx), data->height / hypot(m.xy, m.yy));
    double level = data->tree || data->stream ? 0 : log2(fmax(1, ratio));
    if (nearest) level = round(level);
    while (level >= 1) {
        cairo_surface_t *next = half_image(image);
        if (!next) break;
        image = next;
        level--;
    }
    cairo_surface_t *next = level > 0 && level < 1 ? half_image(image) : NULL;
    if (next && tint < 0 && blend_levels(c, image, next, level)) {
        cairo_restore(c);
        return;
    }
    if (next) {
        cairo_push_group(c);
        cairo_set_operator(c, CAIRO_OPERATOR_ADD);
        paint_level(c, image, 1 - level, false, tint);
        paint_level(c, next, level, false, tint);
        cairo_pop_group_to_source(c);
        cairo_paint_with_alpha(c, hl_paint_alpha(c));
    } else {
        paint_level(c, image, hl_paint_alpha(c), nearest, tint);
    }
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

double hl_paint_alpha(HlCanvas c) {
    Layer **slot = stack(c);
    return slot && *slot && !(*slot)->group ? (*slot)->alpha : 1;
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
    top->alpha = hl_paint_alpha(c);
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

float hl_canvas_origin(HlCanvas c, bool vertical) {
    cairo_matrix_t transform;
    cairo_get_matrix(c, &transform);
    return vertical ? transform.y0 : transform.x0;
}

float hl_canvas_density(HlCanvas c) {
    cairo_matrix_t transform;
    cairo_get_matrix(c, &transform);
    return hypot(transform.xx, transform.yx);
}

void hl_canvas_scale(HlCanvas c, float scale) { if (scale > 0) cairo_scale(c, scale, scale); }

void hl_canvas_opacity(HlCanvas c, float opacity, bool group) {
    Layer **slot = stack(c);
    if (!slot || !*slot) return;
    Layer *top = *slot;
    top->alpha = opacity;
    top->group = group;
    if (group) cairo_push_group(c);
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
    a *= hl_paint_alpha(c);
    if (precise && a > 0 && a < 1 && cairo_get_group_target(c) == cairo_get_target(c)) {
        cairo_matrix_t m;
        cairo_get_matrix(c, &m);
        cairo_rectangle_list_t *clip = cairo_copy_clip_rectangle_list(c);
        if (!clip->status && clip->num_rectangles == 1 && m.xy == 0 && m.yx == 0 && m.xx > 0 && m.yy > 0) {
            cairo_rectangle_t box = clip->rectangles[0];
            cairo_rectangle_list_destroy(clip);
            int x0 = lround(m.x0 + m.xx * fmax(0, box.x));
            int y0 = lround(m.y0 + m.yy * fmax(0, box.y));
            int x1 = lround(m.x0 + m.xx * fmin(w, box.x + box.width));
            int y1 = lround(m.y0 + m.yy * fmin(h, box.y + box.height));
            if (x1 <= x0 || y1 <= y0) return;
            cairo_surface_t *surface = cairo_get_target(c);
            cairo_surface_flush(surface);
            uint8_t *pixels = cairo_image_surface_get_data(surface);
            const float color[] = {b, g, r, 1};
            for (int y = y0; y < y1; y++) {
                uint8_t *p = pixels + y * hl_pixels_stride(c) + 4 * x0;
                for (int x = x0; x < x1; x++, p += 4)
                    for (int i = 0; i < 4; i++)
                        p[i] = lroundf(fminf(255, fmaxf(0, color[i] * 255 * a + p[i] * (1 - a))));
            }
            cairo_surface_mark_dirty_rectangle(surface, x0, y0, x1 - x0, y1 - y0);
            return;
        }
        cairo_rectangle_list_destroy(clip);
    }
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
    cairo_set_source_rgba(c, r, g, b, alpha * hl_paint_alpha(c));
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
    int steps = a == a2 || !a || !a2 ? 1 : 64;
    for (int i = 0; i <= steps; i++) {
        double t = (double)i / steps;
        double opacity = (1 - t) * a + t * a2;
        double mix = opacity ? t * a2 / opacity : (a == 0);
        cairo_pattern_add_color_stop_rgba(p, t, r + mix * (r2 - r), g + mix * (g2 - g),
                                          b + mix * (b2 - b), opacity);
    }
    cairo_set_source(c, p);
    cairo_paint_with_alpha(c, hl_paint_alpha(c));
    cairo_pattern_destroy(p);
    cairo_restore(c);
}

void hl_canvas_vertex(HlCanvas c, float x, float y, bool first) {
    if (first) cairo_move_to(c, x, y);
    else cairo_line_to(c, x, y);
}

void hl_canvas_polygon(HlCanvas c, float r, float g, float b, float a) {
    cairo_set_source_rgba(c, r, g, b, a * hl_paint_alpha(c));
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
    double left, top, right, bottom;
    cairo_clip_extents(c, &left, &top, &right, &bottom);
    double scale = hl_canvas_density(c);
    left = fmax(left, dx - blur);
    top = fmax(top, dy - blur);
    int width = ceil((fmin(right, dx + w + blur) - left) * scale);
    int height = ceil((fmin(bottom, dy + h + blur) - top) * scale);
    cairo_surface_t *mask = bitmap(width, height);
    if (!mask) return;
    uint8_t *pixels = cairo_image_surface_get_data(mask);
    for (int y = 0; y < height; y++) {
        double qy = fabs(top + (y + .5) / scale - dy - h / 2) - h / 2 + radius;
        for (int x = 0; x < width; x++) {
            double qx = fabs(left + (x + .5) / scale - dx - w / 2) - w / 2 + radius;
            double d = hypot(fmax(qx, 0), fmax(qy, 0)) + fmin(fmax(qx, qy), 0) - radius;
            double t = fmax(0, fmin(1, (blur - d) / (2 * blur)));
            double coverage = alpha * t * t * (3 - 2 * t);
            if (coverage >= .004) pixels[y * cairo_image_surface_get_stride(mask) + 4*x + 3] = lround(255 * coverage);
        }
    }
    cairo_surface_mark_dirty(mask);
    cairo_save(c);
    cairo_translate(c, left, top);
    cairo_scale(c, 1 / scale, 1 / scale);
    cairo_set_source_rgba(c, r, g, b, hl_paint_alpha(c));
    cairo_mask_surface(c, mask, 0, 0);
    cairo_restore(c);
    cairo_surface_destroy(mask);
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
    float origin = hl_canvas_origin(c, vertical), scale = hl_canvas_density(c);
    if (scale <= 0) return;
    float first = (roundf(origin + start * fit * scale) - origin) / scale;
    float last = (roundf(origin + (length - end * fit) * scale) - origin) / scale;
    first = fmaxf(0, fminf(length, first));
    last = fmaxf(first, fminf(length, last));
    float cuts[] = {0, first, last, length};
    float from[] = {0, start, pixels - end};
    float lengths[] = {start, fminf((last - first) / unit, pixels - start - end), end};
    for (int i = 0; i < 3; i++) {
        float span = cuts[i + 1] - cuts[i], sample = lengths[i];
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
    cairo_paint_with_alpha(c, hl_paint_alpha(c));
    cairo_restore(c);
}

void hl_canvas_text(HlCanvas c, const char *text, float size, float w, float h, bool button) {
    cairo_save(c);
    if (button) {
        rounded(c, w, h, 12, 12, 12, 12);
        cairo_set_source_rgb(c, .31, .25, .82);
        cairo_fill(c);
    }
    cairo_font_options_t *options = cairo_font_options_create();
    cairo_font_options_set_hint_style(options, CAIRO_HINT_STYLE_NONE);
    cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
    cairo_set_font_options(c, options);
    cairo_font_options_destroy(options);
    cairo_set_font_size(c, size);
    cairo_text_extents_t ext;
    cairo_text_extents(c, text, &ext);
    ink(c, button ? 0xffffff : 0x17142e);
    double x = (w - ext.width) / 2 - ext.x_bearing;
    double y = (h - ext.height) / 2 - ext.y_bearing;
    cairo_user_to_device(c, &x, &y);
    y = round(y);
    cairo_device_to_user(c, &x, &y);
    cairo_move_to(c, x, y);
    cairo_show_text(c, text);
    cairo_restore(c);
}

void hl_canvas_smooth(HlCanvas canvas, bool enabled) {
    cairo_set_antialias(canvas, enabled ? CAIRO_ANTIALIAS_DEFAULT : CAIRO_ANTIALIAS_NONE);
}
