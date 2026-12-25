#include "pixels.h"
#include "ramp.h"
#include <cairo.h>

void hl_path_curve(HlCanvas c, float x1, float y1, float x2, float y2, float x, float y) {
    cairo_curve_to(c, x1, y1, x2, y2, x, y);
}

void hl_path_circle(HlCanvas c, float x, float y, float radius) {
    cairo_new_sub_path(c);
    cairo_arc(c, x, y, radius, 0, 2 * acos(-1));
    cairo_close_path(c);
}

void hl_path_close(HlCanvas c) { cairo_close_path(c); }

static bool stroke_samples(cairo_t *c) {
    if (cairo_get_antialias(c) == CAIRO_ANTIALIAS_NONE) return false;
    cairo_matrix_t m;
    cairo_get_matrix(c, &m);
    if (m.xy || m.yx || m.xx <= 0 || m.yy <= 0) return false;
    double x0, y0, x1, y1, left, top, right, bottom;
    cairo_stroke_extents(c, &x0, &y0, &x1, &y1);
    cairo_clip_extents(c, &left, &top, &right, &bottom);
    int x = floor(m.xx * fmax(x0, left) + m.x0);
    int y = floor(m.yy * fmax(y0, top) + m.y0);
    int w = ceil(m.xx * fmin(x1, right) + m.x0) - x;
    int h = ceil(m.yy * fmin(y1, bottom) + m.y0) - y;
    if (w <= 0 || h <= 0 || (size_t)w * h > 4194304) return false;
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_A8, 4*w, 4*h);
    cairo_t *sample = cairo_create(surface);
    cairo_set_antialias(sample, CAIRO_ANTIALIAS_NONE);
    cairo_scale(sample, 4, 4);
    cairo_translate(sample, -x, -y);
    cairo_transform(sample, &m);
    cairo_set_line_width(sample, cairo_get_line_width(c));
    cairo_set_line_cap(sample, cairo_get_line_cap(c));
    cairo_set_line_join(sample, cairo_get_line_join(c));
    cairo_path_t *path = cairo_copy_path(c);
    cairo_append_path(sample, path);
    cairo_path_destroy(path);
    cairo_stroke(sample);
    bool ok = !cairo_status(sample);
    cairo_destroy(sample);
    if (ok) {
        cairo_surface_flush(surface);
        uint8_t *pixels = cairo_image_surface_get_data(surface);
        int stride = cairo_format_stride_for_width(CAIRO_FORMAT_A8, w);
        for (int j = 0; j < h; j++) {
            for (int i = 0; i < w; i++) {
                uint8_t *p = pixels + 16*w*j + 4*i;
                pixels[stride*j + i] = (p[1] + p[4*w+3] + p[8*w] + p[12*w+2] + 2) / 4;
            }
        }
        cairo_surface_t *mask = cairo_image_surface_create_for_data(pixels, CAIRO_FORMAT_A8, w, h, stride);
        ok = !cairo_surface_status(mask);
        if (ok) {
            cairo_new_path(c);
            cairo_save(c);
            cairo_identity_matrix(c);
            cairo_mask_surface(c, mask, x, y);
            cairo_restore(c);
        }
        cairo_surface_destroy(mask);
    }
    cairo_surface_destroy(surface);
    return ok;
}

static void finish(cairo_t *c, float width, int cap, int join, bool even_odd) {
    if (width > 0) {
        cairo_set_line_width(c, width);
        cairo_set_line_cap(c, cap);
        cairo_set_line_join(c, join);
        if (!stroke_samples(c)) cairo_stroke(c);
    } else {
        cairo_set_fill_rule(c, even_odd ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
        cairo_fill(c);
    }
}

void hl_path_finish(HlCanvas c, float width, int32_t cap, int32_t join, bool even_odd,
                    float r, float g, float b, float alpha) {
    cairo_save(c);
    cairo_set_source_rgba(c, r, g, b, alpha * hl_paint_alpha(c));
    finish(c, width, cap, join, even_odd);
    cairo_restore(c);
}

void hl_ramp_draw(HlCanvas c, HlPathRamp handle, int32_t kind, float x, float y, float u, float v,
                  float grain, float width, int32_t cap, int32_t join, bool even_odd) {
    PathRamp *ramp = handle;
    int w = hl_pixels_width(c), h = hl_pixels_height(c);
    if (!ramp || ramp->count < 2 || (size_t)w * h > 67108864) {
        cairo_new_path(c);
        free(ramp);
        return;
    }
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    uint8_t *pixels = cairo_image_surface_get_data(s);
    if (pixels) {
        cairo_matrix_t inverse;
        cairo_get_matrix(c, &inverse);
        if (cairo_matrix_invert(&inverse)) {
            cairo_surface_destroy(s);
            free(ramp);
            return;
        }
        float ax = u - x, ay = v - y;
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
            double px = i + .5, py = j + .5;
            cairo_matrix_transform_point(&inverse, &px, &py);
            float dx = px - x, dy = py - y, t;
            int32_t sx = floor(px * 4), sy = floor(py * 4);
            if (kind == 2) {
                float angle = atan2(dy, dx);
                float turns = angle * u / (2 * acos(-1));
                t = fabs((turns - floor(turns)) * 2 - 1);
                sx = floor(angle * 1000);
                sy = 0;
            } else if (kind == 1) t = hypot(dx, dy) / fmax(u, 1e-9);
            else t = (dx * ax + dy * ay) / fmax(ax * ax + ay * ay, 1e-9);
            float noise = (grain_hash(sx ^ grain_hash(sy)) & 65535) / 65535.0 - .5;
            uint8_t *p = pixels + 4 * (j * w + i);
            sample_ramp(ramp, t, 1 + noise * grain, p);
            uint8_t red = p[0];
            p[0] = p[2];
            p[2] = red;
        }
        cairo_surface_mark_dirty(s);
        cairo_save(c);
        cairo_matrix_t transform;
        cairo_get_matrix(c, &transform);
        cairo_identity_matrix(c);
        cairo_set_source_surface(c, s, 0, 0);
        cairo_set_matrix(c, &transform);
        finish(c, width, cap, join, even_odd);
        cairo_restore(c);
    }
    cairo_surface_destroy(s);
    free(ramp);
}

typedef struct Rectangle {
    float r, g, b, alpha, border[4], radii[4];
    float x, y, w, h, width, depth, scale, padding;
} Rectangle;
typedef struct Batch { size_t count; Rectangle rects[]; } Batch;

int32_t hl_batch_capacity(void) {
    size_t count = 16384 / sizeof(Rectangle);
    while (count * sizeof(Rectangle) % 256) count--;
    return count;
}
bool hl_batch_supports(int32_t samples) { return samples == 1 || samples == 4; }

HlBatch hl_batch_new(int64_t count) {
    if (count < 0 || count > INT32_MAX) return NULL;
    Batch *batch = calloc(1, sizeof(Batch) + count * sizeof(Rectangle));
    if (batch) batch->count = count;
    return batch;
}

void hl_batch_rect(HlBatch handle, int64_t i, float x, float y, float w, float h, float r, float g, float b) {
    Batch *batch = handle;
    if ((size_t)i < batch->count) batch->rects[i] = (Rectangle){
        .x=x, .y=y, .w=w, .h=h, .r=r, .g=g, .b=b, .alpha=1, .scale=1
    };
}

bool hl_batch_finish(HlBatch handle, HlCanvas c, int32_t samples, bool triangle, float ax, float ay,
                     float bx, float by, float cx, float cy, float r, float g, float b) {
    Batch *batch = handle;
    if (!hl_batch_supports(samples)) { free(batch); return false; }
    cairo_save(c);
    cairo_set_antialias(c, CAIRO_ANTIALIAS_NONE);
    const double offsets[][2] = {{1,3}, {-3,1}, {3,-1}, {-1,-3}};
    size_t capacity = hl_batch_capacity();
    if (samples > 1) cairo_push_group(c);
    for (int sample = 0; sample < samples; sample++) {
        if (samples > 1) {
            cairo_push_group(c);
            double dx = offsets[sample][0] / 8, dy = offsets[sample][1] / 8;
            cairo_device_to_user_distance(c, &dx, &dy);
            cairo_translate(c, dx, dy);
        }
        for (size_t start = 0; start < batch->count; start += capacity) {
            const Rectangle *chunk = batch->rects + start;
            for (size_t i = 0; i < capacity && start + i < batch->count; i++) {
                Rectangle box = chunk[i];
                cairo_set_source_rgb(c, box.r, box.g, box.b);
                cairo_rectangle(c, box.x, box.y, box.w, box.h);
                cairo_fill(c);
            }
        }
        if (triangle) {
            cairo_move_to(c, ax, ay);
            cairo_line_to(c, bx, by);
            cairo_line_to(c, cx, cy);
            hl_canvas_polygon(c, r, g, b, 1);
        }
        if (samples > 1) {
            cairo_pop_group_to_source(c);
            cairo_set_operator(c, CAIRO_OPERATOR_ADD);
            cairo_paint_with_alpha(c, 1.0 / samples);
            cairo_set_operator(c, CAIRO_OPERATOR_OVER);
        }
    }
    if (samples > 1) {
        cairo_pop_group_to_source(c);
        cairo_paint(c);
    }
    cairo_restore(c);
    free(batch);
    return !cairo_status(c);
}

bool hl_canvas_near(HlCanvas a, HlCanvas b, int32_t tolerance) {
    size_t w = hl_pixels_width(a), h = hl_pixels_height(a);
    if (w != hl_pixels_width(b) || h != hl_pixels_height(b)) return false;
    const uint8_t *left = hl_pixels_data(a), *right = hl_pixels_data(b);
    for (size_t y = 0; y < h; y++) {
        for (size_t x = 0; x < w * 4; x++) if (abs(left[x] - right[x]) > tolerance) return false;
        left += hl_pixels_stride(a);
        right += hl_pixels_stride(b);
    }
    return true;
}

bool hl_canvas_matches(HlCanvas a, HlCanvas b) { return hl_canvas_near(a, b, 0); }
