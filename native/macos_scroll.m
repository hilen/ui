#import <AppKit/AppKit.h>
#include "macos_scroll.h"

void* hl_macos_scroll_watch(void* window, HlTrackpadInput input, void* context) {
    NSWindow* target = (__bridge NSWindow*)window;
    if (!target) return NULL;
    id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskScrollWheel
                                                       handler:^NSEvent*(NSEvent* event) {
        if (event.window != target || !event.hasPreciseScrollingDeltas) return event;
        if (event.momentumPhase != NSEventPhaseNone) return nil;

        NSEventPhase phase = event.phase;
        if (phase == NSEventPhaseNone) return event;
        if (phase == NSEventPhaseMayBegin) return nil;
        HlTrackpadPhase kind = HL_TRACKPAD_CHANGED;
        if (phase & NSEventPhaseCancelled) kind = HL_TRACKPAD_CANCELLED;
        else if (phase & NSEventPhaseEnded) kind = HL_TRACKPAD_ENDED;
        else if (phase & NSEventPhaseBegan) kind = HL_TRACKPAD_BEGAN;

        NSView* view = target.contentView;
        NSPoint point = [view convertPoint:event.locationInWindow fromView:nil];
        if (!view.isFlipped) point.y = NSHeight(view.bounds) - point.y;
        input(context, kind, point.x, point.y, event.scrollingDeltaX, event.scrollingDeltaY, event.timestamp);
        return nil;
    }];
    return (__bridge_retained void*)monitor;
}

void hl_macos_scroll_unwatch(void* monitor) {
    if (monitor) [NSEvent removeMonitor:(__bridge_transfer id)monitor];
}
