#include "atlas.h"
#include <stdlib.h>

enum { PAGE_SIZE = 512, PAGE_LIMIT = 8, SLOT_BUCKETS = 512 };

typedef struct Page Page;

typedef struct Slot {
    HlImage image;
    uint64_t revision;
    int width, height;
    AtlasRegion region;
    Page* page;
    struct Slot *next, *bucket_next;
} Slot;

struct Page {
    HlTexture texture;
    HlTextureFormat format;
    int width, height;
    int x, y, row;
    uint64_t used;
    bool temporary, packed;
    Slot* slots;
    Page* next;
};

struct Atlas {
    HlPaint paint;
    Page* pages;
    size_t kept;
    uint64_t frame;
    Slot* buckets[SLOT_BUCKETS];
};

static size_t bucket(HlImage image, int width, int height, bool mask) {
    uintptr_t key = (uintptr_t)image >> 4;
    key ^= key >> 19;
    key ^= (uintptr_t)width * 31 + (uintptr_t)height * 97 + mask;
    return key % SLOT_BUCKETS;
}

Atlas* hl_atlas_new(HlPaint paint) {
    Atlas* atlas = calloc(1, sizeof(*atlas));
    if (atlas) atlas->paint = paint;
    return atlas;
}

static void drop_page(Atlas* atlas, Page* page) {
    while (page->slots) {
        Slot* slot = page->slots;
        page->slots = slot->next;
        size_t index = bucket(slot->image, slot->width, slot->height, page->format == HL_TEXTURE_MASK);
        Slot** link = &atlas->buckets[index];
        while (*link != slot) link = &(*link)->bucket_next;
        *link = slot->bucket_next;
        hl_image_drop(slot->image);
        free(slot);
    }
    if (!page->temporary) atlas->kept--;
    hl_gpu_texture_drop(page->texture);
    free(page);
}

void hl_atlas_drop(Atlas* atlas) {
    if (!atlas) return;
    while (atlas->pages) {
        Page* page = atlas->pages;
        atlas->pages = page->next;
        drop_page(atlas, page);
    }
    free(atlas);
}

void hl_atlas_begin(Atlas* atlas) {
    atlas->frame++;
    Page** link = &atlas->pages;
    while (*link) {
        Page* page = *link;
        if (page->temporary) {
            *link = page->next;
            drop_page(atlas, page);
        } else {
            link = &page->next;
        }
    }
}

static bool pack(Page* page, int width, int height, int* x, int* y) {
    int at_x = page->x, at_y = page->y, row = page->row;
    if (at_x + width + 1 > page->width) {
        at_x = 1;
        at_y += row + 2;
        row = 0;
    }
    if (at_y + height + 1 > page->height) return false;
    *x = at_x;
    *y = at_y;
    page->x = at_x + width + 2;
    page->y = at_y;
    page->row = height > row ? height : row;
    return true;
}

static bool make_room(Atlas* atlas) {
    if (atlas->kept < PAGE_LIMIT) return true;
    Page** oldest = NULL;
    for (Page** link = &atlas->pages; *link; link = &(*link)->next) {
        Page* page = *link;
        if (page->temporary || page->used == atlas->frame) continue;
        if (!oldest || page->used < (*oldest)->used) oldest = link;
    }
    if (!oldest) return false;
    Page* page = *oldest;
    *oldest = page->next;
    drop_page(atlas, page);
    return true;
}

static Page* find_page(Atlas* atlas, HlTextureFormat format, int width, int height, int* x, int* y) {
    bool fits_page = width <= PAGE_SIZE - 2 && height <= PAGE_SIZE - 2;
    if (fits_page) {
        for (Page* page = atlas->pages; page; page = page->next) {
            if (page->format == format && page->packed &&
                pack(page, width, height, x, y)) return page;
        }
    }
    bool kept = fits_page && make_room(atlas);
    Page* page = calloc(1, sizeof(*page));
    if (!page) return NULL;
    page->width = fits_page ? PAGE_SIZE : width;
    page->height = fits_page ? PAGE_SIZE : height;
    page->format = format;
    page->temporary = !kept;
    page->packed = fits_page;
    page->texture = hl_gpu_texture_new(atlas->paint, format, page->width, page->height);
    if (!page->texture) {
        free(page);
        return NULL;
    }
    if (kept) atlas->kept++;
    page->next = atlas->pages;
    atlas->pages = page;
    if (fits_page) {
        page->x = page->y = 1;
        pack(page, width, height, x, y);
    } else {
        *x = *y = 0;
    }
    return page;
}

bool hl_atlas_image(Atlas* atlas, HlImage image, int width, int height, bool mask, AtlasRegion* region) {
    size_t index = bucket(image, width, height, mask);
    HlTextureFormat format = mask ? HL_TEXTURE_MASK : HL_TEXTURE_RGBA;
    uint64_t revision = hl_image_revision(image);
    for (Slot* slot = atlas->buckets[index]; slot; slot = slot->bucket_next) {
        if (slot->image == image && slot->revision == revision && slot->page->format == format &&
            slot->width == width && slot->height == height) {
            slot->page->used = atlas->frame;
            *region = slot->region;
            return true;
        }
    }
    if (width <= 0 || height <= 0 || (size_t)width > SIZE_MAX / 4 / (size_t)height) return false;
    size_t count = (size_t)width * height * (mask ? 1 : 4);
    uint8_t* pixels = malloc(count);
    Slot* slot = calloc(1, sizeof(*slot));
    int x, y;
    Page* page = NULL;
    if (pixels && slot && hl_image_pixels(image, width, height, mask, pixels))
        page = find_page(atlas, format, width, height, &x, &y);
    bool uploaded = page && hl_gpu_texture_write(page->texture, x, y, width, height, pixels, count);
    free(pixels);
    if (!uploaded) {
        free(slot);
        return false;
    }
    page->used = atlas->frame;
    slot->region = (AtlasRegion){
        page->texture,
        (float)x / page->width, (float)y / page->height,
        (float)(x + width) / page->width, (float)(y + height) / page->height,
        mask,
    };
    slot->image = image;
    hl_image_retain(image);
    slot->revision = revision;
    slot->width = width;
    slot->height = height;
    slot->page = page;
    slot->next = page->slots;
    page->slots = slot;
    slot->bucket_next = atlas->buckets[index];
    atlas->buckets[index] = slot;
    *region = slot->region;
    return true;
}
