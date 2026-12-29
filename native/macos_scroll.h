#ifndef HILEN_MACOS_SCROLL_H
#define HILEN_MACOS_SCROLL_H

typedef enum {
    HL_TRACKPAD_BEGAN = 32,
    HL_TRACKPAD_CHANGED,
    HL_TRACKPAD_ENDED,
    HL_TRACKPAD_CANCELLED,
} HlTrackpadPhase;

typedef void (*HlTrackpadInput)(void*, HlTrackpadPhase, float, float, float, float, double);

void* hl_macos_scroll_watch(void* window, HlTrackpadInput input, void* context);
void hl_macos_scroll_unwatch(void* monitor);

#endif
