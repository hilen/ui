#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

char *hl_macos_take_link(void);

static void dispatch_link(NSString *url) {
    NSAppleEventDescriptor *event = [NSAppleEventDescriptor appleEventWithEventClass:kInternetEventClass
                                                                             eventID:kAEGetURL
                                                                    targetDescriptor:NSAppleEventDescriptor.currentProcessDescriptor
                                                                            returnID:kAutoGenerateReturnID
                                                                       transactionID:kAnyTransactionID];
    [event setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:url] forKeyword:keyDirectObject];
    AppleEvent reply = {typeNull, NULL};
    OSErr result = [NSAppleEventManager.sharedAppleEventManager dispatchRawAppleEvent:event.aeDesc
                                                                          withRawReply:&reply handlerRefCon:(SRefCon)&reply];
    assert(result == noErr);
    AEDisposeDesc(&reply);
}

int main(void) {
    @autoreleasepool {
        [NSNotificationCenter.defaultCenter postNotificationName:NSApplicationWillFinishLaunchingNotification object:nil];
        dispatch_link(@"shopping://invite/one");
        dispatch_link(@"");
        dispatch_link(@"shopping://invite/two");
        char *first = hl_macos_take_link();
        char *second = hl_macos_take_link();
        assert(first && !strcmp(first, "shopping://invite/one"));
        assert(second && !strcmp(second, "shopping://invite/two"));
        assert(!hl_macos_take_link());
        free(first);
        free(second);
    }
    return 0;
}
