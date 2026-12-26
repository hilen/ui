#import <UIKit/UIKit.h>
#import <SafariServices/SafariServices.h>
#include <stdatomic.h>
#include "hilen_ui.h"

__asm__(".linker_option \"-framework\", \"SafariServices\"");

static SFSafariViewController *sign_in_page;
static atomic_bool sign_in_dismissed;

@interface HilenSignInPageDelegate : NSObject <SFSafariViewControllerDelegate>
@end

@implementation HilenSignInPageDelegate
- (void)safariViewControllerDidFinish:(SFSafariViewController *)controller {
    if (sign_in_page == controller) {
        sign_in_page = nil;
        atomic_store(&sign_in_dismissed, true);
    }
}
@end

const char *hl_ui_open_sign_in_page(const char *url) {
    if (!NSThread.isMainThread) {
        __block const char *result;
        dispatch_sync(dispatch_get_main_queue(), ^{ result = hl_ui_open_sign_in_page(url); });
        return result;
    }
    if (sign_in_page) return "a sign-in page is already open";
    NSString *address = [NSString stringWithUTF8String:url];
    NSURL *page = address ? [NSURL URLWithString:address] : nil;
    if (!page.host || !([page.scheme isEqualToString:@"https"] || [page.scheme isEqualToString:@"http"]))
        return "invalid sign-in address";
    UIViewController *presenter = nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (scene.activationState != UISceneActivationStateForegroundActive ||
            ![scene isKindOfClass:UIWindowScene.class]) continue;
        presenter = ((UIWindowScene *)scene).keyWindow.rootViewController;
        if (presenter) break;
    }
    if (!presenter) return "no active window for sign-in";
    while (presenter.presentedViewController) presenter = presenter.presentedViewController;
    static HilenSignInPageDelegate *delegate;
    if (!delegate) delegate = [HilenSignInPageDelegate new];
    atomic_store(&sign_in_dismissed, false);
    sign_in_page = [[SFSafariViewController alloc] initWithURL:page];
    sign_in_page.delegate = delegate;
    sign_in_page.modalPresentationStyle = UIModalPresentationFullScreen;
    [presenter presentViewController:sign_in_page animated:YES completion:nil];
    return "";
}

bool hl_ui_sign_in_page_dismissed(void) { return atomic_load(&sign_in_dismissed); }

void hl_ui_close_sign_in_page(void) {
    if (!NSThread.isMainThread) {
        dispatch_sync(dispatch_get_main_queue(), ^{ hl_ui_close_sign_in_page(); });
        return;
    }
    SFSafariViewController *page = sign_in_page;
    sign_in_page = nil;
    atomic_store(&sign_in_dismissed, false);
    [page dismissViewControllerAnimated:YES completion:nil];
}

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
