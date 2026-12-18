#import <MediaPlayer/MediaPlayer.h>
#include "hilen_ui.h"

__asm__(".linker_option \"-framework\", \"MediaPlayer\"");
__asm__(".linker_option \"-framework\", \"Foundation\"");
__asm__(".linker_option \"-lobjc\"");

static NSMutableArray<NSArray *> *bindings;
static NSMutableArray<NSArray<NSNumber *> *> *commands;

void hl_media_command(int32_t kind, double position) {
    @synchronized (commands) {
        [commands addObject:@[@(kind), @(position)]];
    }
}

static void bind_command(MPRemoteCommand *command, int32_t kind) {
    command.enabled = YES;
    id handler = [command addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
        double seconds = 0;
        if ([event isKindOfClass:MPChangePlaybackPositionCommandEvent.class])
            seconds = ((MPChangePlaybackPositionCommandEvent *)event).positionTime;
        hl_media_command(kind, seconds);
        return MPRemoteCommandHandlerStatusSuccess;
    }];
    [bindings addObject:@[command, handler]];
}

void hl_media_set(const char *title, const char *artist, const char *album, double duration) {
    @autoreleasepool {
        if (!bindings) {
            bindings = [NSMutableArray new];
            commands = [NSMutableArray new];
            MPRemoteCommandCenter *center = MPRemoteCommandCenter.sharedCommandCenter;
            bind_command(center.playCommand, 1);
            bind_command(center.pauseCommand, 2);
            bind_command(center.togglePlayPauseCommand, 3);
            bind_command(center.stopCommand, 4);
            bind_command(center.nextTrackCommand, 5);
            bind_command(center.previousTrackCommand, 6);
            bind_command(center.changePlaybackPositionCommand, 7);
        }
        NSMutableDictionary *info = [NSMutableDictionary dictionary];
        if (*title) info[MPMediaItemPropertyTitle] = @(title);
        if (*artist) info[MPMediaItemPropertyArtist] = @(artist);
        if (*album) info[MPMediaItemPropertyAlbumTitle] = @(album);
        if (duration > 0) info[MPMediaItemPropertyPlaybackDuration] = @(duration);
        MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = info;
    }
}

void hl_media_playback(bool playing, double position) {
    @autoreleasepool {
        MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
        NSMutableDictionary *info = [center.nowPlayingInfo mutableCopy];
        info[MPNowPlayingInfoPropertyElapsedPlaybackTime] = @(position);
        info[MPNowPlayingInfoPropertyPlaybackRate] = @(playing ? 1.0 : 0.0);
        center.nowPlayingInfo = info;
        center.playbackState = playing ? MPNowPlayingPlaybackStatePlaying : MPNowPlayingPlaybackStatePaused;
    }
}

int32_t hl_media_next(void) {
    @synchronized (commands) {
        return commands.firstObject.firstObject.intValue;
    }
}

double hl_media_take(void) {
    @synchronized (commands) {
        double position = commands.firstObject.lastObject.doubleValue;
        if (commands.count) [commands removeObjectAtIndex:0];
        return position;
    }
}

bool hl_media_matches(const char *title, double duration, double position, bool playing) {
    @autoreleasepool {
        MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
        NSDictionary *info = center.nowPlayingInfo;
        return [info[MPMediaItemPropertyTitle] isEqualToString:@(title)]
            && [info[MPMediaItemPropertyPlaybackDuration] doubleValue] == duration
            && [info[MPNowPlayingInfoPropertyElapsedPlaybackTime] doubleValue] == position
            && (center.playbackState == MPNowPlayingPlaybackStatePlaying) == playing;
    }
}

void hl_media_clear(void) {
    @autoreleasepool {
        for (NSArray *binding in bindings) {
            MPRemoteCommand *command = binding.firstObject;
            [command removeTarget:binding.lastObject];
        }
        bindings = nil;
        @synchronized (commands) { [commands removeAllObjects]; }
        MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
        center.nowPlayingInfo = nil;
        center.playbackState = MPNowPlayingPlaybackStateStopped;
    }
}

bool hl_media_empty(void) {
    @autoreleasepool { return MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo == nil; }
}
