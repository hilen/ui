#include "draw_list.h"
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdlib.h>

typedef struct Edge {
    double x, top, bottom, slope;
    int direction;
} Edge;

typedef struct Outline {
    Edge* edges;
    size_t count, capacity;
    CGPoint start, cursor;
    double tolerance;
    bool open, failed;
} Outline;

typedef struct Crossing {
    const Edge* edge;
    double x;
} Crossing;

HlDrawPath hl_ui_path_new(void) { return CGPathCreateMutable(); }
void hl_ui_path_drop(HlDrawPath path) { CGPathRelease(path); }
void hl_ui_path_move(HlDrawPath path, float x, float y) { CGPathMoveToPoint(path, NULL, x, y); }
void hl_ui_path_line(HlDrawPath path, float x, float y) { CGPathAddLineToPoint(path, NULL, x, y); }

void hl_ui_path_curve(HlDrawPath path, float x1, float y1, float x2, float y2, float x, float y) {
    CGPathAddCurveToPoint(path, NULL, x1, y1, x2, y2, x, y);
}

void hl_ui_path_circle(HlDrawPath path, float x, float y, float radius) {
    CGPathAddEllipseInRect(path, NULL, CGRectMake(x - radius, y - radius, 2 * radius, 2 * radius));
}

void hl_ui_path_close(HlDrawPath path) { CGPathCloseSubpath(path); }

static void edge_to(Outline* outline, CGPoint end) {
    CGPoint from = outline->cursor;
    if (!outline->open) {
        outline->start = from;
        outline->open = true;
    }
    outline->cursor = end;
    if (from.y == end.y || outline->failed) return;
    if (outline->count == outline->capacity) {
        size_t capacity = outline->capacity ? outline->capacity * 2 : 32;
        if (capacity > 8192) {
            outline->failed = true;
            return;
        }
        Edge* edges = realloc(outline->edges, capacity * sizeof(*edges));
        if (!edges) {
            outline->failed = true;
            return;
        }
        outline->edges = edges;
        outline->capacity = capacity;
    }
    bool down = from.y < end.y;
    CGPoint top = down ? from : end, bottom = down ? end : from;
    outline->edges[outline->count++] = (Edge){
        top.x, top.y, bottom.y, (bottom.x - top.x) / (bottom.y - top.y), down ? 1 : -1,
    };
}

static void close_path(Outline* outline) {
    if (outline->open) edge_to(outline, outline->start);
    outline->open = false;
}

static CGPoint middle(CGPoint a, CGPoint b) {
    return CGPointMake((a.x + b.x) / 2, (a.y + b.y) / 2);
}

static double chord_distance(CGPoint point, CGPoint start, CGPoint end) {
    double x = end.x - start.x, y = end.y - start.y;
    double length = x * x + y * y;
    double t = length == 0 ? 0 : ((point.x - start.x) * x + (point.y - start.y) * y) / length;
    t = fmax(0, fmin(1, t));
    return hypot(point.x - start.x - t * x, point.y - start.y - t * y);
}

static void cubic(Outline* outline, CGPoint a, CGPoint b, CGPoint c, CGPoint d, unsigned depth) {
    if (outline->failed) return;
    double error = fmax(chord_distance(b, a, d), chord_distance(c, a, d));
    if (error <= outline->tolerance || depth == 12) {
        edge_to(outline, d);
        return;
    }
    CGPoint ab = middle(a, b), bc = middle(b, c), cd = middle(c, d);
    CGPoint left = middle(ab, bc), right = middle(bc, cd);
    CGPoint split = middle(left, right);
    cubic(outline, a, ab, left, split, depth + 1);
    cubic(outline, split, right, cd, d, depth + 1);
}

static void collect_edges(void* data, const CGPathElement* element) {
    Outline* outline = data;
    const CGPoint* points = element->points;
    switch (element->type) {
        case kCGPathElementMoveToPoint:
            close_path(outline);
            outline->cursor = outline->start = points[0];
            outline->open = true;
            break;
        case kCGPathElementAddLineToPoint:
            edge_to(outline, points[0]);
            break;
        case kCGPathElementAddQuadCurveToPoint: {
            CGPoint a = outline->cursor, b = points[0], c = points[1];
            CGPoint first = CGPointMake((a.x + 2 * b.x) / 3, (a.y + 2 * b.y) / 3);
            CGPoint second = CGPointMake((c.x + 2 * b.x) / 3, (c.y + 2 * b.y) / 3);
            cubic(outline, a, first, second, c, 0);
            break;
        }
        case kCGPathElementAddCurveToPoint:
            cubic(outline, outline->cursor, points[0], points[1], points[2], 0);
            break;
        case kCGPathElementCloseSubpath:
            close_path(outline);
            break;
    }
}

static double edge_x(const Edge* edge, double y) {
    return edge->x + (y - edge->top) * edge->slope;
}

static int order_heights(const void* a, const void* b) {
    double left = *(const double*)a, right = *(const double*)b;
    return (left > right) - (left < right);
}

static int order_crossings(const void* a, const void* b) {
    const Crossing* left = a;
    const Crossing* right = b;
    return order_heights(&left->x, &right->x);
}

static bool push_height(double** heights, size_t* count, size_t* capacity, double y) {
    if (*count == *capacity) {
        size_t next = *capacity * 2;
        if (next > 65536) return false;
        double* grown = realloc(*heights, next * sizeof(*grown));
        if (!grown) return false;
        *heights = grown;
        *capacity = next;
    }
    (*heights)[(*count)++] = y;
    return true;
}

static double* band_heights(const Outline* outline, size_t* count) {
    size_t capacity = outline->count * 2;
    double* heights = malloc(capacity * sizeof(*heights));
    if (!heights) return NULL;
    for (size_t i = 0; i < outline->count; i++) {
        heights[(*count)++] = outline->edges[i].top;
        heights[(*count)++] = outline->edges[i].bottom;
    }
    // At crossings the edges exchange order, so a band must end there.
    for (size_t i = 0; i < outline->count; i++) {
        const Edge* a = &outline->edges[i];
        for (size_t j = i + 1; j < outline->count; j++) {
            const Edge* b = &outline->edges[j];
            double top = fmax(a->top, b->top), bottom = fmin(a->bottom, b->bottom);
            if (top >= bottom || a->slope == b->slope) continue;
            double y = top + (edge_x(b, top) - edge_x(a, top)) / (a->slope - b->slope);
            if (y > top && y < bottom && !push_height(&heights, count, &capacity, y)) {
                free(heights);
                return NULL;
            }
        }
    }
    qsort(heights, *count, sizeof(*heights), order_heights);
    return heights;
}

static void paint_band(HlDrawList list, Crossing* crossings, size_t count, double top, double bottom,
                       bool even_odd, const float* tint) {
    qsort(crossings, count, sizeof(*crossings), order_crossings);
    int winding = 0;
    const Edge* start = NULL;
    for (size_t i = 0; i < count; i++) {
        const Edge* edge = crossings[i].edge;
        winding += edge->direction;
        bool filled = even_odd ? winding % 2 != 0 : winding != 0;
        if (!start && filled) {
            start = edge;
        } else if (start && !filled) {
            HlDrawPoint a = {edge_x(start, top), top}, b = {edge_x(edge, top), top};
            HlDrawPoint c = {edge_x(start, bottom), bottom}, d = {edge_x(edge, bottom), bottom};
            HlDrawPoint points[] = {a, b, c, b, d, c};
            hl_ui_list_triangles(list, points, 6, tint[0], tint[1], tint[2], tint[3]);
            start = NULL;
        }
    }
}

static void draw_outline(HlDrawList list, Outline* outline, bool even_odd, const float* tint) {
    if (outline->count == 0) return;
    size_t count = 0;
    double* heights = band_heights(outline, &count);
    Crossing* crossings = malloc(outline->count * sizeof(*crossings));
    if (!heights || !crossings) {
        hl_ui_list_fail(list, "cannot allocate path bands");
    } else {
        for (size_t i = 1; i < count; i++) {
            double top = heights[i - 1], bottom = heights[i];
            if (bottom - top < 1e-6) continue;
            double y = (top + bottom) / 2;
            size_t active = 0;
            for (size_t j = 0; j < outline->count; j++) {
                const Edge* edge = &outline->edges[j];
                if (y > edge->top && y < edge->bottom)
                    crossings[active++] = (Crossing){edge, edge_x(edge, y)};
            }
            paint_band(list, crossings, active, top, bottom, even_odd, tint);
        }
    }
    free(crossings);
    free(heights);
}

void hl_ui_path_draw(HlDrawList list, HlDrawPath path, float width, int32_t cap, int32_t join, bool even_odd,
                     float r, float g, float b, float a) {
    if (a <= 0) return;
    CGPathRef shape = path;
    if (width > 0) {
        shape = CGPathCreateCopyByStrokingPath(path, NULL, width, cap, join, 10);
        if (!shape) {
            hl_ui_list_fail(list, "cannot expand path stroke");
            return;
        }
        even_odd = false;
    }
    Outline outline = {.tolerance = 0.25 / fmax(1, hl_ui_list_density(list))};
    CGPathApply(shape, &outline, collect_edges);
    close_path(&outline);
    const float tint[] = {r, g, b, a};
    if (outline.failed) {
        hl_ui_list_fail(list, "cannot flatten drawing path");
    } else {
        draw_outline(list, &outline, even_odd, tint);
    }
    free(outline.edges);
    if (shape != path) CGPathRelease(shape);
}
