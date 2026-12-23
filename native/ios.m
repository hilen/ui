#import <UIKit/UIKit.h>
#include "hilen_ui.h"

static unsigned requests;
static bool active = true;

static void update_display(void) {
    bool awake = requests && active;
    dispatch_async(dispatch_get_main_queue(), ^{
        UIApplication.sharedApplication.idleTimerDisabled = awake;
    });
}

bool hl_screen_acquire(void) {
    requests++;
    update_display();
    return true;
}

void hl_screen_release(void) {
    if (requests) requests--;
    update_display();
}

bool hl_screen_awake(void) {
    return requests && active;
}

void hl_screen_active(bool value) {
    active = value;
    update_display();
}
