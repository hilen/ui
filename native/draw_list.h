#ifndef HILEN_UI_DRAW_LIST_H
#define HILEN_UI_DRAW_LIST_H

#include "hilen_ui.h"

typedef struct HlDrawPoint {
    float x, y;
} HlDrawPoint;

void hl_ui_list_triangles(HlDrawList list, const HlDrawPoint* points, size_t count,
                          float r, float g, float b, float a);
void hl_ui_list_fail(HlDrawList list, const char* error);

#endif
