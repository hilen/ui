#import <UIKit/UIKit.h>
#import <AuthenticationServices/AuthenticationServices.h>
#include <stdatomic.h>
#include "hilen_ui.h"

__asm__(".linker_option \"-framework\", \"AuthenticationServices\"");

static ASWebAuthenticationSession *sign_in_page;
static atomic_bool sign_in_dismissed;
static NSUInteger sign_in_attempt;

@interface HilenSignInPresenter : NSObject <ASWebAuthenticationPresentationContextProviding>
@property(nonatomic, strong) UIWindow *window;
@end

@implementation HilenSignInPresenter
- (ASPresentationAnchor)presentationAnchorForWebAuthenticationSession:(ASWebAuthenticationSession *)session {
    return self.window;
}
@end

static HilenSignInPresenter *sign_in_presenter;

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
    UIWindow *window = nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (scene.activationState != UISceneActivationStateForegroundActive ||
            ![scene isKindOfClass:UIWindowScene.class]) continue;
        window = ((UIWindowScene *)scene).keyWindow;
        if (window) break;
    }
    if (!window) return "no active window for sign-in";
    sign_in_presenter = [HilenSignInPresenter new];
    sign_in_presenter.window = window;
    atomic_store(&sign_in_dismissed, false);
    NSUInteger attempt = ++sign_in_attempt;
    // The local HTTP listener receives the callback and closes the session.
    sign_in_page = [[ASWebAuthenticationSession alloc] initWithURL:page callbackURLScheme:nil
        completionHandler:^(NSURL *callback, NSError *error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (attempt != sign_in_attempt || !sign_in_page) return;
                sign_in_page = nil;
                sign_in_presenter = nil;
                atomic_store(&sign_in_dismissed, true);
            });
        }];
    sign_in_page.presentationContextProvider = sign_in_presenter;
    if (![sign_in_page start]) {
        sign_in_page = nil;
        sign_in_presenter = nil;
        return "cannot start the sign-in session";
    }
    return "";
}

bool hl_ui_sign_in_page_dismissed(void) { return atomic_load(&sign_in_dismissed); }

void hl_ui_close_sign_in_page(void) {
    if (!NSThread.isMainThread) {
        dispatch_sync(dispatch_get_main_queue(), ^{ hl_ui_close_sign_in_page(); });
        return;
    }
    ASWebAuthenticationSession *page = sign_in_page;
    sign_in_page = nil;
    [page cancel];
    sign_in_presenter = nil;
    atomic_store(&sign_in_dismissed, false);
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
