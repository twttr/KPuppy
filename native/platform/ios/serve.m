/* See serve.h: as much of an HTTP server as AVPlayer needs, on 127.0.0.1, where only this device comes. */
#import "serve.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "log.h"

static _Atomic int port; /* 0: nobody listens */
static NSString *folder;

static void answer(int c, NSString *in)
{
    char ask[4096], name[40] = "";
    size_t k = 0;
    long long from = 0, to = -1;
    ssize_t r;
    ask[0] = 0;
    while (!strstr(ask, "\r\n\r\n") && k < sizeof ask - 1 && (r = read(c, ask + k, sizeof ask - 1 - k)) > 0) ask[k += (size_t)r] = 0;
    sscanf(ask, "GET /%39[0-9a-z.]", name); /* (no slash: nothing outside the folder) */
    const char *range = strcasestr(ask, "\r\nRange: bytes=");
    if (range) sscanf(range + 15, "%lld-%lld", &from, &to);
    NSData *d = *name && !strstr(name, "..") ? [NSData dataWithContentsOfFile:[in stringByAppendingPathComponent:@(name)] options:NSDataReadingMappedIfSafe error:NULL] : nil;
    long long len = (long long)d.length;
    if (to < 0 || to >= len) to = len - 1;
    int ok = from >= 0 && from <= to;
    char head[400], part[100] = "";
    if (range) snprintf(part, sizeof part, "Content-Range: bytes %lld-%lld/%lld\r\n", from, to, len);
    if (ok) snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: %s\r\nAccept-Ranges: bytes\r\n%sContent-Length: %lld\r\nConnection: close\r\n\r\n",
                     range ? "206 Partial Content" : "200 OK", strstr(name, ".m3u8") ? "application/vnd.apple.mpegurl" : "video/mp2t", part, to - from + 1);
    else snprintf(head, sizeof head, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    ok = write(c, head, strlen(head)) > 0 && ok;
    for (ssize_t w; ok && from <= to && (w = write(c, (const char *)d.bytes + from, (size_t)(to - from + 1))) > 0;) from += w;
    close(c);
}

static void listen_on(void)
{
    struct sockaddr_in at = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t n = sizeof at;
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return;
    if (bind(s, (struct sockaddr *)&at, sizeof at) || listen(s, 8) || getsockname(s, (struct sockaddr *)&at, &n)) {
        close(s);
        return;
    }
    port = ntohs(at.sin_port);
    [NSThread detachNewThreadWithBlock:^{
        for (int c; (c = accept(s, NULL, NULL)) >= 0;) {
            int one = 1;
            setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
            NSString *in;
            @synchronized (NSFileManager.defaultManager) { in = folder; }
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ @autoreleasepool { answer(c, in); } });
        }
        port = 0; /* the system took the socket away while the app was behind another: the next film gets a new one */
        close(s);
        say("serve: the socket is gone");
    }];
}

NSString *serve_file(NSString *path)
{
    @synchronized (NSFileManager.defaultManager) { folder = path.stringByDeletingLastPathComponent; }
    if (!port) listen_on();
    return [NSString stringWithFormat:@"http://127.0.0.1:%d/%@", port, path.lastPathComponent];
}
