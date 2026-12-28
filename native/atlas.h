#ifndef HILEN_UI_ATLAS_H
#define HILEN_UI_ATLAS_H

#include "hilen_ui.h"

typedef struct Atlas Atlas;

typedef struct AtlasRegion {
    HlTexture texture;
    float u0, v0, u1, v1;
    bool mask;
} AtlasRegion;

Atlas* hl_atlas_new(HlPaint paint);
void hl_atlas_drop(Atlas* atlas);
void hl_atlas_begin(Atlas* atlas);
bool hl_atlas_image(Atlas* atlas, HlImage image, int width, int height, bool mask, AtlasRegion* region);

bool hl_image_vector(HlImage image);
uint64_t hl_image_revision(HlImage image);
bool hl_image_pixels(HlImage image, int width, int height, bool mask, uint8_t* pixels);

#endif
