#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>

__asm__(".linker_option \"-framework\", \"AppKit\"");

static NSMutableArray<NSString *> *pending_links;

@interface HilenUrlReceiver : NSObject
- (void)registerHandler:(NSNotification *)notification;
- (void)receive:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply;
@end

@implementation HilenUrlReceiver
- (void)registerHandler:(NSNotification *)notification {
    [NSAppleEventManager.sharedAppleEventManager setEventHandler:self
                                                   andSelector:@selector(receive:reply:)
                                                 forEventClass:kInternetEventClass
                                                    andEventID:kAEGetURL];
}

- (void)receive:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply {
    NSString *url = [event paramDescriptorForKeyword:keyDirectObject].stringValue;
    if (url.length) [pending_links addObject:url];
}
@end

static HilenUrlReceiver *receiver;

__attribute__((constructor)) static void listen_for_urls(void) {
    @autoreleasepool {
        pending_links = [NSMutableArray new];
        receiver = [HilenUrlReceiver new];
        // AppKit sets its handlers before this notification and delivers the launch URL after it.
        [NSNotificationCenter.defaultCenter addObserver:receiver
                                              selector:@selector(registerHandler:)
                                                  name:NSApplicationWillFinishLaunchingNotification
                                                object:nil];
    }
}

char *hl_macos_take_link(void) {
    @autoreleasepool {
        NSString *url = pending_links.firstObject;
        if (!url) return NULL;
        const char *text = url.UTF8String;
        char *copy = text ? strdup(text) : NULL;
        [pending_links removeObjectAtIndex:0];
        return copy;
    }
}
