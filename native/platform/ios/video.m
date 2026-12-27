/* See video.h: AVPlayer, in a view under SDL's, which is clear where nothing is drawn. All of it on the main thread, where SDL's loop runs too;
 * video_info(), asked for every frame, also does what waits for the film to be ready. */
#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <stdio.h>
#include <string.h>

#include "log.h"
#include "video.h"

@interface Film : UIView
@end
@implementation Film
+ (Class)layerClass { return AVPlayerLayer.class; }
@end

static Film *under;
static AVPlayer *player;
static AVPlayerItem *item;
static AVMediaSelectionGroup *voices;
static NSString *wrong; /* why it broke off, told by a notification */
static VideoInfo info;
static int from, track, begun, paused, ended;
static int seek_to = -1, seeks; /* the player tells the place before until it's there */

const int video_alone = 0;

void video_see_through(SDL_Window *win)
{
    SDL_SysWMinfo its;
    SDL_VERSION(&its.version);
    if (!SDL_GetWindowWMInfo(win, &its)) return;
    UIWindow *window = its.info.uikit.window;
    UIView *drawn = window.rootViewController.view;
    drawn.opaque = drawn.layer.opaque = NO;
    drawn.backgroundColor = UIColor.clearColor;
    under = [[Film alloc] initWithFrame:window.bounds];
    under.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    under.backgroundColor = UIColor.blackColor;
    [window insertSubview:under atIndex:0];
}

void video_start(void)
{
    NSNotificationCenter *heard = NSNotificationCenter.defaultCenter;
    [heard addObserverForName:AVPlayerItemDidPlayToEndTimeNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (n.object == item) ended = 1;
    }];
    [heard addObserverForName:AVPlayerItemFailedToPlayToEndTimeNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        NSError *e = n.userInfo[AVPlayerItemFailedToPlayToEndTimeErrorKey];
        if (n.object == item) wrong = e.localizedDescription ?: @"it broke off";
    }];
}

static void seek(int ms)
{
    int its = ++seeks;
    seek_to = ms;
    ended = 0;
    [item seekToTime:CMTimeMake(ms, 1000) toleranceBefore:CMTimeMake(1, 1) toleranceAfter:CMTimeMake(1, 1) completionHandler:^(BOOL done) {
        dispatch_async(dispatch_get_main_queue(), ^{ if (its == seeks) seek_to = -1; });
    }];
}

void video_stop(void)
{
    @autoreleasepool {
        seeks++;
        seek_to = -1;
        [player pause];
        [player replaceCurrentItemWithPlayerItem:nil];
        ((AVPlayerLayer *)under.layer).player = nil;
        player = nil;
        item = nil;
        voices = nil;
        wrong = nil;
        info.state = VIDEO_OFF;
    }
}

void video_play(const char *url, int from_ms, int voice)
{
    video_stop();
    @autoreleasepool {
        [AVAudioSession.sharedInstance setCategory:AVAudioSessionCategoryPlayback mode:AVAudioSessionModeMoviePlayback options:0 error:NULL];
        [AVAudioSession.sharedInstance setActive:YES error:NULL];
        memset(&info, 0, sizeof info);
        info.state = VIDEO_LOADING;
        from = from_ms, track = voice;
        begun = paused = ended = 0;
        NSURL *address = [NSURL URLWithString:@(url)];
        if (!address) {
            wrong = @"not an address";
            return;
        }
        AVURLAsset *asset = [AVURLAsset URLAssetWithURL:address options:@{ AVURLAssetHTTPUserAgentKey: @"KPuppy/" KPUPPY_VERSION }];
        item = [AVPlayerItem playerItemWithAsset:asset];
        player = [AVPlayer playerWithPlayerItem:item];
        player.appliesMediaSelectionCriteriaAutomatically = NO; /* the app chooses the voice, and draws the subtitles */
        ((AVPlayerLayer *)under.layer).player = player;
        AVPlayerItem *its = item;
        [asset loadMediaSelectionGroupForMediaCharacteristic:AVMediaCharacteristicAudible completionHandler:^(AVMediaSelectionGroup *found, NSError *e) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (its != item || !found) return;
                voices = found;
                info.voices = 0;
                for (AVMediaSelectionOption *o in found.options) {
                    if (info.voices == (int)(sizeof info.voice / sizeof *info.voice)) break;
                    snprintf(info.voice[info.voices++].lang, sizeof info.voice->lang, "%s", o.locale.languageCode.UTF8String ?: "");
                    say("video: voice %d: %s, %s", info.voices, o.extendedLanguageTag.UTF8String ?: "?", o.displayName.UTF8String);
                }
                if (track >= 0) video_voice(track);
            });
        }];
        [player play];
    }
}

void video_pause(int on)
{
    paused = on;
    if (on) [player pause];
    else [player play];
}

void video_seek(int ms) { seek(ms < 0 ? 0 : ms); }

void video_voice(int k)
{
    track = k;
    if (voices && k >= 0 && k < (int)voices.options.count) [item selectMediaOption:voices.options[(NSUInteger)k] inMediaSelectionGroup:voices];
}

void video_quit(void) { video_stop(); }

static int ms(CMTime t) { return CMTIME_IS_NUMERIC(t) ? (int)(CMTimeGetSeconds(t) * 1000) : 0; }

VideoInfo video_info(void)
{
    if (info.state == VIDEO_OFF) return info;
    @autoreleasepool {
        VideoState was = info.state;
        int was_shown = info.shown;
        if (item.status == AVPlayerItemStatusFailed && !wrong) {
            AVPlayerItemErrorLogEvent *last = item.errorLog.events.lastObject;
            wrong = [NSString stringWithFormat:@"%@ %ld %@", item.error.domain, (long)item.error.code, last.errorComment ?: item.error.localizedDescription];
        }
        if (item.status == AVPlayerItemStatusReadyToPlay && !begun) {
            begun = 1;
            if (from > 0) seek(from); /* a channel begins where it is now */
        }
        if (begun && seek_to < 0 && ((AVPlayerLayer *)under.layer).readyForDisplay) info.shown = 1;
        info.buffering = info.shown && player.timeControlStatus == AVPlayerTimeControlStatusWaitingToPlayAtSpecifiedRate;
        info.position = seek_to >= 0 ? seek_to : begun ? ms(item.currentTime) : from;
        info.duration = ms(item.duration);
        info.at = SDL_GetTicks();
        info.state = wrong ? VIDEO_FAILED : ended ? VIDEO_ENDED : !info.shown ? VIDEO_LOADING
                   : paused || player.timeControlStatus == AVPlayerTimeControlStatusPaused ? VIDEO_PAUSED : VIDEO_PLAYING;
        if (wrong) snprintf(info.error, sizeof info.error, "%s", wrong.UTF8String);
        static const char *const names[] = { "off", "loading", "playing", "paused", "ended", "failed" };
        if (info.state != was || info.shown != was_shown) {
            CGSize size = item.presentationSize;
            say("video: %s%s, at %.1f of %.1f s, %.0fx%.0f %s", names[info.state], info.shown ? ", shown" : "", info.position / 1000.0, info.duration / 1000.0, size.width, size.height, info.error);
        }
    }
    return info;
}
