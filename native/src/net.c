/* A small HTTPS client over OpenSSL and the workers that use it. See net.h. */
#include "net.h"
#include "disk.h"
#include "cinema.h"
#include "log.h"

#include <dlfcn.h>
#include <ctype.h>
#include <math.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/ssl.h>

#ifdef __ANDROID__
#include "android.h"
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 8192
#include "stb_image.h"

#define WORKERS 4
#define TIMEOUT_S 15
#define MAX_BODY (16u << 20)
#define MAX_PIXELS (12L << 20)

static SSL_CTX *ctx;

/* ---- one connection, kept open for the next request to the same host ---- */

typedef struct {
    int fd;
    SSL *ssl;
    char host[256];
    char port[8];
    int tls;
    char buf[16384];
    size_t at, have;
} Conn;

static __thread Conn conn = { .fd = -1 };

static void conn_close(Conn *c)
{
    if (c->ssl) SSL_free(c->ssl);
    if (c->fd >= 0) close(c->fd);
    c->ssl = NULL;
    c->fd = -1;
    c->at = c->have = 0;
}

static int conn_open(Conn *c, const char *host, const char *port, int tls)
{
    struct addrinfo hints = { .ai_socktype = SOCK_STREAM }, *list = NULL;
    conn_close(c);
    int rc = getaddrinfo(host, port, &hints, &list);
    if (rc) {
        say("net: %s: %s", host, gai_strerror(rc));
        return 0;
    }
    for (struct addrinfo *a = list; a; a = a->ai_next) {
        int fd = socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol), on = 1;
        if (fd < 0) continue;
        struct timeval tv = { .tv_sec = TIMEOUT_S };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0) {
            c->fd = fd;
            break;
        }
        close(fd);
    }
    freeaddrinfo(list);
    if (c->fd < 0) {
        say("net: %s: no connection", host);
        return 0;
    }
    if (tls) {
        c->ssl = SSL_new(ctx);
        SSL_set_fd(c->ssl, c->fd);
        SSL_set_tlsext_host_name(c->ssl, host);
        SSL_set1_host(c->ssl, host);
        if (SSL_connect(c->ssl) != 1) {
            long v = SSL_get_verify_result(c->ssl);
            say("net: %s: TLS failed (%s)", host, v != X509_V_OK ? X509_verify_cert_error_string(v) : "handshake");
            ERR_clear_error();
            conn_close(c);
            return 0;
        }
    }
    snprintf(c->host, sizeof c->host, "%s", host);
    snprintf(c->port, sizeof c->port, "%s", port);
    c->tls = tls;
    return 1;
}

static int conn_write(Conn *c, const char *p, size_t n)
{
    while (n) {
        int k = c->ssl ? SSL_write(c->ssl, p, (int)n) : (int)send(c->fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return 0;
        p += k;
        n -= (size_t)k;
    }
    return 1;
}

/* Fills the buffer; 0 at the end or on failure. */
static int conn_fill(Conn *c)
{
    int k = c->ssl ? SSL_read(c->ssl, c->buf, sizeof c->buf) : (int)recv(c->fd, c->buf, sizeof c->buf, 0);
    ERR_clear_error();
    c->at = 0;
    c->have = k > 0 ? (size_t)k : 0;
    return k > 0;
}

static int conn_line(Conn *c, char *line, size_t cap)
{
    size_t n = 0;
    for (;;) {
        if (c->at == c->have && !conn_fill(c)) return 0;
        char ch = c->buf[c->at++];
        if (ch == '\n') break;
        if (ch != '\r' && n + 1 < cap) line[n++] = ch;
    }
    line[n] = 0;
    return 1;
}

static int grow(Reply *r, size_t more)
{
    if (r->len + more > MAX_BODY) return 0;
    char *b = realloc(r->body, r->len + more + 1);
    if (!b) return 0;
    r->body = b;
    return 1;
}

/* n bytes of body, or all there are (n < 0). */
static int conn_body(Conn *c, Reply *r, long long n)
{
    while (n) {
        if (c->at == c->have && !conn_fill(c)) return n < 0;
        size_t k = c->have - c->at;
        if (n > 0 && (long long)k > n) k = (size_t)n;
        if (!grow(r, k)) return 0;
        memcpy(r->body + r->len, c->buf + c->at, k);
        r->len += k;
        r->body[r->len] = 0;
        c->at += k;
        if (n > 0) n -= (long long)k;
    }
    return 1;
}

/* One request on an open connection. 1 when the answer is whole. */
static int exchange(Conn *c, const char *request, size_t n, Reply *r, char *location, size_t cap)
{
    char line[4096];
    long long length = -1;
    int chunked = 0, keep = 1;
    r->len = 0;
    r->status = 0;
    location[0] = 0;
    if (!conn_write(c, request, n) || !conn_line(c, line, sizeof line)) return 0;
    if (sscanf(line, "HTTP/%*s %d", &r->status) != 1) return 0;
    while (conn_line(c, line, sizeof line) && line[0]) {
        char *v = strchr(line, ':');
        if (!v) continue;
        *v++ = 0;
        while (*v == ' ') v++;
        if (!strcasecmp(line, "content-length")) length = atoll(v);
        else if (!strcasecmp(line, "transfer-encoding")) chunked = strcasestr(v, "chunked") != NULL;
        else if (!strcasecmp(line, "connection")) keep = strcasestr(v, "close") == NULL;
        else if (!strcasecmp(line, "location")) snprintf(location, cap, "%s", v);
    }
    if (!grow(r, 0)) return 0;
    r->body[0] = 0;
    int whole = 1;
    if (r->status == 204 || r->status == 304) length = 0;
    if (chunked) {
        for (;;) {
            if (!conn_line(c, line, sizeof line)) return 0;
            long long k = strtoll(line, NULL, 16);
            if (k < 0) return 0;
            if (k == 0) break;
            if (!conn_body(c, r, k) || !conn_line(c, line, sizeof line)) return 0;
        }
        while (conn_line(c, line, sizeof line) && line[0]) { }
    } else {
        whole = conn_body(c, r, length);
        if (length < 0) keep = 0;
    }
    if (!keep || !whole) conn_close(c);
    return whole;
}

/* more: lines for the head, each with its end, or "". */
static Reply http_with(const char *url, const char *post, const char *bearer, const char *more)
{
    Reply r = { 0 };
    char at[2048], location[2048] = "";
    snprintf(at, sizeof at, "%s", url);
    for (int hop = 0; hop < 4; hop++) {
        int tls = !strncmp(at, "https://", 8);
        if (!tls && strncmp(at, "http://", 7)) break;
        const char *h = at + (tls ? 8 : 7), *path = strpbrk(h, "/?");
        char host[256], port[8], *colon;
        snprintf(host, sizeof host, "%.*s", (int)(path ? path - h : (long)strlen(h)), h);
        snprintf(port, sizeof port, "%s", tls ? "443" : "80");
        if ((colon = strchr(host, ':'))) {
            snprintf(port, sizeof port, "%s", colon + 1);
            *colon = 0;
        }
        size_t cap = strlen(at) + (post ? strlen(post) : 0) + (bearer ? strlen(bearer) : 0) + 1024;
        char *req = malloc(cap);
        if (!req) break;
        int n = snprintf(req, cap, "%s %s%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: KPuppy/" KPUPPY_VERSION "\r\nAccept: application/json, image/jpeg, image/png\r\n%s",
                         post ? "POST" : "GET", path && *path == '/' ? "" : "/", path ? path : "", host, more);
        if (bearer) n += snprintf(req + n, cap - n, "Authorization: Bearer %s\r\n", bearer);
        if (post) n += snprintf(req + n, cap - n, "Content-Type: application/%s\r\nContent-Length: %zu\r\n",
                                *post == '{' ? "json" : "x-www-form-urlencoded", strlen(post));
        n += snprintf(req + n, cap - n, "\r\n%s", post ? post : "");

        Conn *c = &conn;
        int kept = c->fd >= 0 && c->tls == tls && !strcmp(c->host, host) && !strcmp(c->port, port), ok = 0;
        if (kept || conn_open(c, host, port, tls)) {
            ok = exchange(c, req, (size_t)n, &r, location, sizeof location);
            /* the server had closed the kept connection: once more on a new one */
            if (!ok && kept && !r.status && conn_open(c, host, port, tls)) ok = exchange(c, req, (size_t)n, &r, location, sizeof location);
        }
        free(req);
        if (!ok) {
            conn_close(c);
            if (r.len < MAX_BODY - sizeof c->buf) r.status = 0; /* (a piece of a 4K film may be larger, and it did come) */
            break;
        }
        if (r.status < 301 || r.status > 308 || r.status == 304 || !location[0] || post) break;
        bearer = NULL; /* never to another address */
        if (location[0] == '/') snprintf(at, sizeof at, "%s://%s:%s%.1700s", tls ? "https" : "http", host, port, location);
        else snprintf(at, sizeof at, "%s", location);
    }
    return r;
}

Reply http(const char *url, const char *post, const char *bearer) { return http_with(url, post, bearer, ""); }

Reply http_piece(const char *url, int n)
{
    char range[60];
    snprintf(range, sizeof range, "Range: bytes=0-%d\r\n", n - 1);
    Reply a = http_with(url, NULL, NULL, range);
    if (a.status == 206) a.status = 200;
    return a;
}

/* ---- pictures ---- */

/* Shrinks to nw x nh by averaging the area each new pixel covers. */
static unsigned char *shrink(const unsigned char *px, int w, int h, int nw, int nh)
{
    unsigned char *out = malloc((size_t)nw * nh * 4);
    if (!out) return NULL;
    for (int y = 0; y < nh; y++) {
        int y0 = (int)((long long)y * h / nh), y1 = (int)((long long)(y + 1) * h / nh);
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < nw; x++) {
            int x0 = (int)((long long)x * w / nw), x1 = (int)((long long)(x + 1) * w / nw);
            if (x1 <= x0) x1 = x0 + 1;
            unsigned s[3] = { 0 }, n = (unsigned)((x1 - x0) * (y1 - y0));
            for (int j = y0; j < y1; j++) {
                const unsigned char *p = px + ((size_t)j * w + x0) * 4;
                for (int i = x0; i < x1; i++, p += 4) s[0] += p[0], s[1] += p[1], s[2] += p[2];
            }
            unsigned char *o = out + ((size_t)y * nw + x) * 4;
            for (int k = 0; k < 3; k++) o[k] = (unsigned char)(s[k] / n);
            o[3] = 255;
        }
    }
    return out;
}

/* libwebp's WebPDecoderConfig, the same in all versions of libwebp.so.7: the TV has the library, not its header. */
typedef struct {
    int input[10]; /* width, height... */
    struct {
        int colorspace, width, height, external;
        union { struct { unsigned char *px; int stride; size_t size; } rgba; struct { void *px[4]; int stride[4]; size_t size[4]; } yuva; } as;
        unsigned pad[4];
        void *own;
    } out;
    struct { int bypass_filtering, no_fancy_upsampling, use_cropping, crop[4], use_scaling, width, height, use_threads, room[8]; } how;
    size_t more[16]; /* room to spare */
} WebpSettings;

/* WebP, by the TV's own library (webOS 4.5 has it): more than half of KinoPub's wide pictures are in it, 3840 x 2160 most of them. It averages
   them down to the size wanted while it reads, on two cores, so the 33 MB of the whole are never written. */
static unsigned char *webp(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    typedef int (*Info)(const unsigned char *, size_t, int *, int *);
    typedef int (*Init)(WebpSettings *, int);
    typedef int (*Decode)(const unsigned char *, size_t, WebpSettings *);
#ifdef __ANDROID__
    return android_picture(file, len, w, h, fit_w, fit_h);
#endif
    void *lib = dlopen("libwebp.so.7", RTLD_NOW);
    Info info = NULL;
    Init init = NULL;
    Decode decode_it = NULL;
    if (lib) {
        *(void **)&info = dlsym(lib, "WebPGetInfo");
        *(void **)&init = dlsym(lib, "WebPInitDecoderConfigInternal");
        *(void **)&decode_it = dlsym(lib, "WebPDecode");
    }
    WebpSettings set;
    if (!info || !init || !decode_it || !info(file, len, w, h) || (long)*w * *h > MAX_PIXELS || !init(&set, 0x0200)) return NULL;
    float s = fmaxf((float)fit_w / *w, (float)fit_h / *h);
    if (s < 1) {
        *w = (int)ceilf(*w * s);
        *h = (int)ceilf(*h * s);
        set.how.use_scaling = 1;
        set.how.width = *w;
        set.how.height = *h;
    }
    set.how.use_threads = 1;
    set.out.colorspace = 1; /* RGBA */
    set.out.external = 1;
    set.out.as.rgba.stride = *w * 4;
    set.out.as.rgba.size = (size_t)*w * *h * 4;
    unsigned char *rgba = set.out.as.rgba.px = malloc(set.out.as.rgba.size);
    if (rgba && decode_it(file, len, &set)) { /* 0: well */
        free(rgba);
        rgba = NULL;
    }
    return rgba;
}

/* JPEG, by the libjpeg-turbo that comes with the app: several times faster than stb_image, and it reads a picture at 1/2, 1/4 or 1/8 size
   at once. KinoPub has wide ones of 3840 x 2160 and 5 MB. NULL: stb_image does it. */
static unsigned char *jpeg(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    typedef void *(*Init)(void);
    typedef int (*Header)(void *, unsigned char *, unsigned long, int *, int *, int *);
    typedef int (*Read)(void *, unsigned char *, unsigned long, unsigned char *, int, int, int, int, int);
    typedef int (*Destroy)(void *);
#ifdef __ANDROID__
    return android_picture(file, len, w, h, fit_w, fit_h);
#endif
    void *lib = dlopen("libturbojpeg.so.0", RTLD_NOW);
    Init init = NULL;
    Header header = NULL;
    Read read_it = NULL;
    Destroy destroy = NULL;
    if (lib) {
        *(void **)&init = dlsym(lib, "tjInitDecompress");
        *(void **)&header = dlsym(lib, "tjDecompressHeader2");
        *(void **)&read_it = dlsym(lib, "tjDecompress2");
        *(void **)&destroy = dlsym(lib, "tjDestroy");
    }
    void *tj = init && header && read_it && destroy ? init() : NULL;
    static SDL_atomic_t told;
    if (!SDL_AtomicSet(&told, 1)) say("pictures: JPEG by %s", tj ? "libjpeg-turbo" : "stb_image");
    if (!tj) return NULL;
    int fw, fh, sub, d = 8;
    unsigned char *in = (unsigned char *)file, *rgba = NULL;
    if (!header(tj, in, len, &fw, &fh, &sub) && fw > 0 && fh > 0 && (long)fw * fh <= MAX_PIXELS) {
        while (d > 1 && ((fw + d - 1) / d < fit_w || (fh + d - 1) / d < fit_h)) d /= 2;
        *w = (fw + d - 1) / d;
        *h = (fh + d - 1) / d;
        rgba = malloc((size_t)*w * *h * 4);
        if (rgba && read_it(tj, in, len, rgba, *w, *w * 4, *h, 7 /* RGBA */, 0)) {
            free(rgba);
            rgba = NULL;
        }
    }
    destroy(tj);
    return rgba;
}

/* The picture as it's shown, as a JPEG in place of its file: KinoPub's wide ones take half a second to read each time, this one a few hundredths. */
static void lighter(const Result *r, Reply *a)
{
    typedef void *(*Init)(void);
    typedef int (*Write)(void *, const unsigned char *, int, int, int, int, unsigned char **, unsigned long *, int, int, int);
    typedef int (*Destroy)(void *);
    typedef void (*Free)(unsigned char *);
    void *lib = dlopen("libturbojpeg.so.0", RTLD_NOW);
    Init init = NULL;
    Write write_it = NULL;
    Destroy destroy = NULL;
    Free let_go = NULL;
    if (lib) {
        *(void **)&init = dlsym(lib, "tjInitCompress");
        *(void **)&write_it = dlsym(lib, "tjCompress2");
        *(void **)&destroy = dlsym(lib, "tjDestroy");
        *(void **)&let_go = dlsym(lib, "tjFree");
    }
    void *tj = init && write_it && destroy && let_go ? init() : NULL;
    if (!tj) return;
    unsigned char *out = NULL;
    unsigned long n = 0;
    if (!write_it(tj, r->rgba, r->w, r->w * 4, r->h, 7 /* RGBA */, &out, &n, 0 /* 4:4:4 */, 95, 0) && n) {
        char *body = malloc(n + 1);
        if (body) {
            memcpy(body, out, n);
            body[n] = 0;
            free(a->body);
            a->body = body;
            a->len = n;
        }
    }
    if (out) let_go(out);
    destroy(tj);
}

static void decode(Result *r, const Reply *a, int fit_w, int fit_h)
{
    Uint32 began = SDL_GetTicks();
    int n;
    const unsigned char *file = (const unsigned char *)a->body;
    if (a->len > 12 && !memcmp(file + 8, "WEBP", 4)) {
        r->rgba = webp(file, a->len, &r->w, &r->h, fit_w, fit_h);
    } else if (a->len > 2 && file[0] == 0xff && file[1] == 0xd8 && (r->rgba = jpeg(file, a->len, &r->w, &r->h, fit_w, fit_h))) {
        /* done */
    } else if (!stbi_info_from_memory(file, (int)a->len, &r->w, &r->h, &n) || (long)r->w * r->h > MAX_PIXELS) {
        say("picture: %zu bytes, %d x %d, begins %.4s: %s", a->len, r->w, r->h, a->len > 12 ? a->body + 8 : "", stbi_failure_reason() ? stbi_failure_reason() : "too large");
        return;
    } else {
        r->rgba = stbi_load_from_memory(file, (int)a->len, &r->w, &r->h, &n, 4);
    }
    if (!r->rgba) return;
    if (SDL_GetTicks() - began > 300) say("picture: %s of %zu KB took %u ms to read, %d x %d", file[0] == 0xff ? "JPEG" : "WebP or PNG", a->len / 1024, SDL_GetTicks() - began, r->w, r->h);
    float s = fmaxf((float)fit_w / r->w, (float)fit_h / r->h);
    if (s >= 1) return;
    int nw = (int)ceilf(r->w * s), nh = (int)ceilf(r->h * s);
    unsigned char *small = shrink(r->rgba, r->w, r->h, nw, nh);
    if (!small) return;
    free(r->rgba);
    r->rgba = small;
    r->w = nw;
    r->h = nh;
}

/* ---- workers ---- */

typedef struct Job {
    Result *r;
    char *url, *post;
    int rank, file;   /* the lower rank goes first, and of one rank the last asked */
    int fit_w, fit_h; /* a picture, when set */
    void (*fn)(Result *);
    struct Job *next;
} Job;

static SDL_mutex *lock, *decoding[2]; /* pictures: large ones, small ones */
void (*net_decoded)(Result *r);
static SDL_cond *wake;
static Job *jobs;
static Result *done, **done_tail = &done;
Uint32 net_event = (Uint32)-1;

/* Pictures' files as they came, so that going back to one is only a decode. Under lock. */
enum { KEPT = 400, KEPT_BYTES = 16 << 20 };
static struct { char *url, *body; size_t len; unsigned used; } kept[KEPT];
static size_t kept_bytes;
static unsigned kept_clock;

static Reply kept_get(const char *url)
{
    Reply r = { 0 };
    SDL_LockMutex(lock);
    for (int i = 0; i < KEPT; i++)
        if (kept[i].url && !strcmp(kept[i].url, url) && (r.body = malloc(kept[i].len + 1))) {
            memcpy(r.body, kept[i].body, kept[i].len + 1);
            r.len = kept[i].len;
            r.status = 200;
            kept[i].used = ++kept_clock;
            break;
        }
    SDL_UnlockMutex(lock);
    return r;
}

/* Takes the body. */
static void kept_put(const char *url, char *body, size_t len)
{
    SDL_LockMutex(lock);
    int free_one = -1;
    for (int i = 0; i < KEPT && body; i++) {
        if (!kept[i].url) free_one = i;
        else if (!strcmp(kept[i].url, url)) len = KEPT_BYTES; /* another worker has just put it */
    }
    if (len > KEPT_BYTES / 8) {
        SDL_UnlockMutex(lock);
        free(body);
        return;
    }
    while (free_one < 0 || kept_bytes + len > KEPT_BYTES) {
        int old = -1;
        for (int i = 0; i < KEPT; i++) if (kept[i].url && (old < 0 || kept[i].used < kept[old].used)) old = i;
        if (old < 0) break;
        kept_bytes -= kept[old].len;
        free(kept[old].url);
        free(kept[old].body);
        kept[old].url = kept[old].body = NULL;
        free_one = old;
    }
    kept[free_one].url = strdup(url);
    kept[free_one].body = body;
    kept[free_one].len = len;
    kept[free_one].used = ++kept_clock;
    kept_bytes += len;
    SDL_UnlockMutex(lock);
}

static int worker(void *arg)
{
    (void)arg;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); /* the frame goes first */
    for (;;) {
        SDL_LockMutex(lock);
        while (!jobs) SDL_CondWait(wake, lock);
        Job *j = jobs;
        jobs = j->next;
        SDL_UnlockMutex(lock);
        Result *r = j->r;
        if (j->fn) {
            r->body = j->url;
            j->url = NULL;
            j->fn(r);
        } else if (j->fit_w) {
            Reply a = kept_get(j->url);
            int had = a.status == 200, on_disk = 0;
            if (!had && (a.body = disk_get(j->url, &a.len, FOR_GOOD))) a.status = 200, on_disk = 1;
            if (!a.status) a = http(j->url, NULL, NULL);
            r->status = a.status;
            if (a.status == 200) {
                /* one at a time: a large one takes tens of megabytes, and a core the frame could use. Posters don't wait for one */
                SDL_mutex *turn = decoding[j->fit_w < 480];
                SDL_LockMutex(turn);
                Uint32 began = SDL_GetTicks();
                decode(r, &a, j->fit_w, j->fit_h);
                if (r->rgba && !had && !on_disk && SDL_GetTicks() - began > 100) lighter(r, &a);
                if (r->rgba && net_decoded) net_decoded(r);
                SDL_UnlockMutex(turn);
            }
            if (r->rgba && !had && !on_disk) disk_put(j->url, a.body, a.len);
            if (!r->rgba && on_disk) disk_drop(j->url);
            if (r->rgba && !had) kept_put(j->url, a.body, a.len);
            else free(a.body);
            if (!r->rgba) say("picture: status %d, not shown", a.status);
        } else {
            Reply a = j->file ? http(j->url, NULL, NULL) : r->from->call(j->url, j->post);
            r->status = a.status;
            r->body = a.body;
        }
        free(j->url);
        free(j->post);
        free(j);
        SDL_LockMutex(lock);
        *done_tail = r;
        done_tail = &r->next;
        SDL_UnlockMutex(lock);
        SDL_Event e = { .type = net_event };
        SDL_PushEvent(&e);
    }
    return 0;
}

static void add(Job *j, int tag, int a, int b)
{
    j->r = calloc(1, sizeof *j->r);
    j->r->tag = tag;
    j->r->a = a;
    j->r->b = b;
    j->r->from = cinema; /* it may be another by the time it's done */
    SDL_LockMutex(lock);
    Job **p = &jobs;
    while (*p && (*p)->rank < j->rank) p = &(*p)->next;
    j->next = *p;
    *p = j;
    SDL_CondSignal(wake);
    SDL_UnlockMutex(lock);
}

/* (SDL's locks may be taken again by who has them) */
void net_hold(int on) { on ? SDL_LockMutex(lock) : SDL_UnlockMutex(lock); }

void job_api(const char *path, const char *post, int tag, int a, int b)
{
    Job *j = calloc(1, sizeof *j);
    j->url = strdup(path);
    if (post) j->post = strdup(post);
    add(j, tag, a, b);
}

void job_file(const char *url, int tag, int a, int b)
{
    Job *j = calloc(1, sizeof *j);
    j->url = strdup(url);
    j->file = 1;
    add(j, tag, a, b);
}

int job_drop(int tag, int a, int b)
{
    SDL_LockMutex(lock);
    Job **p = &jobs, *j;
    while (*p && !((*p)->r->tag == tag && (*p)->r->a == a && (*p)->r->b == b)) p = &(*p)->next;
    if ((j = *p)) *p = j->next;
    SDL_UnlockMutex(lock);
    if (!j) return 0;
    result_free(j->r);
    free(j->url);
    free(j->post);
    free(j);
    return 1;
}

void job_call(void (*fn)(Result *r), const char *about, int tag, int b)
{
    Job *j = calloc(1, sizeof *j);
    j->fn = fn;
    j->url = about ? strdup(about) : NULL;
    add(j, tag, 0, b);
}

/* The address a playlist names, whole. */
static void beside(const char *playlist, const char *name, size_t n, char *out, size_t cap)
{
    const char *host = strstr(playlist, "://"), *path = host ? strchr(host + 3, '/') : NULL, *end = playlist + strcspn(playlist, "?");
    if (n > 7 && (!strncmp(name, "http://", 7) || !strncmp(name, "https://", 8))) end = playlist;
    else if (path && n && *name == '/') end = path;
    else while (path && end > path + 1 && end[-1] != '/') end--;
    snprintf(out, cap, "%.*s%.*s", (int)(end - playlist), playlist, (int)n, name);
}

int stream_status(const char *address)
{
    int status = 0;
    static const char *const what[] = { "playlist", "its first stream", "its first piece" };
    char url[2048], next[2048];
    snprintf(url, sizeof url, "%s", address);
    for (int hop = 0; hop < 3; hop++) {
        Reply a = hop || strstr(url, ".m3u8") ? http(url, NULL, NULL) : http_piece(url, 1000); /* (else it's a whole film) */
        status = a.status;
        int list = a.status == 200 && a.body && !strncmp(a.body, "#EXTM3U", 7), named = 0;
        say("look: %s: status %d, %zu bytes%s", what[hop], a.status, a.len, list ? "" : ", not a playlist");
        for (const char *s = list ? a.body : ""; *s && !named;) {
            size_t n = strcspn(s, "\r\n");
            if (!strncmp(s, "#EXT-X-STREAM-INF", 17)) say("look: %.*s", (int)(n > 200 ? 200 : n), s);
            if (n && *s != '#') {
                beside(url, s, n, next, sizeof next);
                named = 1;
            }
            s += n;
            s += strspn(s, "\r\n");
        }
        free(a.body);
        if (!named) break;
        strcpy(url, next);
    }
    return status;
}

void stream_look(Result *r) { r->status = stream_status(r->body ? r->body : ""); }

void job_image(const char *url, int tag, int a, int b, int fit_w, int fit_h, int rank)
{
    Job *j = calloc(1, sizeof *j);
    j->url = strdup(url);
    j->fit_w = fit_w;
    j->fit_h = fit_h;
    j->rank = rank;
    add(j, tag, a, b);
}

Result *net_poll(void)
{
    SDL_LockMutex(lock);
    Result *r = done;
    if (r) {
        done = r->next;
        if (!done) done_tail = &done;
    }
    SDL_UnlockMutex(lock);
    return r;
}

void result_free(Result *r)
{
    free(r->body);
    free(r->rgba);
    free(r);
}

void net_start(const char *ca_file)
{
    signal(SIGPIPE, SIG_IGN);
    ctx = SSL_CTX_new(TLS_client_method());
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
    SSL_CTX_set_mode(ctx, SSL_MODE_AUTO_RETRY);
    const char *more = getenv("SSL_CERT_FILE"); /* (a computer behind a proxy) */
    if (SSL_CTX_load_verify_locations(ctx, more ? more : ca_file, NULL) != 1) say("net: no certificates in %s", ca_file);
    lock = SDL_CreateMutex();
    wake = SDL_CreateCond();
    decoding[0] = SDL_CreateMutex();
    decoding[1] = SDL_CreateMutex();
    net_event = SDL_RegisterEvents(1);
    for (int i = 0; i < WORKERS; i++) SDL_DetachThread(SDL_CreateThread(worker, "kpuppy-net", NULL));
}
