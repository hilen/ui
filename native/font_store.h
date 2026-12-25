#pragma once
#include <stdio.h>
#include <fontconfig/fontconfig.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unicode/uchar.h>
#include <hb-ot.h>

static float ui_start_bearing(const uint8_t *bytes, size_t count, uint32_t glyph, float size) {
    if (!count || count > UINT32_MAX) return 0;
    hb_blob_t *blob = hb_blob_create((const char *)bytes, count, HB_MEMORY_MODE_READONLY, NULL, NULL);
    hb_face_t *face = hb_face_create(blob, 0);
    hb_font_t *font = hb_font_create(face);
    hb_glyph_extents_t extents;
    float bearing = 0;
    if (hb_font_get_glyph_extents(font, glyph, &extents))
        bearing = extents.x_bearing * size / hb_face_get_upem(face);
    hb_font_destroy(font);
    hb_face_destroy(face);
    hb_blob_destroy(blob);
    return bearing;
}

static void ui_decoration_metrics(const uint8_t *bytes, size_t count, float size, float *values, size_t length) {
    if (length != 4 || !count || count > UINT32_MAX) return;
    hb_blob_t *blob = hb_blob_create((const char *)bytes, count, HB_MEMORY_MODE_READONLY, NULL, NULL);
    hb_face_t *face = hb_face_create(blob, 0);
    hb_font_t *font = hb_font_create(face);
    const hb_ot_metrics_tag_t tags[] = {
        HB_OT_METRICS_TAG_UNDERLINE_OFFSET, HB_OT_METRICS_TAG_UNDERLINE_SIZE,
        HB_OT_METRICS_TAG_STRIKEOUT_OFFSET, HB_OT_METRICS_TAG_STRIKEOUT_SIZE
    };
    for (size_t i = 0; i < length; i++) {
        hb_position_t metric;
        if (hb_ot_metrics_get_position(font, tags[i], &metric))
            values[i] = metric * size / hb_face_get_upem(face);
    }
    hb_font_destroy(font);
    hb_face_destroy(face);
    hb_blob_destroy(blob);
}

static int32_t ui_columns(uint32_t code) {
    int category = u_charType(code);
    if (category == U_NON_SPACING_MARK || category == U_ENCLOSING_MARK ||
        category == U_FORMAT_CHAR || category == U_CONTROL_CHAR) return 0;
    int width = u_getIntPropertyValue(code, UCHAR_EAST_ASIAN_WIDTH);
    return width == U_EA_WIDE || width == U_EA_FULLWIDTH ? 2 : 1;
}

static bool ui_complex_break(uint32_t code) {
    return u_getIntPropertyValue(code, UCHAR_LINE_BREAK) == U_LB_COMPLEX_CONTEXT;
}

static bool ui_separator_break(uint32_t before, uint32_t after) {
    if (u_getIntPropertyValue(before, UCHAR_LINE_BREAK) != U_LB_INFIX_NUMERIC) return false;
    int next = u_getIntPropertyValue(after, UCHAR_LINE_BREAK);
    return next == U_LB_PREFIX_NUMERIC || next == U_LB_POSTFIX_NUMERIC;
}

typedef struct FontBytes {
    size_t size;
    uint8_t bytes[];
} FontBytes;

static _Thread_local FontBytes **ui_faces;
static _Thread_local size_t ui_count;
static _Thread_local bool ui_system = true, ui_emoji, ui_explicit_fonts;
static _Thread_local size_t ui_font_scopes;

static bool ui_store_face(const uint8_t *bytes, size_t count) {
    if (!count) {
        while (ui_count) free(ui_faces[--ui_count]);
        free(ui_faces);
        ui_faces = NULL;
        return true;
    }
    FontBytes **next = realloc(ui_faces, (ui_count + 1) * sizeof(*next));
    if (!next) return false;
    ui_faces = next;
    FontBytes *face = malloc(sizeof(*face) + count);
    if (!face) return false;
    face->size = count;
    memcpy(face->bytes, bytes, count);
    ui_faces[ui_count++] = face;
    return true;
}
static int64_t ui_face_size(int64_t index) {
    return (size_t)index < ui_count ? ui_faces[index]->size : 0;
}
static bool ui_read_face(int64_t index, uint8_t *out, size_t count) {
    if ((size_t)index >= ui_count || count != ui_faces[index]->size) return false;
    memcpy(out, ui_faces[index]->bytes, count);
    return true;
}
static void ui_system_fonts(bool enabled) {
    ui_system = enabled;
    ui_explicit_fonts = true;
}
static void ui_enter_font_scope(void) { ui_font_scopes++; }
static void ui_leave_font_scope(void) { if (ui_font_scopes) ui_font_scopes--; }
static void ui_color_fonts(bool enabled) { ui_emoji = enabled; }
static bool ui_use_color(void) { return ui_emoji; }
static const char *ui_match_font(uint32_t code, bool family, bool emoji) {
    static _Thread_local char result[4096];
    result[0] = 0;
    if (!emoji && (!ui_system || (ui_font_scopes && !ui_explicit_fonts))) return result;
    FcCharSet *set = FcCharSetCreate();
    FcCharSetAddChar(set, code);
    FcPattern *query = FcPatternCreate();
    FcPatternAddCharSet(query, FC_CHARSET, set);
    FcCharSetDestroy(set);
    if (emoji) FcPatternAddBool(query, FC_COLOR, FcTrue);
    FcConfigSubstitute(NULL, query, FcMatchPattern);
    FcDefaultSubstitute(query);
    FcResult status;
    FcPattern *font = FcFontMatch(NULL, query, &status);
    FcPatternDestroy(query);
    if (font) {
        FcChar8 *name;
        if (FcPatternGetString(font, family ? FC_FAMILY : FC_FILE, 0, &name) == FcResultMatch)
            snprintf(result, sizeof result, "%s", name);
        FcPatternDestroy(font);
    }
    return result;
}
