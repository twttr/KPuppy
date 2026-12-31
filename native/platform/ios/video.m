/* See video.h: AVPlayer, in a view under SDL's, which is clear where nothing is drawn. All of it on the main thread, where SDL's loop runs too;
 * video_info(), asked for every frame, also does what waits for the film to be ready. */
#import <AVFoundation/AVFoundation.h>
#import <AVKit/AVKit.h>
#import <UIKit/UIKit.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <stdio.h>
#include <string.h>

#include "log.h"
#include "serve.h"
#include "video.h"
#include "words.h"

@interface Small : NSObject <AVPictureInPictureControllerDelegate>
@end

@interface Film : UIView
@end
@implementation Film
+ (Class)layerClass { return AVPlayerLayer.class; }
@end

static Film *under;
static AVPlayer *player; /* one for all the films: a TV they're shown on stays with it */
static AVRoutePickerView *screens;
static AVPlayerItem *item;
static AVMediaSelectionGroup *voices;
static NSString *wrong; /* why it broke off, told by a notification */
static VideoInfo info;
static NSUInteger told; /* of the film's errors, how many are in the log */
static int from, track, begun, paused, ended;
static AVPictureInPictureController *small; /* the window over other apps, which the system opens as the app goes behind them */
static Small *small_tells;
static int small_on, small_asked, small_back; /* asked: by the app's button, so it stays when the app is in front; back: its own button was pressed */
static int dark_from; /* ms: since there it has played with no picture; -1: it hasn't */
static void empty(void);
static int seek_to = -1, seeks; /* the player tells the place before until it's there */

@implementation Small
- (void)pictureInPictureControllerWillStartPictureInPicture:(AVPictureInPictureController *)c { small_on = 1; small_back = 0; say("video: in a small window"); }
- (void)pictureInPictureControllerDidStopPictureInPicture:(AVPictureInPictureController *)c { small_on = 0; if (!item) empty(); say("video: the small window is closed"); }
- (void)pictureInPictureController:(AVPictureInPictureController *)c failedToStartPictureInPictureWithError:(NSError *)e { small_on = 0; small_back = 1; say("video: no small window: %s", e.localizedDescription.UTF8String); }
- (void)pictureInPictureController:(AVPictureInPictureController *)c restoreUserInterfaceForPictureInPictureStopWithCompletionHandler:(void (^)(BOOL))done { small_back = 1; done(YES); }
@end

const int video_alone = 0;
int video_floats(void) { return small_back ? -1 : small_on ? 2 : small.pictureInPicturePossible && player.timeControlStatus != AVPlayerTimeControlStatusPaused; }
int video_small(int on)
{
    if (on && !small.pictureInPicturePossible) return 0;
    small_asked = on;
    small_back = 0;
    if (on) [small startPictureInPicture];
    else if (small_on) [small stopPictureInPicture];
    return 1;
}
int video_casts(void) { return CASTS_BY_AIRPLAY; }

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
    /* Apple lets only a button of its own open the list. It's clear, under the one the app draws, where the list then points */
    screens = [[AVRoutePickerView alloc] initWithFrame:CGRectMake(window.bounds.size.width - 100, 24, 44, 32)];
    screens.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin | UIViewAutoresizingFlexibleBottomMargin;
    screens.tintColor = screens.activeTintColor = UIColor.clearColor;
    screens.prioritizesVideoDevices = YES;
    [under addSubview:screens];
}

void video_start(void)
{
    NSNotificationCenter *heard = NSNotificationCenter.defaultCenter;
    [heard addObserverForName:AVPlayerItemDidPlayToEndTimeNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (n.object == item) ended = 1;
    }];
    [heard addObserverForName:UIApplicationDidBecomeActiveNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        if (small_on && !small_asked) [small stopPictureInPicture]; /* (any sooner it doesn't) */
    }];
    [heard addObserverForName:AVPlayerItemFailedToPlayToEndTimeNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) {
        NSError *e = n.userInfo[AVPlayerItemFailedToPlayToEndTimeErrorKey];
        if (n.object == item) wrong = e.localizedDescription ?: @"it broke off";
    }];
}

void video_cast(void)
{
    for (UIView *v in screens.subviews) {
        if (![v isKindOfClass:UIButton.class]) continue;
        [(UIButton *)v sendActionsForControlEvents:UIControlEventTouchUpInside];
        say("video: the list of screens");
        return;
    }
    say("video: no list of screens");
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

static void empty(void)
{
    [player replaceCurrentItemWithPlayerItem:nil];
    ((AVPlayerLayer *)under.layer).player = nil;
}

void video_stop(void)
{
    @autoreleasepool {
        seeks++;
        seek_to = -1;
        [player pause];
        item = nil;
        if (!small_on) empty(); /* (the window would close between two episodes) */
        voices = nil;
        wrong = nil;
        info.state = VIDEO_OFF;
    }
}

void video_play(const char *url, int from_ms, int voice)
{
    video_stop();
    @autoreleasepool {
        [AVAudioSession.sharedInstance setCategory:AVAudioSessionCategoryPlayback mode:AVAudioSessionModeMoviePlayback routeSharingPolicy:AVAudioSessionRouteSharingPolicyLongFormVideo options:0 error:NULL];
        [AVAudioSession.sharedInstance setActive:YES error:NULL];
        memset(&info, 0, sizeof info);
        info.state = VIDEO_LOADING;
        from = from_ms, track = voice;
        begun = paused = ended = 0;
        told = 0;
        dark_from = -1;
        NSURL *address = [NSURL URLWithString:*url == '/' ? serve_file(@(url)) : @(url)]; /* AVPlayer takes no playlist from the disk */
        if (!address) {
            wrong = @"not an address";
            return;
        }
        AVURLAsset *asset = [AVURLAsset URLAssetWithURL:address options:@{ AVURLAssetHTTPUserAgentKey: @"KPuppy/" KPUPPY_VERSION }];
        item = [AVPlayerItem playerItemWithAsset:asset];
        if (!player) player = [[AVPlayer alloc] init];
        [player replaceCurrentItemWithPlayerItem:item];
        player.appliesMediaSelectionCriteriaAutomatically = NO; /* the app chooses the voice, and draws the subtitles */
        ((AVPlayerLayer *)under.layer).player = player;
        if (!small && AVPictureInPictureController.isPictureInPictureSupported) {
            small = [[AVPictureInPictureController alloc] initWithPlayerLayer:(AVPlayerLayer *)under.layer];
            small.delegate = small_tells = [Small new];
            if (@available(iOS 14.2, *)) small.canStartPictureInPictureAutomaticallyFromInline = YES;
        }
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
        NSArray<AVPlayerItemErrorLogEvent *> *errors = item.errorLog.events; /* those that don't end it, too: a TV tells why it loads no further */
        for (; told < errors.count; told++) say("video: %s %ld %s", errors[told].errorDomain.UTF8String, (long)errors[told].errorStatusCode, errors[told].errorComment.UTF8String ?: "");
        if (item.status == AVPlayerItemStatusReadyToPlay && !begun) {
            begun = 1;
            if (from > 0) seek(from); /* a channel begins where it is now */
        }
        int away = player.externalPlaybackActive, was_away = info.cast[0] != 0;
        if (begun && seek_to < 0 && (away || small_on || ((AVPlayerLayer *)under.layer).readyForDisplay)) info.shown = 1;
        /* AVPlayer plays the sound alone when it can't decode the picture, and calls that no error */
        if (info.shown || !begun || seek_to >= 0 || UIApplication.sharedApplication.applicationState != UIApplicationStateActive) dark_from = -1;
        else if (dark_from < 0) dark_from = ms(item.currentTime);
        else if (!wrong && ms(item.currentTime) - dark_from > 4000) {
            wrong = @(T("Это устройство не показывает картинку такого видео"));
            [player pause];
        }
        if (away != was_away) {
            snprintf(info.cast, sizeof info.cast, "%s", away ? AVAudioSession.sharedInstance.currentRoute.outputs.firstObject.portName.UTF8String ?: "TV" : "");
            say("video: shown %s", away ? "on a TV" : "here");
        }
        int waits = info.shown && player.timeControlStatus == AVPlayerTimeControlStatusWaitingToPlayAtSpecifiedRate;
        if (waits != info.buffering) say("video: %s", waits ? player.reasonForWaitingToPlay.UTF8String ?: "waits" : "goes on");
        info.buffering = waits;
        if (small_on) paused = player.timeControlStatus == AVPlayerTimeControlStatusPaused; /* (it has buttons of its own) */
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
