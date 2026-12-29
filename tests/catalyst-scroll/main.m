#import <UIKit/UIKit.h>
#import <objc/message.h>

static id scrollMonitor;

typedef struct {
    int delta;
    CGScrollPhase phase;
    CGMomentumScrollPhase momentum;
} WheelSample;

static const WheelSample samples[] = {
    {0, kCGScrollPhaseMayBegin, 0},
    {-4, kCGScrollPhaseBegan, 0},
    {-8, kCGScrollPhaseChanged, 0},
    {-16, kCGScrollPhaseChanged, 0},
    {-24, kCGScrollPhaseChanged, 0},
    {-24, kCGScrollPhaseChanged, 0},
    {0, kCGScrollPhaseEnded, 0},
    {-20, 0, kCGMomentumScrollPhaseBegin},
    {-16, 0, kCGMomentumScrollPhaseContinue},
    {-13, 0, kCGMomentumScrollPhaseContinue},
    {-10, 0, kCGMomentumScrollPhaseContinue},
    {-7, 0, kCGMomentumScrollPhaseContinue},
    {-4, 0, kCGMomentumScrollPhaseContinue},
    {-1, 0, kCGMomentumScrollPhaseContinue},
    {0, 0, kCGMomentumScrollPhaseEnd},
};

static void sendSample(id window, CGPoint center, NSInteger number,
                       bool horizontal, bool edge, bool momentum, size_t index) {
    if (index >= sizeof(samples) / sizeof(samples[0])) return;
    WheelSample sample = samples[index];
    if (sample.momentum && !momentum) return;
    int delta = edge ? -sample.delta : sample.delta;
    int x = horizontal ? delta : 0;
    int y = horizontal ? 0 : delta;
    CGEventRef raw = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitPixel, 2, y, x);
    if (!raw) return;
    CGEventSetTimestamp(raw, clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
    CGEventSetLocation(raw, center);
    CGEventSetIntegerValueField(raw, kCGScrollWheelEventScrollPhase, sample.phase);
    CGEventSetIntegerValueField(raw, kCGScrollWheelEventMomentumPhase, sample.momentum);
    CGEventSetIntegerValueField(raw, kCGMouseEventWindowUnderMousePointer, number);
    CGEventSetIntegerValueField(raw, kCGMouseEventWindowUnderMousePointerThatCanHandleThisEvent, number);

    id (*convert)(id, SEL, CGEventRef) = (void *)objc_msgSend;
    void (*send)(id, SEL, id) = (void *)objc_msgSend;
    id event = convert(NSClassFromString(@"NSEvent"), NSSelectorFromString(@"eventWithCGEvent:"), raw);
    if (event) {
        fprintf(stderr, "%.6f inject %d %d phase %u momentum %u\n",
                CACurrentMediaTime(), x, y, sample.phase, sample.momentum);
        send(window, NSSelectorFromString(@"sendEvent:"), event);
    }
    CFRelease(raw);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        sendSample(window, center, number, horizontal, edge, momentum, index + 1);
    });
}

static void replayScroll(void) {
    id (*get)(id, SEL) = (void *)objc_msgSend;
    NSInteger (*integer)(id, SEL) = (void *)objc_msgSend;
    CGRect (*rectangle)(id, SEL) = (void *)objc_msgSend;
    id app = get(NSClassFromString(@"NSApplication"), NSSelectorFromString(@"sharedApplication"));
    id window = get(app, NSSelectorFromString(@"keyWindow"));
    if (!window) {
        fprintf(stderr, "The reference has no key window\n");
        return;
    }
    NSInteger number = integer(window, NSSelectorFromString(@"windowNumber"));
    CGRect frame = rectangle(window, NSSelectorFromString(@"frame"));
    CGRect display = CGDisplayBounds(CGMainDisplayID());
    CGPoint center = CGPointMake(CGRectGetMidX(frame), CGRectGetMaxY(display) - CGRectGetMidY(frame));
    bool horizontal = [NSProcessInfo.processInfo.arguments containsObject:@"--horizontal"];
    bool edge = [NSProcessInfo.processInfo.arguments containsObject:@"--edge"];
    bool momentum = ![NSProcessInfo.processInfo.arguments containsObject:@"--no-momentum"];
    sendSample(window, center, number, horizontal, edge, momentum, 0);
}

static void monitorScrollEvents(void) {
    Class eventClass = NSClassFromString(@"NSEvent");
    SEL monitor = NSSelectorFromString(@"addLocalMonitorForEventsMatchingMask:handler:");
    if (![eventClass respondsToSelector:monitor]) return;

    id (*addMonitor)(id, SEL, unsigned long long, id (^)(id)) = (void *)objc_msgSend;
    scrollMonitor = addMonitor(eventClass, monitor, 1ULL << 22, ^id(id event) {
        double (*number)(id, SEL) = (void *)objc_msgSend;
        NSUInteger (*phase)(id, SEL) = (void *)objc_msgSend;
        fprintf(stderr, "%.6f wheel %.3f %.3f phase %lu momentum %lu\n",
                CACurrentMediaTime(),
                number(event, NSSelectorFromString(@"scrollingDeltaX")),
                number(event, NSSelectorFromString(@"scrollingDeltaY")),
                (unsigned long)phase(event, NSSelectorFromString(@"phase")),
                (unsigned long)phase(event, NSSelectorFromString(@"momentumPhase")));
        return event;
    });
}

@interface ScrollProbe : UIViewController <UIScrollViewDelegate>
@end

@implementation ScrollProbe
- (void)viewDidLoad {
    [super viewDidLoad];
    monitorScrollEvents();
    UIScrollView *scroll = [[UIScrollView alloc] initWithFrame:self.view.bounds];
    scroll.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    scroll.contentSize = CGSizeMake(4000, 3600);
    scroll.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
    scroll.backgroundColor = UIColor.systemBackgroundColor;
    scroll.delegate = self;
    [self.view addSubview:scroll];
    for (NSInteger row = 0; row < 36; row++) {
        for (NSInteger column = 0; column < 20; column++) {
            UILabel *label = [[UILabel alloc] initWithFrame:CGRectMake(column * 200, row * 100, 198, 98)];
            label.backgroundColor = UIColor.secondarySystemBackgroundColor;
            label.text = [NSString stringWithFormat:@"%ld, %ld", (long)column, (long)row];
            label.textAlignment = NSTextAlignmentCenter;
            [scroll addSubview:label];
        }
    }
    fprintf(stderr, "rate %.6f\n", scroll.decelerationRate);
    bool edge = [NSProcessInfo.processInfo.arguments containsObject:@"--edge"];
    scroll.contentOffset = edge ? CGPointMake(0, 0) : CGPointMake(400, 800);
}

- (void)scrollViewDidScroll:(UIScrollView *)scroll {
    fprintf(stderr, "%.6f offset %.3f %.3f tracking %d dragging %d decelerating %d\n",
            CACurrentMediaTime(), scroll.contentOffset.x, scroll.contentOffset.y,
            scroll.tracking, scroll.dragging, scroll.decelerating);
}

- (void)scrollViewWillEndDragging:(UIScrollView *)scroll
                     withVelocity:(CGPoint)velocity
              targetContentOffset:(inout CGPoint *)target {
    fprintf(stderr, "%.6f release %.3f %.3f target %.3f %.3f\n",
            CACurrentMediaTime(), velocity.x, velocity.y, target->x, target->y);
}
@end

@interface ScrollScene : UIResponder <UIWindowSceneDelegate>
@property (nonatomic, strong) UIWindow *window;
@end

@implementation ScrollScene
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
      options:(UISceneConnectionOptions *)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController = [[ScrollProbe alloc] init];
    [self.window makeKeyAndVisible];
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--replay"]) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            replayScroll();
        });
    }
}
@end

@interface ScrollApplication : UIResponder <UIApplicationDelegate>
@end

@implementation ScrollApplication
- (UISceneConfiguration *)application:(UIApplication *)application
 configurationForConnectingSceneSession:(UISceneSession *)session
                             options:(UISceneConnectionOptions *)options {
    UISceneConfiguration *configuration = [[UISceneConfiguration alloc] initWithName:nil sessionRole:session.role];
    configuration.delegateClass = ScrollScene.class;
    return configuration;
}
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(ScrollApplication.class));
    }
}
