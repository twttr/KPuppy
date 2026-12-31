/* The rows and the menu as SwiftUI shows them (Overlay.swift, Rows.swift), on an iPhone and an iPad. See views.h. */
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <stdlib.h>

#include "bridge.h"
#include "views.h"

int views_there(void) { return 1; }
int views_beside(void) { return 0; }

void views_show(const Scene *s, int bar, const char *said, int busy)
{
    @autoreleasepool {
        const char *now = tell(s, bar, said, busy);
        if (now) look_show(now);
    }
}

/* What a list does while a finger moves it comes in a mode of its own. */
void views_wait(int ms)
{
    @autoreleasepool {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, ms / 1000.0, true);
        while (CFRunLoopRunInMode(CFSTR("UITrackingRunLoopMode"), 0, true) == kCFRunLoopRunHandledSource) continue;
    }
}

static void freed(void *info, const void *data, size_t size) { free((void *)data); }

void views_take(Result *r)
{
    @autoreleasepool {
        CGImageRef image = NULL;
        if (r->rgba) {
            size_t w = (size_t)r->w, h = (size_t)r->h;
            CGDataProviderRef from = CGDataProviderCreateWithData(NULL, r->rgba, w * h * 4, freed);
            r->rgba = NULL;
            CGColorSpaceRef colours = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            image = CGImageCreate(w, h, 8, 32, w * 4, colours, (CGBitmapInfo)kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big, from, NULL, false, kCGRenderingIntentDefault);
            CGColorSpaceRelease(colours);
            CGDataProviderRelease(from);
        }
        look_picture(r->a, image);
        CGImageRelease(image);
    }
}

void bridge_want(int n, const char *url, int w, int h) { job_image(url, TAG_VIEWS, n, 0, w, h, 2); }
int bridge_unwant(int n) { return job_drop(TAG_VIEWS, n, 0); }
