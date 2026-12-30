/* See loader.h: the system fetches the pieces itself, also while the app sleeps. It's given a few at a time, so that a refusal can be waited out,
 * and all the rest when the app goes behind another. All of it on the main thread. */
#import <Network/Network.h>
#import <UIKit/UIKit.h>
#include <string.h>

#include "loader.h"
#include "log.h"

enum { AHEAD = 6 };

@interface Kept : NSObject /* a film that's fetched */
@property NSString *folder;
@property NSArray<NSString *> *urls;
@property NSMutableIndexSet *left, *coming; /* its pieces: not asked for yet, asked for */
@property NSMutableIndexSet *early; /* those the system told of before these two were made up (the app was closed meanwhile); nil: they are */
@end
@implementation Kept
@end

@interface Loader : NSObject <NSURLSessionDownloadDelegate>
@end

static NSMutableArray<Kept *> *films; /* in the order they were asked for */
static NSURLSession *session;
static NSString *base; /* the folder the films' folders are in */
static NSDate *rests_till;
static double rest; /* after a refusal, for all of them: 4 s, then twice as long each time, 60 at most */
static int no_network;

/* A piece is known to the system by its film's folder and its number. */
static NSString *name_of(Kept *f, NSUInteger k) { return [NSString stringWithFormat:@"%@/%lu", f.folder.lastPathComponent, (unsigned long)k]; }
static NSString *file_of(NSString *name) { return [base stringByAppendingFormat:@"/%@.ts", name]; }
static Kept *film_of(NSString *name)
{
    for (Kept *f in films) if ([f.folder.lastPathComponent isEqual:name.stringByDeletingLastPathComponent]) return f;
    return nil;
}

static void forget(NSString *folder)
{
    NSString *its = [folder.lastPathComponent stringByAppendingString:@"/"];
    for (Kept *f in films.copy) if ([f.folder isEqual:folder]) [films removeObject:f];
    [session getAllTasksWithCompletionHandler:^(NSArray<__kindof NSURLSessionTask *> *all) {
        dispatch_async(dispatch_get_main_queue(), ^{
            for (Kept *f in films) if ([f.folder isEqual:folder]) return; /* it's wanted again */
            for (NSURLSessionTask *t in all) if ([t.taskDescription hasPrefix:its]) [t cancel];
        });
    }];
}

static void stop(Kept *f, long status)
{
    say("loader: stopped, status %ld", status);
    [@(status).stringValue writeToFile:[f.folder stringByAppendingPathComponent:@"stopped"] atomically:NO encoding:NSUTF8StringEncoding error:NULL];
    forget(f.folder);
}

static void fill(void)
{
    BOOL behind = UIApplication.sharedApplication.applicationState == UIApplicationStateBackground;
    double wait = MAX(0, rests_till.timeIntervalSinceNow);
    NSUInteger coming = 0;
    for (Kept *f in films) coming += f.coming.count;
    if (films.count && loader_room(NULL) < LOADER_SPARE) {
        for (Kept *f in films.copy) stop(f, 0);
        return;
    }
    for (Kept *f in films) {
        while (f.left.count && (behind || coming < AHEAD)) {
            NSUInteger k = f.left.firstIndex;
            NSURL *url = [NSURL URLWithString:f.urls[k]];
            [f.left removeIndex:k];
            if (!url) continue;
            NSMutableURLRequest *r = [NSMutableURLRequest requestWithURL:url];
            [r setValue:@"KPuppy/" KPUPPY_VERSION forHTTPHeaderField:@"User-Agent"];
            NSURLSessionDownloadTask *t = [session downloadTaskWithRequest:r];
            t.taskDescription = name_of(f, k);
            if (wait > 0) t.earliestBeginDate = [NSDate dateWithTimeIntervalSinceNow:wait];
            [t resume];
            [f.coming addIndex:k];
            coming++;
            if (behind) wait += 0.3; /* nobody is there to wait out a refusal */
        }
    }
}

@implementation Loader
- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t didFinishDownloadingToURL:(NSURL *)at
{
    NSNumber *size;
    long long whole = t.response.expectedContentLength;
    [at getResourceValue:&size forKey:NSURLFileSizeKey error:NULL];
    if (((NSHTTPURLResponse *)t.response).statusCode != 200 || !size.longLongValue || (whole > 0 && size.longLongValue != whole)) return; /* see below */
    NSString *to = file_of(t.taskDescription);
    if ([NSFileManager.defaultManager fileExistsAtPath:to]) return;
    NSError *e; /* (its film may have been removed, and the folder with it) */
    if (![NSFileManager.defaultManager moveItemAtPath:at.path toPath:to error:&e] && film_of(t.taskDescription)) say("loader: %s", e.localizedDescription.UTF8String);
}

- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)e
{
    Kept *f = film_of(t.taskDescription);
    NSUInteger k = (NSUInteger)t.taskDescription.lastPathComponent.integerValue;
    if (!f || k >= f.urls.count) return;
    if (f.early) {
        [f.early addIndex:k];
        return;
    }
    if ([NSFileManager.defaultManager fileExistsAtPath:file_of(t.taskDescription)]) {
        rest = 0;
        [f.coming removeIndex:k];
        [f.left removeIndex:k];
        if (!f.coming.count && !f.left.count) [films removeObject:f];
        fill();
        return;
    }
    if (![f.coming containsIndex:k]) return; /* asked for before the film was begun anew */
    long status = ((NSHTTPURLResponse *)t.response).statusCode;
    if (!e && (status == 403 || status == 404 || status == 410)) {
        stop(f, status);
        return;
    }
    if (rests_till.timeIntervalSinceNow <= 0) {
        rest = MIN(MAX(rest * 2, 4), 60);
        rests_till = [NSDate dateWithTimeIntervalSinceNow:rest];
        say("loader: status %ld, %s, rests for %.0f s", status, e.localizedDescription.UTF8String ?: "not whole", rest);
    }
    [f.coming removeIndex:k];
    [f.left addIndex:k];
    fill();
}
@end

static void begin(void)
{
    films = [NSMutableArray new];
    NSURLSessionConfiguration *how = [NSURLSessionConfiguration backgroundSessionConfigurationWithIdentifier:[NSBundle.mainBundle.bundleIdentifier stringByAppendingString:@".films"]];
    how.HTTPMaximumConnectionsPerHost = 3;
    how.sessionSendsLaunchEvents = NO; /* what has come is looked at when the app is opened */
    how.allowsCellularAccess = NO;
    session = [NSURLSession sessionWithConfiguration:how delegate:[Loader new] delegateQueue:NSOperationQueue.mainQueue];
    [NSNotificationCenter.defaultCenter addObserverForName:UIApplicationDidEnterBackgroundNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) { fill(); }];
    static nw_path_monitor_t monitor;
    monitor = nw_path_monitor_create();
    nw_path_monitor_set_queue(monitor, dispatch_get_main_queue());
    nw_path_monitor_set_update_handler(monitor, ^(nw_path_t path) {
        no_network = nw_path_get_status(path) != nw_path_status_satisfied || nw_path_uses_interface_type(path, nw_interface_type_cellular);
    });
    nw_path_monitor_start(monitor);
}

int loader_there(void) { return 1; }

void loader_go(const char *folder)
{
    @autoreleasepool {
        NSString *at = @(folder);
        base = at.stringByDeletingLastPathComponent;
        if (!session) begin();
        [[NSURL fileURLWithPath:base] setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:NULL];
        for (Kept *f in films) if ([f.folder isEqual:at]) return;
        Kept *f = [Kept new];
        NSString *pieces = [NSString stringWithContentsOfFile:[at stringByAppendingPathComponent:@"pieces"] encoding:NSUTF8StringEncoding error:NULL];
        f.urls = [[pieces stringByTrimmingCharactersInSet:NSCharacterSet.newlineCharacterSet] componentsSeparatedByString:@"\n"];
        if (!pieces.length) return;
        f.folder = at;
        f.left = [NSMutableIndexSet new];
        f.coming = [NSMutableIndexSet new];
        f.early = [NSMutableIndexSet new];
        [films addObject:f];
        [session getAllTasksWithCompletionHandler:^(NSArray<__kindof NSURLSessionTask *> *all) {
            NSMutableSet *now = [NSMutableSet new]; /* the app was closed, the system went on */
            for (NSURLSessionTask *t in all) if (t.state == NSURLSessionTaskStateRunning && t.taskDescription) [now addObject:t.taskDescription];
            dispatch_async(dispatch_get_main_queue(), ^{
                if (![films containsObject:f]) return;
                for (NSUInteger k = 0; k < f.urls.count; k++) {
                    NSString *name = name_of(f, k);
                    if (![NSFileManager.defaultManager fileExistsAtPath:file_of(name)]) [[now containsObject:name] && ![f.early containsIndex:k] ? f.coming : f.left addIndex:k];
                }
                f.early = nil;
                say("loader: %lu pieces, %lu asked for, %lu to ask for", (unsigned long)f.urls.count, (unsigned long)f.coming.count, (unsigned long)f.left.count);
                fill();
            });
        }];
    }
}

void loader_drop(const char *folder)
{
    @autoreleasepool {
        if (session) forget(@(folder));
    }
}

int loader_waits(void) { return films.count && no_network; }

/* What the system would make room for, too. It takes the system a while to tell. */
long long loader_room(const char *folder)
{
    static NSDate *asked;
    static long long is;
    @autoreleasepool {
        if (!asked || asked.timeIntervalSinceNow < -2) {
            NSNumber *n;
            [[NSURL fileURLWithPath:NSHomeDirectory()] getResourceValue:&n forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:NULL];
            is = n.longLongValue;
            asked = [NSDate date];
        }
    }
    return is;
}
