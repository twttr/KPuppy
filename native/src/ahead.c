/* See ahead.h. The player asks for the playlists here, and gets them with this server's own addresses in them. The pieces are fetched in parts, from where the
 * player reads on. Whatever can't be done here is answered with the way to the real address (302), and the player goes there by itself. */
#include "ahead.h"
#include "log.h"
#include "net.h"

#include <SDL.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

enum { THREADS = 8, FIRST = 3 };         /* connections: at most, and to begin with. KinoPub answers more than three at a time with 429, other servers take more */
#ifndef PACE
#define PACE 4000                        /* ms the speed is measured for before another connection is tried */
#endif
enum { AGAIN = 20 };                     /* after so many of those it's tried once more: the network may have changed */
enum { PART = 2 << 20, SLOTS = 24 };     /* 48 MB: the TV has about 300 to spare while a film plays */
enum { TRIES = 5 };
enum { REPORT = 15000 };                 /* ms between lines in the log */

typedef struct { char *url; long long size; /* -1: not known yet */ double begins, lasts; /* s of the film; lasts 0: it's none of its pieces */ } File;
enum { FREE, COMES, WHOLE, BAD };
typedef struct { int file, part, is, users; size_t len; char *b; } Slot; /* file -1: of no use any more */
typedef struct { int file, part; } Place;

static SDL_mutex *lock;                  /* all of the below */
static SDL_cond *changed;
static int port, film, asked, heard;     /* film: its number, in the addresses; heard: the player did come here for one */
static File *files;
static int files_n, files_room;
static Slot slot[SLOTS];
static Place reads = { -1, 0 };          /* where the player reads on, and to the byte */
static long long reads_at;
static int readers;                      /* the last one's number: it's the one that's fetched ahead for */
/* shortcut: of a stream whose sound has pieces of its own only one is fetched ahead, the other as it's read; keep a place for each if such are to be sped up */
static Place waits[8];                   /* what the others read */
static struct { long long bytes; Uint32 since, busy, each, told; int now; } speed; /* busy: ms with any connection at work; each: of all of them, added up */

/* How many connections: one more as long as that makes it a tenth faster and the server doesn't refuse. Kept for the next film from the same place. */
static struct {
    char host[200];
    int now, most, busy;                 /* busy: threads that have a part to fetch */
    int more;                            /* the last one is on trial */
    int rests;                           /* measurements till the next trial */
    Uint32 broke;                        /* when one was broken off last: the server may still count it */
    Uint32 from; long long bytes; double was; /* measured from then on; was: before the trial, bytes a ms */
} pace = { .now = FIRST, .most = THREADS };

static void pace_set(int n, int more, int rests)
{
    if (n != pace.now) say("ahead: %d connections", n);
    pace.now = n;
    pace.more = more;
    pace.rests = rests;
    pace.from = SDL_GetTicks() + PACE / 4; /* a new one needs a moment to get fast */
    pace.bytes = 0;
    SDL_CondBroadcast(changed);
}

static void pace_look(int bytes)
{
    Uint32 now = SDL_GetTicks();
    if (pace.busy < pace.now) pace.from = now, pace.bytes = 0; /* all is there: that's no measure */
    if ((Sint32)(now - pace.from) < 0) return;
    pace.bytes += bytes;
    if (now - pace.from < PACE) return;
    double is = (double)pace.bytes / (now - pace.from);
    if (pace.more && is < pace.was * 1.1) pace_set(pace.now - 1, 0, AGAIN);
    else if (pace.rests > 0 || pace.now >= pace.most) pace_set(pace.now, 0, pace.rests > 0 ? pace.rests - 1 : 0);
    else pace.was = is, pace_set(pace.now + 1, 1, 0);
}

/* The server gives nothing to one of them. 1: there will be fewer, so another may take its part later. */
static int pace_refused(int status)
{
    if ((status != 429 && status != 503 && !pace.more) || SDL_GetTicks() - pace.broke < PACE) return 0;
    if (pace.busy <= pace.now && pace.now > 1) {
        say("ahead: status %d with %d connections", status, pace.busy);
        pace.most = pace.busy > 1 ? pace.busy - 1 : 1;
        if (pace.most < pace.now) pace_set(pace.most, 0, AGAIN);
    }
    return pace.busy > pace.now;
}

static void release(Slot *s)
{
    if (s->file >= 0 || s->users || s->is == COMES) return;
    free(s->b);
    *s = (Slot){ .file = -1 };
}

/* Under lock. */
static void drop(void)
{
    for (int i = 0; i < SLOTS; i++) slot[i].file = -1, release(&slot[i]);
    for (int i = 0; i < files_n; i++) free(files[i].url);
    files_n = 0;
    reads.file = -1;
    for (int i = 0; i < 8; i++) waits[i].file = -1;
    film++;
    SDL_CondBroadcast(changed);
}

static int add(const char *url, double begins, double lasts)
{
    if (files_n == files_room) {
        File *more = realloc(files, (size_t)(files_room + 500) * sizeof *more);
        if (!more) return -1;
        files = more;
        files_room += 500;
    }
    files[files_n] = (File){ strdup(url), -1, begins, lasts };
    return files[files_n].url ? files_n++ : -1;
}

static Slot *find(Place p)
{
    for (int i = 0; i < SLOTS; i++) if (slot[i].file == p.file && slot[i].part == p.part) return &slot[i];
    return NULL;
}

/* The parts to have: what the other readers are at, then from where the player reads. As many as there are slots, so when one is missing there's a slot for it. */
static int wanted(Place *w)
{
    int n = 0;
    for (int i = 0; i < 8; i++) if (waits[i].file >= 0) w[n++] = waits[i];
    if (reads.file < 0) return n;
    for (Place p = reads; n < SLOTS && p.file < files_n;) {
        w[n++] = p; /* (one of the others' may be there twice) */
        if ((p.part + 1LL) * PART < files[p.file].size) p.part++;
        else p.file++, p.part = 0;
    }
    return n;
}

static int is_wanted(Place p)
{
    Place w[SLOTS];
    for (int n = wanted(w), i = 0; i < n; i++) if (w[i].file == p.file && w[i].part == p.part) return 1;
    return 0;
}

/* The next part to fetch, with a slot of its own; NULL: there's nothing to do. */
static Slot *next_part(void)
{
    Place w[SLOTS];
    int n = wanted(w), k = 0;
    while (k < n && find(w[k])) k++;
    if (k == n) return NULL;
    for (int i = 0; i < SLOTS; i++) {
        Slot *s = &slot[i];
        if (s->users || s->is == COMES || (s->file >= 0 && is_wanted((Place){ s->file, s->part }))) continue;
        if (!s->b && !(s->b = malloc(PART + 1))) return NULL;
        *s = (Slot){ .file = w[k].file, .part = w[k].part, .is = COMES, .b = s->b };
        return s;
    }
    return NULL;
}

typedef struct { Slot *s; int film; size_t had; } Fetch;

static int came(Part *p, size_t len)
{
    Fetch *f = p->of;
    SDL_LockMutex(lock);
    int on = f->film == film && is_wanted((Place){ f->s->file, f->s->part });
    if (on) {
        speed.bytes += (long long)(f->had + len - f->s->len);
        pace_look((int)(f->had + len - f->s->len));
        f->s->len = f->had + len;
        if (p->whole > 0) files[f->s->file].size = p->whole;
        SDL_CondBroadcast(changed);
    }
    SDL_UnlockMutex(lock);
    return on;
}

static void count(int by)
{
    Uint32 now = SDL_GetTicks();
    if (speed.now) speed.busy += now - speed.since;
    speed.each += (Uint32)speed.now * (now - speed.since);
    speed.since = now;
    speed.now += by;
    if (now - speed.told < REPORT || !speed.busy || !speed.each) return;
    size_t there = 0;
    for (int i = 0; i < SLOTS; i++) if (slot[i].file >= 0 && is_wanted((Place){ slot[i].file, slot[i].part })) there += slot[i].len; /* not what was played */
    say("ahead: %.1f Mbit/s in all, %.1f a connection of %d, %.0f MB kept", speed.bytes * 8 / 1000.0 / speed.busy, speed.bytes * 8 / 1000.0 / speed.each, pace.now, there / 1e6);
    speed.bytes = speed.busy = speed.each = 0;
    speed.told = now;
}

static int worker(void *arg)
{
    (void)arg;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    SDL_LockMutex(lock);
    for (;;) {
        Slot *s = pace.busy < pace.now ? next_part() : NULL;
        if (!s) {
            SDL_CondWait(changed, lock);
            continue;
        }
        Fetch f = { s, film, 0 };
        Place at = { s->file, s->part };
        char *url = strdup(files[at.file].url);
        int status = 0;
        pace.busy++;
        for (int k = 0; url && s->is == COMES; k++) {
            f.had = s->len;
            Part p = { s->b + s->len, PART - s->len, at.part * (long long)PART + (long long)s->len, -1, came, &f };
            count(1);
            SDL_UnlockMutex(lock);
            status = http_part(url, &p);
            SDL_LockMutex(lock);
            count(-1);
            if (f.film != film || !is_wanted(at)) break;
            if (status == 200) s->is = WHOLE;
            else if (pace_refused(status)) break;
            else if (k + 1 == TRIES || status == 403 || status == 404 || status == 410 || status == -1) s->is = BAD;
            else {
                SDL_UnlockMutex(lock);
                SDL_Delay((Uint32)(k + 1) * 500);
                SDL_LockMutex(lock);
                if (f.film != film || !is_wanted(at)) break;
                if (s->len > f.had) k = -1; /* it does come, if with breaks */
            }
        }
        pace.busy--;
        if (s->is == BAD) say("ahead: a piece didn't come: status %d", status);
        if (f.film != film || !is_wanted(at)) pace.broke = SDL_GetTicks();
        if (s->is == COMES) s->is = FREE, s->file = -1; /* nobody waits for it any more, or it's for another to fetch */
        release(s);
        free(url);
        SDL_CondBroadcast(changed);
    }
    return 0;
}

/* ---- the server ---- */

static int put(int c, const char *p, size_t n)
{
    for (ssize_t k; n; p += k, n -= (size_t)k) if ((k = send(c, p, n, MSG_NOSIGNAL)) <= 0) return 0;
    return 1;
}

static void go_there(int c, const char *url)
{
    char head[2300];
    int n = snprintf(head, sizeof head, "HTTP/1.1 302 Found\r\nLocation: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", url);
    if (n < (int)sizeof head) put(c, head, (size_t)n);
}

/* How a file's name ends, with its dot; ".bin" if it doesn't say. */
static void ending(const char *url, char *end, size_t cap)
{
    const char *stop = url + strcspn(url, "?#"), *dot = stop;
    while (dot > url && *dot != '.' && *dot != '/') dot--;
    size_t n = (size_t)(stop - dot);
    snprintf(end, cap, "%.*s", *dot == '.' && n > 1 && n < cap && strspn(dot + 1, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") >= n - 1 ? (int)n : 4, *dot == '.' && n > 1 && n < cap ? dot : ".bin");
}

static int is_gone(int c)
{
    char b;
    ssize_t k = recv(c, &b, 1, MSG_PEEK | MSG_DONTWAIT);
    return !k || (k < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR);
}

/* A line's address, as one of this server's. list: it's a playlist; begins, lasts: as a File's. */
static void ours(FILE *to, const char *base, const char *name, size_t n, int of, int list, double begins, double lasts)
{
    char url[2048], end[8];
    net_beside(base, name, n, url, sizeof url);
    ending(url, end, sizeof end);
    SDL_LockMutex(lock);
    int k = of == film ? add(url, begins, lasts) : -1;
    SDL_UnlockMutex(lock);
    fprintf(to, "/%d/%d%s", of, k, list ? ".m3u8" : end);
}

static void playlist(int c, const char *url, int of)
{
    Reply a = http(url, NULL, NULL);
    const char *s = a.status == 200 && a.body ? a.body : "";
    int streams = strstr(s, "#EXT-X-STREAM-INF") != NULL;
    /* a channel's goes on growing, and pieces that are parts of one file aren't told apart here */
    if (strncmp(s, "#EXTM3U", 7) || (!streams && !strstr(s, "#EXT-X-ENDLIST")) || strstr(s, "#EXT-X-BYTERANGE")) {
        say("ahead: the player goes to the stream itself, status %d", a.status);
        go_there(c, url);
        free(a.body);
        return;
    }
    char *own = NULL, head[200];
    size_t own_n = 0;
    double at = 0, lasts = 0;
    FILE *to = open_memstream(&own, &own_n);
    while (to && *s) {
        size_t n = strcspn(s, "\r\n");
        const char *key = *s == '#' ? strstr(s, "URI=\"") : NULL;
        if (key && key < s + n) {
            size_t name = strcspn(key += 5, "\"");
            fprintf(to, "%.*s", (int)(key - s), s);
            ours(to, url, key, name, of, streams, at, 0);
            fprintf(to, "%.*s\n", (int)(s + n - key - (long)name), key + name);
        } else if (n && *s != '#') {
            ours(to, url, s, n, of, streams, at, lasts);
            fputc('\n', to);
            at += lasts;
            lasts = 0;
        } else if (n) {
            if (!strncmp(s, "#EXTINF:", 8)) lasts = atof(s + 8);
            fprintf(to, "%.*s\n", (int)n, s);
        }
        s += n;
        s += strspn(s, "\r\n");
    }
    if (to) fclose(to);
    int n = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: application/vnd.apple.mpegurl\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", own_n);
    if (own && put(c, head, (size_t)n)) put(c, own, own_n);
    free(own);
    free(a.body);
}

static const char *kind(const char *url)
{
    static const struct { const char *end, *is; } all[] = { { ".ts", "video/mp2t" }, { ".mp4", "video/mp4" }, { ".m4s", "video/mp4" }, { ".mkv", "video/x-matroska" } };
    char end[8];
    ending(url, end, sizeof end);
    for (unsigned i = 0; i < sizeof all / sizeof *all; i++) if (!strcasecmp(end, all[i].end)) return all[i].is;
    return "application/octet-stream";
}

/* to -1: to its end. */
static void piece(int c, const char *url, int of, int k, long long from, long long to, int range)
{
    int begun = 0, on = 1, wait = -1;
    SDL_LockMutex(lock);
    const int me = ++readers;
    for (long long at = from; on && of == film && (to < 0 || at <= to);) {
        Place p = { k, (int)(at / PART) };
        size_t off = (size_t)(at % PART);
        if (me == readers) {
            int moved = reads.file != p.file || reads.part != p.part;
            reads = p;
            reads_at = at;
            if (moved) SDL_CondBroadcast(changed);
        } else {
            for (int i = 0; i < 8 && wait < 0; i++) if (waits[i].file < 0) wait = i;
            if (wait >= 0 && (waits[wait].file != p.file || waits[wait].part != p.part)) {
                waits[wait] = p;
                SDL_CondBroadcast(changed);
            }
        }
        Slot *s = find(p);
        if (!s || (s->is == COMES && s->len <= off)) {
            SDL_CondWaitTimeout(changed, lock, 500);
            on = !is_gone(c); /* (after a jump the player leaves the old place) */
            continue;
        }
        if (s->len <= off) { /* it's bad, or there's no such place in the file */
            if (s->is == BAD) s->file = -1, release(s); /* asked for again, it's tried again */
            break;
        }
        s->users++;
        size_t n = s->len - off;
        const char *b = s->b + off;
        long long size = files[k].size;
        SDL_UnlockMutex(lock);
        if (!begun) {
            char head[400], part[100] = "";
            if (to < 0 || to >= size) to = size - 1;
            if (range) snprintf(part, sizeof part, "Content-Range: bytes %lld-%lld/%lld\r\n", from, to, size);
            int h = snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: %s\r\nAccept-Ranges: bytes\r\n%sContent-Length: %lld\r\nConnection: close\r\n\r\n",
                             range ? "206 Partial Content" : "200 OK", kind(url), part, to - from + 1);
            on = begun = put(c, head, (size_t)h);
        }
        if ((long long)n > to - at + 1) n = (size_t)(to - at + 1);
        on = on && put(c, b, n);
        at += (long long)n;
        SDL_LockMutex(lock);
        s->users--;
        release(s);
    }
    int mine = of == film;
    if (mine && wait >= 0) waits[wait].file = -1;
    SDL_CondBroadcast(changed);
    SDL_UnlockMutex(lock);
    if (!begun && on && mine) go_there(c, url);
}

static int answer(void *arg)
{
    int c = (int)(intptr_t)arg, of = -1, k = -1;
    char ask[4096], end[8] = "", *url = NULL;
    size_t n = 0;
    long long from = 0, to = -1;
    ssize_t r;
    ask[0] = 0;
    while (!strstr(ask, "\r\n\r\n") && n < sizeof ask - 1 && (r = recv(c, ask + n, sizeof ask - 1 - n, 0)) > 0) ask[n += (size_t)r] = 0;
    const char *range = strcasestr(ask, "\r\nRange: bytes=");
    if (range && (sscanf(range + 15, "%lld-%lld", &from, &to) < 1 || from < 0)) from = 0, to = -1, range = NULL;
    if (sscanf(ask, "GET /%d/%d%7[.0-9a-zA-Z]", &of, &k, end) == 3) {
        SDL_LockMutex(lock);
        if (of == film && k >= 0 && k < files_n) url = strdup(files[k].url), heard = 1;
        SDL_UnlockMutex(lock);
    }
    static const char none[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    if (!url) put(c, none, sizeof none - 1);
    else if (!strcmp(end, ".m3u8")) playlist(c, url, of);
    else piece(c, url, of, k, from, to, range != NULL);
    free(url);
    close(c);
    net_leave();
    return 0;
}

static int serve(void *arg)
{
    for (int s = (int)(intptr_t)arg, c;;) {
        if ((c = accept(s, NULL, NULL)) < 0) {
            SDL_Delay(100);
            continue;
        }
        SDL_Thread *t = SDL_CreateThread(answer, "kpuppy-serve", (void *)(intptr_t)c);
        if (t) SDL_DetachThread(t);
        else close(c);
    }
    return 0;
}

static int begin(void)
{
    struct sockaddr_in at = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t n = sizeof at;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return 0;
    if (bind(s, (struct sockaddr *)&at, sizeof at) || listen(s, 8) || getsockname(s, (struct sockaddr *)&at, &n)) {
        close(s);
        return 0;
    }
    lock = SDL_CreateMutex();
    changed = SDL_CreateCond();
    for (int i = 0; i < SLOTS; i++) slot[i].file = -1;
    for (int i = 0; i < 8; i++) waits[i].file = -1;
    SDL_DetachThread(SDL_CreateThread(serve, "kpuppy-serve", (void *)(intptr_t)s));
    for (int i = 0; i < THREADS; i++) SDL_DetachThread(SDL_CreateThread(worker, "kpuppy-ahead", NULL));
    port = ntohs(at.sin_port);
    return 1;
}

const char *ahead_url(const char *url)
{
    static char own[60];
    char end[8];
    ahead_stop();
    if (strncmp(url, "http", 4) || (!port && !begin())) return url;
    if (strstr(url, ".m3u8")) strcpy(end, ".m3u8");
    else ending(url, end, sizeof end);
    SDL_LockMutex(lock);
    const char *host = strstr(url, "://");
    size_t n = host ? strcspn(host + 3, "/") : 0;
    if (host && (n >= sizeof pace.host || strncmp(pace.host, host + 3, n) || pace.host[n])) {
        snprintf(pace.host, sizeof pace.host, "%.*s", (int)n, host + 3);
        pace.most = THREADS;
        pace_set(FIRST, 0, 0);
    } else pace_set(pace.now, 0, pace.rests); /* (a trial that was cut off doesn't count) */
    int is = asked && !heard ? -1 : add(url, 0, 0); /* the player never came for the last one: it can't reach this server */
    asked = is >= 0;
    heard = 0;
    snprintf(own, sizeof own, "http://127.0.0.1:%d/%d/%d%s", port, film, is, end);
    SDL_UnlockMutex(lock);
    say("ahead: %s", is < 0 ? "not used, the player gets the stream itself" : "the stream goes through the app");
    return is < 0 ? url : own;
}

int ahead_of(int at, int length)
{
    if (!port) return -1;
    double till = -1;
    int file = 0;
    SDL_LockMutex(lock);
    if (reads.file >= 0 && reads.file < files_n) file = files[reads.file].lasts <= 0;
    if (file && (reads.file || files[0].size <= 0)) file = -1; /* (a key of the stream's, or its head) */
    for (Place p = reads; file >= 0 && p.file >= 0 && p.file < files_n;) {
        const File *f = &files[p.file];
        const Slot *s = find(p);
        long long there = p.part * (long long)PART + (s ? (long long)s->len : 0);
        if (file) till = there > reads_at ? length / 1000.0 * (double)(there - reads_at) / (double)f->size : 0;
        else till = f->begins + (f->size > 0 ? f->lasts * (double)there / (double)f->size : 0);
        if (!s || s->is != WHOLE) break;
        if (there < f->size) p.part++;
        else p.file++, p.part = 0;
    }
    SDL_UnlockMutex(lock);
    if (till < 0) return -1;
    int ms = (int)(till * 1000) - (file ? 0 : at);
    return ms > 0 ? ms : 0;
}

void ahead_stop(void)
{
    if (!port) return;
    SDL_LockMutex(lock);
    drop();
    SDL_UnlockMutex(lock);
}
