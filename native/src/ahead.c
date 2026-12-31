/* See ahead.h. The player asks for the playlists here, and gets them with this server's own addresses in them. The pieces are fetched in parts, from where the
 * player reads on. Whatever can't be done here is answered with the way to the real address (302), and the player goes there by itself. */
#include "ahead.h"
#include "log.h"
#include "net.h"

#include <SDL.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { THREADS = 3 };                    /* KinoPub answers more at a time with 429 */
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
static Place reads = { -1, 0 };
static struct { long long bytes; Uint32 since, busy, each, told; int now; } speed; /* busy: ms with any connection at work; each: of all of them, added up */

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

/* The parts to have, from where the player reads. As many as there are slots, so when one is missing there's a slot for it. */
static int wanted(Place *w)
{
    int n = 0;
    if (reads.file < 0) return 0;
    for (Place p = reads; n < SLOTS && p.file < files_n;) {
        w[n++] = p;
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
    for (int i = 0; i < SLOTS; i++) if (slot[i].file >= 0) there += slot[i].len;
    say("ahead: %.1f Mbit/s in all, %.1f a connection, %.0f MB kept", speed.bytes * 8 / 1000.0 / speed.busy, speed.bytes * 8 / 1000.0 / speed.each, there / 1e6);
    speed.bytes = speed.busy = speed.each = 0;
    speed.told = now;
}

static int worker(void *arg)
{
    (void)arg;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    SDL_LockMutex(lock);
    for (;;) {
        Slot *s = next_part();
        if (!s) {
            SDL_CondWait(changed, lock);
            continue;
        }
        Fetch f = { s, film, 0 };
        Place at = { s->file, s->part };
        char *url = strdup(files[at.file].url);
        int status = 0;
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
            else if (k + 1 == TRIES || status == 403 || status == 404 || status == 410 || status == -1) s->is = BAD;
            else {
                SDL_UnlockMutex(lock);
                SDL_Delay((Uint32)(k + 1) * 500);
                SDL_LockMutex(lock);
                if (f.film != film || !is_wanted(at)) break;
            }
        }
        if (s->is == BAD) say("ahead: a piece didn't come: status %d", status);
        if (s->is == COMES) s->is = FREE, s->file = -1; /* nobody waits for it any more */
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

/* A line's address, as one of this server's. list: it's a playlist; begins, lasts: as a File's. */
static void ours(FILE *to, const char *base, const char *name, size_t n, int of, int list, double begins, double lasts)
{
    char url[2048], end[8] = ".ts";
    net_beside(base, name, n, url, sizeof url);
    const char *stop = url + strcspn(url, "?#"), *dot = stop;
    while (dot > url && *dot != '.' && *dot != '/') dot--;
    if (*dot == '.' && stop - dot > 1 && stop - dot < (long)sizeof end) snprintf(end, sizeof end, "%.*s", (int)(stop - dot), dot);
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

/* to -1: to its end. */
static void piece(int c, const char *url, int of, int k, long long from, long long to, int range)
{
    int begun = 0, on = 1;
    SDL_LockMutex(lock);
    for (long long at = from; on && of == film && (to < 0 || at <= to);) {
        Place p = { k, (int)(at / PART) };
        size_t off = (size_t)(at % PART);
        if (reads.file != p.file || reads.part != p.part) {
            reads = p;
            SDL_CondBroadcast(changed);
        }
        Slot *s = find(p);
        if (!s || (s->is == COMES && s->len <= off)) {
            SDL_CondWait(changed, lock);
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
                             range ? "206 Partial Content" : "200 OK", strstr(url, ".mp4") || strstr(url, ".m4s") ? "video/mp4" : "video/mp2t", part, to - from + 1);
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
    SDL_DetachThread(SDL_CreateThread(serve, "kpuppy-serve", (void *)(intptr_t)s));
    for (int i = 0; i < THREADS; i++) SDL_DetachThread(SDL_CreateThread(worker, "kpuppy-ahead", NULL));
    port = ntohs(at.sin_port);
    return 1;
}

const char *ahead_url(const char *url)
{
    static char own[60];
    ahead_stop();
    if (!strstr(url, ".m3u8") || (!port && !begin())) return url;
    SDL_LockMutex(lock);
    int is = asked && !heard ? -1 : add(url, 0, 0); /* the player never came for the last one: it can't reach this server */
    asked = is >= 0;
    heard = 0;
    snprintf(own, sizeof own, "http://127.0.0.1:%d/%d/%d.m3u8", port, film, is);
    SDL_UnlockMutex(lock);
    say("ahead: %s", is < 0 ? "not used, the player gets the stream itself" : "the stream goes through the app");
    return is < 0 ? url : own;
}

int ahead_till(void)
{
    if (!port) return -1;
    double till = -1;
    SDL_LockMutex(lock);
    for (Place p = reads; p.file >= 0 && p.file < files_n && (p.file != reads.file || files[p.file].lasts > 0);) {
        const File *f = &files[p.file];
        const Slot *s = find(p);
        long long there = p.part * (long long)PART + (s ? (long long)s->len : 0);
        till = f->begins + (f->size > 0 ? f->lasts * (double)there / (double)f->size : 0);
        if (!s || s->is != WHOLE) break;
        if (there < f->size) p.part++;
        else p.file++, p.part = 0;
    }
    SDL_UnlockMutex(lock);
    return till < 0 ? -1 : (int)(till * 1000);
}

void ahead_stop(void)
{
    if (!port) return;
    SDL_LockMutex(lock);
    drop();
    SDL_UnlockMutex(lock);
}
