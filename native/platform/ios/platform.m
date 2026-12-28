/* An iPad or an iPhone. See platform.h. */
#import <AVFoundation/AVFoundation.h>
#import <ImageIO/ImageIO.h>
#import <MediaPlayer/MediaPlayer.h>
#import <UIKit/UIKit.h>
#include <SDL.h>
#include <os/log.h>
#include <stdio.h>
#include <stdlib.h>

#include "log.h"
#include "platform.h"

const unsigned platform_window = SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_BORDERLESS; /* all of the screen's pixels; no status bar */
const char *platform_name = "iPad";
const char *const platform_data = NULL;
const char *const platform_tmp = NULL; /* (the system has the log: Console on a Mac) */
const int platform_colours = 0;

static MPVolumeView *sound; /* the system's own slider, out of sight: the only way to the iPad's volume. While it's there the system shows no level of its own. */

/* SDL calls the window minimized as soon as something of the system's lies over it, Control Center or the list of TVs: the app is still seen then */
static int heard(void *data, SDL_Event *e) { return e->type != SDL_WINDOWEVENT || e->window.event != SDL_WINDOWEVENT_MINIMIZED; }

void platform_start(char *base, size_t cap)
{
    if (platform_small()) platform_name = "iPhone";
    sound = [[MPVolumeView alloc] initWithFrame:CGRectMake(-2000, -2000, 200, 40)];
    [UIApplication.sharedApplication.delegate.window addSubview:sound];
    char *found = SDL_GetBasePath();
    snprintf(base, cap, "%s", found ? found : "./");
    SDL_free(found);
    SDL_SetEventFilter(heard, NULL);
    SDL_EnableScreenSaver(); /* (the film keeps the screen on by itself) */
}

void platform_version(char *out, size_t cap)
{
    @autoreleasepool {
        UIDevice *it = UIDevice.currentDevice;
        snprintf(out, cap, "%s %s", it.systemName.UTF8String, it.systemVersion.UTF8String);
    }
}

void platform_locale(char *out, size_t cap)
{
    @autoreleasepool {
        snprintf(out, cap, "%s", NSLocale.preferredLanguages.firstObject.UTF8String ?: "");
    }
}

static float volume(float to)
{
    if (to < 0) return AVAudioSession.sharedInstance.outputVolume;
    for (UIView *v in sound.subviews) {
        if (![v isKindOfClass:UISlider.class]) continue;
        ((UISlider *)v).value = to;
        [(UISlider *)v sendActionsForControlEvents:UIControlEventValueChanged];
        return to;
    }
    return -1;
}

/* shortcut: the light is the whole iPad's and stays so afterwards, put it back on leaving if that's a bother */
float platform_level(int loud, float to)
{
    @autoreleasepool {
        if (loud) return volume(to);
        if (to >= 0) UIScreen.mainScreen.brightness = to;
        return to >= 0 ? to : (float)UIScreen.mainScreen.brightness;
    }
}

int platform_touch(void) { return 1; }
int platform_small(void) { return UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPhone; }

int platform_side(void)
{
    @autoreleasepool {
        UIEdgeInsets in = UIApplication.sharedApplication.delegate.window.safeAreaInsets;
        CGSize size = UIApplication.sharedApplication.delegate.window.bounds.size;
        return (int)ceil(size.height > size.width ? fmax(in.top, in.bottom) : fmax(in.left, in.right));
    }
}

void platform_log(const char *line) { os_log(OS_LOG_DEFAULT, "KPuppy: %{public}s", line); }
int platform_key(int sym) { return sym; }
const char *platform_typed(const char *text) { return text; }

/* shortcut: as on Android, the wide pictures stay on the disk as they came */
char *platform_jpeg(const unsigned char *rgba, int w, int h, size_t *len) { return NULL; }

unsigned char *platform_picture(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    unsigned char *rgba = NULL;
    @autoreleasepool {
        NSData *data = [NSData dataWithBytesNoCopy:(void *)file length:len freeWhenDone:NO];
        CGImageSourceRef from = CGImageSourceCreateWithData((__bridge CFDataRef)data, NULL);
        NSDictionary *its = from ? CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(from, 0, NULL)) : nil;
        double iw = [its[(id)kCGImagePropertyPixelWidth] doubleValue], ih = [its[(id)kCGImagePropertyPixelHeight] doubleValue];
        CGImageRef image = NULL;
        if (iw > 0 && ih > 0 && iw * ih <= MOST_PIXELS) {
            double s = fmin(1, fmax(fit_w / iw, fit_h / ih));
            image = CGImageSourceCreateThumbnailAtIndex(from, 0, (__bridge CFDictionaryRef)@{
                (id)kCGImageSourceCreateThumbnailFromImageAlways: @YES, (id)kCGImageSourceShouldCacheImmediately: @YES,
                (id)kCGImageSourceThumbnailMaxPixelSize: @(ceil(fmax(iw, ih) * s)) });
        }
        if (image) {
            size_t to_w = CGImageGetWidth(image), to_h = CGImageGetHeight(image);
            CGColorSpaceRef colours = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            rgba = calloc(to_h, to_w * 4);
            /* (what's see-through comes multiplied by its alpha: posters and backgrounds never are) */
            CGContextRef c = rgba ? CGBitmapContextCreate(rgba, to_w, to_h, 8, to_w * 4, colours, (CGBitmapInfo)kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big) : NULL;
            if (c) {
                CGContextDrawImage(c, CGRectMake(0, 0, to_w, to_h), image);
                CGContextRelease(c);
                *w = (int)to_w;
                *h = (int)to_h;
            } else {
                free(rgba);
                rgba = NULL;
            }
            CGColorSpaceRelease(colours);
            CGImageRelease(image);
        }
        if (from) CFRelease(from);
    }
    if (!rgba) say("picture: %zu bytes can't be read", len);
    return rgba;
}
