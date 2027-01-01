/* VoKino: its sign-in and addresses, and its answers put in the form KinoPub's have, which cinema.c reads. It has no description:
 * all here is as its own web player does it. */
#include "cinema.h"
#include "json.h"
#include "log.h"
#include "net.h"
#include "shared.h"
#include "words.h"

#include <netdb.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static char base[200] = "https://api.vokino.pro", door[200] = "web.vokino.pro"; /* door: where the sign-in is, host[:port] */
static char file[600];
static SDL_mutex *lock;  /* the token, and people's numbers; never held for long */
static char token[300], email[120], device[12], leaving[300]; /* leaving: of the sign-in just given up */
static SDL_mutex *turn;  /* when it may be asked next */
static SDL_mutex *pages; /* the answers kept for a moment; a worker holds it while it waits for one */
static SDL_mutex *line_lock; /* the sign-in's connection */
static int line = -1;

/* ---- the token ---- */

static void init(const char *data_dir)
{
    lock = SDL_CreateMutex();
    line_lock = SDL_CreateMutex();
    turn = SDL_CreateMutex();
    pages = SDL_CreateMutex();
    const char *other = getenv("KPUPPY_VOKINO"); /* (a stand-in, on a computer) */
    if (other) snprintf(base, sizeof base, "http://%s", other), snprintf(door, sizeof door, "%s", other);
    snprintf(file, sizeof file, "%s/vokino.json", data_dir);
    char text[1000] = "";
    FILE *f = fopen(file, "r");
    if (f) {
        text[fread(text, 1, sizeof text - 1, f)] = 0;
        fclose(f);
    }
    cJSON *o = cJSON_Parse(text);
    snprintf(token, sizeof token, "%s", str(o, "token"));
    snprintf(email, sizeof email, "%s", str(o, "email"));
    snprintf(device, sizeof device, "%s", str(o, "device"));
    cJSON_Delete(o);
}

/* The device's number stays when the token goes: the account has room for three devices. */
static void save(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "token", token);
    cJSON_AddStringToObject(o, "email", email);
    cJSON_AddStringToObject(o, "device", device);
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!keep_file(file, text)) say("sign-in could not be saved: it will be asked for again");
    free(text);
}

/* (without the device's number, which each has of its own) */
static char *keep(void)
{
    SDL_LockMutex(lock);
    cJSON *o = token[0] ? cJSON_CreateObject() : NULL;
    if (o) cJSON_AddStringToObject(o, "token", token), cJSON_AddStringToObject(o, "email", email);
    SDL_UnlockMutex(lock);
    char *text = o ? cJSON_PrintUnformatted(o) : NULL;
    cJSON_Delete(o);
    return text;
}

static void take(const char *text)
{
    cJSON *o = cJSON_Parse(text);
    SDL_LockMutex(lock);
    snprintf(token, sizeof token, "%s", str(o, "token"));
    snprintf(email, sizeof email, "%s", str(o, "email"));
    save();
    SDL_UnlockMutex(lock);
    cJSON_Delete(o);
}

static int signed_in(void)
{
    SDL_LockMutex(lock);
    int in = token[0] != 0;
    SDL_UnlockMutex(lock);
    return in;
}

static void sign_out(void)
{
    SDL_LockMutex(lock);
    strcpy(leaving, token);
    token[0] = email[0] = 0;
    save();
    SDL_UnlockMutex(lock);
}

static void forget_had(void);

static void leave(Result *r)
{
    char url[1200], coded[900];
    encode(coded, sizeof coded, leaving);
    snprintf(url, sizeof url, "%s/v2/logout?token=%s", base, coded);
    Reply a = http(url, NULL, NULL);
    say("out of VoKino: status %d", a.status);
    r->status = a.status;
    free(a.body);
    forget_had();
}

/* ---- signing in: a code comes over a WebSocket, and the token once the code is entered on the site ----
 * Their server takes this only unencrypted (over https it sends one back to http), as their own player does. */

static const char browser[] = "Mozilla/5.0 (Web0S; Linux/SmartTV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/53.0.2785.34 Safari/537.36 WebAppManager KPuppy/" KPUPPY_VERSION;

static void hang_up(void)
{
    if (line >= 0) close(line);
    line = -1;
}

static int hear(void *to, size_t n)
{
    for (size_t got = 0; got < n;) {
        ssize_t k = recv(line, (char *)to + got, n - got, 0);
        if (k <= 0) return 0;
        got += (size_t)k;
    }
    return 1;
}

/* A text frame. A client's has to be masked; a mask of zeros leaves it as it is. */
static int tell(const char *text)
{
    unsigned char frame[1300] = { 0x81 };
    size_t n = strlen(text), at = 2;
    if (n > sizeof frame - 8) return 0;
    if (n < 126) frame[1] = (unsigned char)(0x80 | n);
    else frame[1] = 0x80 | 126, frame[2] = (unsigned char)(n >> 8), frame[3] = (unsigned char)n, at = 4;
    memcpy(frame + at + 4, text, n);
    n += at + 4;
    return send(line, frame, n, MSG_NOSIGNAL) == (ssize_t)n;
}

/* An event of theirs: how, and what's with it, in the terms of socket.io. */
static int event(const char *how, const char *more)
{
    char text[900];
    snprintf(text, sizeof text, "42[\"client\",{%s\"useragent\":\"%s\",\"device_type\":\"webos\",\"platform_version\":\"4.5.0\",\"device_id\":\"%s\",\"name\":\"KPuppy\",\"method\":\"%s\",\"canparse\":false,\"version\":2.1}]",
             more, browser, device, how);
    return tell(text);
}

/* The next message, malloc'd; NULL: the line is dead, or (quiet is set) nothing came for `ms`. */
static char *listen_for(int ms, int *quiet)
{
    unsigned char head[2], size[8];
    struct timeval tv = { ms / 1000, ms % 1000 * 1000 };
    fd_set in;
    *quiet = 0;
    for (;;) {
        FD_ZERO(&in);
        FD_SET(line, &in);
        if (select(line + 1, &in, NULL, NULL, &tv) == 0) return *quiet = 1, NULL; /* (Linux takes the time that's gone off tv) */
        if (!hear(head, 2)) return NULL;
        size_t n = head[1] & 127;
        int extra = n == 126 ? 2 : n == 127 ? 8 : 0;
        if (extra && !hear(size, (size_t)extra)) return NULL;
        if (extra) n = 0;
        for (int i = 0; i < extra; i++) n = n << 8 | size[i];
        if (n > 200000) return NULL;
        char *text = calloc(1, n + 1);
        if (!text || !hear(text, n) || (head[0] & 15) == 8) return free(text), NULL;
        if (!strcmp(text, "2")) tell("3"); /* are you there? */
        else if ((head[0] & 15) == 1 && *text) return text;
        free(text);
    }
}

static int call_up(void)
{
    char host[200], port[8] = "80", ask[400], answer[2000] = "", *colon;
    struct addrinfo hints = { .ai_socktype = SOCK_STREAM }, *list = NULL;
    snprintf(host, sizeof host, "%s", door);
    if ((colon = strchr(host, ':'))) snprintf(port, sizeof port, "%s", colon + 1), *colon = 0;
    if (getaddrinfo(host, port, &hints, &list)) return 0;
    for (struct addrinfo *a = list; a && line < 0; a = a->ai_next) {
        struct timeval tv = { .tv_sec = 15 };
        line = socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol);
        if (line < 0) continue;
        setsockopt(line, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(line, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        if (connect(line, a->ai_addr, a->ai_addrlen)) hang_up();
    }
    freeaddrinfo(list);
    if (line < 0) return 0;
    int n = snprintf(ask, sizeof ask, "GET /socket.io/?EIO=4&transport=websocket HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                      "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: S1B1cHB5IG9uIGEgVFYhIQ==\r\n\r\n", door);
    if (send(line, ask, (size_t)n, MSG_NOSIGNAL) != n) return 0;
    for (n = 0; n < (int)sizeof answer - 1 && !strstr(answer, "\r\n\r\n"); n++) if (!hear(answer + n, 1)) return 0;
    return !strncmp(answer, "HTTP/1.1 101", 12);
}

/* What an event of theirs says, or NULL. */
static const cJSON *heard(cJSON *o, const char *how)
{
    const cJSON *m = cJSON_GetArrayItem(o, 1);
    return !strcmp(str(m, "method"), how) ? m : NULL;
}

static void ask_code(Result *r)
{
    SDL_LockMutex(line_lock);
    hang_up();
    if (!device[0]) snprintf(device, sizeof device, "%u", (unsigned)(time(NULL) * 1000003u ^ SDL_GetPerformanceCounter()) >> 1 | 1);
    DeviceCode c = { .address = "vokino.pro", .interval = 1 };
    int step = 0, quiet;
    char hello[400];
    snprintf(hello, sizeof hello, "40{\"useragent\":\"%s\",\"device_type\":\"webos\",\"platform_version\":\"4.5.0\"}", browser);
    Uint32 began = SDL_GetTicks();
    int alive = call_up();
    while (alive && !c.user_code[0] && SDL_GetTicks() - began < 20000) {
        char *s = listen_for(step == 1 ? 1000 : 2000, &quiet);
        if (!s && !quiet) break;
        if (s && *s == '0') tell(hello);
        else if (s && !strncmp(s, "40", 2)) event("start", ""), step = 1;
        else if (s && !strncmp(s, "42", 2)) {
            cJSON *o = cJSON_Parse(s + 2);
            const cJSON *m = heard(o, "code"), *code = at(m, "code");
            if (cJSON_IsNumber(code)) snprintf(c.user_code, sizeof c.user_code, "%.0f", code->valuedouble);
            else snprintf(c.user_code, sizeof c.user_code, "%s", str(m, "code"));
            cJSON_Delete(o);
        }
        /* its own pace: without the "sync" between them the site refuses the code later */
        else if (quiet && step == 1) event("account", "\"type\":\"sync\",\"accounts\":[],"), step = 2;
        else if (quiet && step == 2) event("account", "\"type\":\"code\","), step = 3;
        free(s);
    }
    r->status = c.user_code[0] ? 200 : 0;
    code_given(r, &c);
    say("VoKino's sign-in code: %s", r->status ? "there" : "none");
    if (!r->status) hang_up();
    SDL_UnlockMutex(line_lock);
}

static void poll_code(Result *r)
{
    int quiet = 0;
    r->status = 202;
    SDL_LockMutex(line_lock);
    char *s = line >= 0 ? listen_for(3000, &quiet) : NULL;
    if (!s && !quiet) r->status = 410;
    cJSON *o = s && !strncmp(s, "42", 2) ? cJSON_Parse(s + 2) : NULL;
    const cJSON *data = at(heard(o, "auth"), "data");
    const char *t = str(data, "token");
    if (*t && strlen(t) < sizeof token) {
        SDL_LockMutex(lock);
        strcpy(token, t);
        snprintf(email, sizeof email, "%s", str(data, "email"));
        save();
        SDL_UnlockMutex(lock);
        r->status = 200;
    }
    cJSON_Delete(o);
    free(s);
    if (r->status == 200) shared_tell(&vokino);
    if (r->status != 202) {
        hang_up();
        say("VoKino's sign-in: %s", r->status == 200 ? "done" : "the code no longer works");
    }
    SDL_UnlockMutex(line_lock);
}

/* ---- asking ---- */

/* One request. It allows about two a second, by turns: over that the answer is an error 429, and it's asked again a little later. An error
 * comes with the status 200, and its own in the body. */
static Reply get(const char *path)
{
    static Uint32 next, pace = 600; /* ms from one to the next */
    Reply a = { 0 };
    char url[2048], coded[900];
    SDL_LockMutex(lock);
    encode(coded, sizeof coded, token);
    SDL_UnlockMutex(lock);
    if (!coded[0]) return (Reply){ .status = 401 };
    snprintf(url, sizeof url, "%s%s%ctoken=%s", base, path, strchr(path, '?') ? '&' : '?', coded);
    for (int again = 0; again < 6; again++) {
        SDL_LockMutex(turn);
        Uint32 now = SDL_GetTicks();
        int wait = (Sint32)(next - now) > 0 ? (int)(next - now) : 0;
        next = now + (Uint32)wait + pace;
        SDL_UnlockMutex(turn);
        SDL_Delay((Uint32)wait);
        free(a.body);
        a = http(url, NULL, NULL);
        const char *b = a.body ? a.body + strspn(a.body, " \r\n") : "";
        if (a.status == 200 && !strncmp(b, "{\"error\"", 8)) { /* (it goes first; a whole list isn't read twice for it) */
            cJSON *o = cJSON_Parse(b);
            const cJSON *e = at(o, "error");
            if (cJSON_IsNumber(e) && e->valuedouble) a.status = (int)e->valuedouble;
            else if (truth(e) || *str(o, "error")) a.status = 500;
            cJSON_Delete(o);
        }
        if (a.status != 429) break;
        SDL_LockMutex(turn);
        next = SDL_GetTicks() + 1500;
        if (pace < 1600) pace += 200;
        SDL_UnlockMutex(turn);
    }
    say("vokino %.*s: %d, %zu bytes", (int)strcspn(path, "?"), path, a.status, a.len);
    if (a.status >= 400 && a.body) say("vokino says: %.160s", a.body);
    return a;
}

/* What was answered a moment ago: a title's page asks several things that are all in one answer. */
static struct { char path[200], *body; Uint32 at; } had[6];

static void forget_had(void)
{
    SDL_LockMutex(pages);
    for (int i = 0; i < 6; i++) free(had[i].body), had[i].body = NULL;
    SDL_UnlockMutex(pages);
}

/* Parsed; NULL: status says why. once: it's no longer kept, as addresses in it may be of no use a second time. */
static cJSON *look(const char *path, int once, int *status)
{
    cJSON *o = NULL;
    int old = 0;
    SDL_LockMutex(pages); /* (who asks for the same meanwhile finds it here) */
    for (int i = 0; i < 6 && !o; i++) {
        if (!had[i].body || (Sint32)(had[i].at - had[old].at) < 0) old = i;
        if (!had[i].body || strcmp(had[i].path, path) || SDL_GetTicks() - had[i].at > 90000) continue;
        o = cJSON_Parse(had[i].body);
        *status = 200;
        if (once) free(had[i].body), had[i].body = NULL;
    }
    if (!o) {
        Reply a = get(path);
        *status = a.status;
        o = a.status == 200 && a.body ? cJSON_Parse(a.body) : NULL;
        if (o && !once && strlen(path) < sizeof had->path) {
            free(had[old].body);
            strcpy(had[old].path, path);
            had[old].body = a.body;
            had[old].at = SDL_GetTicks();
        } else free(a.body);
    }
    SDL_UnlockMutex(pages);
    return o;
}

/* ---- its answers in KinoPub's form ---- */

/* The words of a list like "драма, комедия" as [{"title":...}]. */
static void words(cJSON *to, const char *key, const char *list)
{
    cJSON *a = cJSON_AddArrayToObject(to, key), *o;
    while (*(list += strspn(list, ", "))) {
        char one[80];
        size_t n = strcspn(list, ",");
        copy(one, sizeof one, list, n);
        cJSON_AddItemToArray(a, o = cJSON_CreateObject());
        cJSON_AddStringToObject(o, "title", one);
        list += n;
    }
}

/* Most of its pictures are TMDb's, whose addresses have the size in them. */
static void picture(cJSON *to, const char *key, const char *url, const char *size)
{
    char s[600];
    const char *p = strstr(url, "/image/t/p/"), *rest = p ? strchr(p + 11, '/') : NULL;
    if (strncmp(url, "http", 4)) return;
    if (rest) snprintf(s, sizeof s, "%.*s%s%s", (int)(p + 11 - url), url, size, rest);
    else snprintf(s, sizeof s, "%s", url);
    cJSON_AddStringToObject(to, key, s);
}

/* What it says of a title, in a list and on its page. */
static cJSON *item_of(const cJSON *d)
{
    cJSON *o = cJSON_CreateObject(), *p;
    const char *name = str(d, "name"), *other = str(d, "originalname"), *wide = str(d, "wide_poster");
    char title[400];
    double minutes = num(d, "runtime");
    snprintf(title, sizeof title, "%s%s%s", name, *other && strcmp(name, other) ? " / " : "", strcmp(name, other) ? other : "");
    cJSON_AddStringToObject(o, "id", str(d, "id"));
    cJSON_AddStringToObject(o, "type", truth(at(d, "is_tv")) ? "serial" : "movie");
    cJSON_AddStringToObject(o, "title", title);
    cJSON_AddNumberToObject(o, "year", num(d, "released"));
    cJSON_AddNumberToObject(o, "kinopoisk_rating", num(d, "rating_kp"));
    cJSON_AddNumberToObject(o, "imdb_rating", num(d, "rating_imdb"));
    cJSON_AddNumberToObject(cJSON_AddObjectToObject(o, "duration"), "average", minutes > 300 ? minutes * 60 : minutes); /* (as fill() takes it) */
    words(o, "genres", str(d, "genre"));
    words(o, "countries", str(d, "country"));
    cJSON_AddStringToObject(o, "plot", str(d, "about"));
    p = cJSON_AddObjectToObject(o, "posters");
    picture(p, "medium", str(d, "poster"), "w342");
    picture(p, "big", str(d, "poster"), "w600_and_h900_bestv2");
    picture(p, "wide", *wide ? wide : str(at(d, "bg_poster"), "backdrop"), "w1280");
    return o;
}

/* Its titles after those that are there, each once. */
static void add_titles(cJSON *to, const cJSON *channels)
{
    const cJSON *c, *t;
    cJSON_ArrayForEach(c, channels) {
        const char *id = str(at(c, "details"), "id");
        int there = !*id;
        for (t = to->child; t && !there; t = t->next) there = !strcmp(str(t, "id"), id);
        if (!there) cJSON_AddItemToArray(to, item_of(at(c, "details")));
    }
}

static char *printed(cJSON *o)
{
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static char *titles(const cJSON *list)
{
    cJSON *o = cJSON_CreateObject(), *p;
    const cJSON *page = at(list, "page");
    add_titles(cJSON_AddArrayToObject(o, "items"), at(list, "channels"));
    p = cJSON_AddObjectToObject(o, "pagination");
    cJSON_AddNumberToObject(p, "current", num(page, "current"));
    cJSON_AddNumberToObject(p, "total", num(page, "current") + (*str(page, "next") != 0));
    return printed(o);
}

static char *similar(const cJSON *view)
{
    cJSON *o = cJSON_CreateObject(), *items = cJSON_AddArrayToObject(o, "items");
    add_titles(items, at(view, "sequelsAndPrequels"));
    add_titles(items, at(view, "similars"));
    return printed(o);
}

/* Actors are looked for by their numbers, which only the pages of what they're in tell. */
static struct { char name[120], id[40]; } person[300];
static int persons;

static void people(cJSON *to, const cJSON *casts)
{
    char all[600] = "";
    const cJSON *c;
    SDL_LockMutex(lock);
    cJSON_ArrayForEach(c, casts) {
        const char *name = str(c, "title"), *id = strstr(str(c, "playlist_url"), "cast=");
        size_t n = strlen(all);
        if (!*name || strlen(name) >= sizeof person->name || !id || n + strlen(name) + 3 > sizeof all) continue;
        snprintf(all + n, sizeof all - n, "%s%s", n ? ", " : "", name);
        int k = 0;
        while (k < 300 && strcmp(person[k].name, name)) k++;
        if (k == 300) k = persons++ % 300;
        strcpy(person[k].name, name);
        copy(person[k].id, sizeof person->id, id + 5, strcspn(id + 5, "&"));
    }
    SDL_UnlockMutex(lock);
    cJSON_AddStringToObject(to, "cast", all);
}

/* Where it takes videos from, the best first: what a TV of webOS 4.5 was seen to play and seek in. Not here: those it couldn't play,
 * and Coconut, which is KinoPub itself. */
static const struct { const char *name; int films; } good[] = { { "vokino", 0 }, { "zetflix", 0 }, { "mango", 1 }, { "vkmovie", 1 }, { "filmix", 0 }, { "rutube", 1 }, { "videobase", 0 }, { "alloha", 0 } }; /* (Alloha has films in AV1, which that TV can't show) */
enum { GOOD = sizeof good / sizeof *good };

/* The path of an address of theirs, without the token. */
static void path_of(const char *url, char *out, size_t cap)
{
    const char *p = strstr(url, "/v2/");
    size_t n = 0;
    for (p = p ? p : ""; *p && n + 1 < cap;) {
        if ((*p == '?' || *p == '&') && !strncmp(p + 1, "token=", 6)) {
            const char *rest = p + 1 + strcspn(p + 1, "&");
            if (*rest && *p == '?') out[n++] = '?', rest++;
            p = rest;
            continue;
        }
        /* a voice's name may stand there as it is */
        if ((unsigned char)*p <= ' ' || (unsigned char)*p >= 0x80) n += n + 4 < cap ? (size_t)snprintf(out + n, cap - n, "%%%02X", (unsigned char)*p) : 0, p++;
        else out[n++] = *p++;
    }
    out[n] = 0;
}

/* The one that's called so, or the first that isn't in tried; NULL: there are no more. */
static const cJSON *source_of(const cJSON *view, int serial, const char *name, unsigned tried, int *number)
{
    const cJSON *s, *best = NULL;
    *number = GOOD;
    cJSON_ArrayForEach(s, at(view, "online")) {
        char slug[80];
        const char *p = strstr(str(s, "playlist_url"), "/online/");
        if (!p || truth(at(s, "disabled"))) continue;
        copy(slug, sizeof slug, p + 8, strcspn(p + 8, "/?"));
        for (int i = 0; i < GOOD; i++) {
            if (strcasecmp(slug, good[i].name) || (serial && good[i].films) || tried >> i & 1) continue;
            if (name && !strcmp(s->string, name)) return *number = i, s;
            if (i < *number) *number = i, best = s;
        }
    }
    return best;
}

static cJSON *place(const cJSON *channel)
{
    const cJSON *t = at(channel, "timeline");
    double now = num(t, "current"), all = num(t, "time");
    cJSON *w = cJSON_CreateObject();
    cJSON_AddNumberToObject(w, "status", all > 0 && now >= all * 0.95 ? 1 : now > 0 ? 0 : -1);
    cJSON_AddNumberToObject(w, "time", now);
    return w;
}

/* A video's address, among those of its other qualities. */
static void add_file(cJSON *files, const cJSON *c)
{
    static const char *const known[] = { "2160p", "1080p", "720p", "480p", "1080p60" };
    const char *url = str(c, "stream_url"), *q = str(c, "quality_full");
    int k = 1; /* "Авто", or the film's name */
    if (strncmp(url, "http", 4)) return;
    for (int i = 0; i < 4; i++) if (strstr(q, known[i])) k = i;
    if (strstr(q, "4K")) k = 0;
    if (strstr(q, "360p") || strstr(q, "240p")) k = 3;
    if (strstr(q, "60FPS")) k = 4; /* (the smaller file, too) */
    cJSON *f = cJSON_CreateObject();
    cJSON_AddStringToObject(f, "quality", known[k]);
    cJSON_AddStringToObject(f, "codec", strstr(q, "HDR") ? "HDR" : "");
    cJSON_AddStringToObject(cJSON_AddObjectToObject(f, "url"), strstr(url, ".m3u8") ? "hls" : "http", url);
    /* the TV begins a playlist of all qualities at its worst: after those of one */
    int to = cJSON_GetArraySize(files), any = !strncasecmp(q, "auto", 4) || !strncmp(q, "Авто", 8);
    if (any) cJSON_AddTrueToObject(f, "any");
    while (!any && to && cJSON_HasObjectItem(cJSON_GetArrayItem(files, to - 1), "any")) to--;
    cJSON_InsertItemInArray(files, to, f);
}

/* The videos of a source's answer; without their addresses unless they're to be played. 0: it has none. */
static int videos(cJSON *item, const cJSON *channels, const char *id, int play)
{
    const cJSON *c, *e;
    cJSON *files = NULL, *v;
    int n = 0;
    cJSON_ArrayForEach(c, channels) {
        if (cJSON_IsArray(at(c, "submenu"))) {
            cJSON *season = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(season, "episodes");
            int s = 0, k = 0;
            cJSON_ArrayForEach(e, at(c, "submenu")) {
                const cJSON *d = at(e, "details");
                const char *ident = str(e, "ident");
                int es = 0, number = 0;
                k++;
                if (strncmp(ident, id, strlen(id)) || sscanf(ident + strlen(id), "_%d_%d", &es, &number) != 2) es = atoi(str(c, "title")), number = k;
                if (!s) s = es ? es : 1;
                cJSON_AddItemToArray(list, v = cJSON_CreateObject());
                cJSON_AddNumberToObject(v, "number", number);
                cJSON_AddStringToObject(v, "title", str(d, "title"));
                cJSON_AddNumberToObject(v, "duration", num(d, "duration") * 60);
                picture(v, "thumbnail", str(d, "poster"), "w500");
                cJSON_AddItemToObject(v, "watching", place(e));
                if (play) add_file(cJSON_AddArrayToObject(v, "files"), e);
                n++;
            }
            cJSON_AddNumberToObject(season, "number", s);
            if (!at(item, "seasons")) cJSON_AddArrayToObject(item, "seasons");
            cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(item, "seasons"), season);
        } else if (*str(c, "stream_url")) {
            if (!files) {
                cJSON_AddItemToArray(cJSON_AddArrayToObject(item, "videos"), v = cJSON_CreateObject());
                cJSON_AddNumberToObject(v, "number", 1);
                cJSON_AddItemToObject(v, "watching", place(c));
                files = cJSON_AddArrayToObject(v, "files");
            }
            if (play) add_file(files, c);
            n++;
        }
    }
    return n;
}

/* The voices a source has as videos of their own; the address of the one wanted, when it isn't the one that's there. */
static void voices(cJSON *item, const cJSON *answer, const char *wanted, char *path, size_t cap)
{
    const cJSON *m, *v;
    *path = 0;
    cJSON_ArrayForEach(m, at(answer, "menu")) {
        const cJSON *list = at(m, "submenu") ? at(m, "submenu") : at(m, "sumbenu"); /* (so one of them spells it) */
        if (strcmp(str(m, "title"), "Перевод") || !cJSON_IsArray(list)) continue;
        cJSON *all = cJSON_AddArrayToObject(item, "voices"), *o;
        const char *now = "";
        cJSON_ArrayForEach(v, list) {
            const char *name = str(v, "title");
            cJSON_AddItemToArray(all, o = cJSON_CreateObject());
            cJSON_AddStringToObject(o, "title", name);
            if (truth(at(v, "selected"))) now = name;
            else if (*wanted && !strcmp(name, wanted)) path_of(str(v, "playlist_url"), path, cap);
        }
        cJSON_AddStringToObject(item, "voice", *path ? wanted : now);
        break;
    }
}

/* A series' answer has its videos in one quality, and the others' addresses in a menu: they're put to the same episodes. */
static void qualities(cJSON *item, const cJSON *answer, const char *id)
{
    const cJSON *m, *q, *s, *e, *files;
    char path[1000];
    int got;
    const cJSON *first = at(answer, "channels"), *sub = first ? at(first->child, "submenu") : NULL;
    const char *there = str(sub ? sub->child : NULL, "quality_full");
    cJSON_ArrayForEach(m, at(answer, "menu")) {
        if (strcmp(str(m, "title"), "Качество") || !cJSON_IsArray(at(m, "submenu"))) continue;
        cJSON_ArrayForEach(q, at(m, "submenu")) {
            const char *name = str(q, "title");
            if (!strpbrk(name, "0123456789") || !strcmp(name, there)) continue; /* (one is "Не выбрано") */
            path_of(str(q, "playlist_url"), path, sizeof path);
            cJSON *a = *path ? look(path, 1, &got) : NULL, *other = cJSON_CreateObject();
            videos(other, at(a, "channels"), id, 1);
            const cJSON *season = cJSON_GetArrayItem(at(item, "seasons"), 0);
            for (s = at(other, "seasons") ? at(other, "seasons")->child : NULL; s && season; s = s->next, season = season->next) {
                const cJSON *theirs = at(s, "episodes"), *ours = at(season, "episodes"), *episode = ours ? ours->child : NULL;
                for (e = theirs ? theirs->child : NULL; e && episode; e = e->next, episode = episode->next) {
                    if (num(e, "number") != num(episode, "number") || num(s, "number") != num(season, "number")) break;
                    files = at(e, "files");
                    if (!files || !cJSON_IsArray(at(episode, "files"))) continue;
                    while (files->child) cJSON_AddItemToArray((cJSON *)at(episode, "files"), cJSON_DetachItemFromArray((cJSON *)files, 0));
                }
            }
            cJSON_Delete(other);
            cJSON_Delete(a);
        }
    }
}

/* The titles of a list's first pages in one answer, as a row shows them all; no further page once there are enough. */
static char *many(const char *path, int pages, int enough, int *status)
{
    char one[120];
    cJSON *all = NULL, *o = NULL;
    for (int k = 1; k <= pages; k++) {
        snprintf(one, sizeof one, "%s?page=%d", path, k);
        Reply r = get(one);
        o = r.status == 200 && r.body ? cJSON_Parse(r.body) : NULL;
        free(r.body);
        if (!o) *status = r.status == 200 ? 500 : r.status; /* (some of them would look like all) */
        if (!o) break;
        *status = 200;
        int last = !*str(at(o, "page"), "next") || !cJSON_GetArraySize(at(o, "channels"));
        if (!all) all = cJSON_CreateArray();
        add_titles(all, at(o, "channels"));
        cJSON_Delete(o);
        if (last || cJSON_GetArraySize(all) >= enough) break;
    }
    if (!o) return cJSON_Delete(all), NULL;
    o = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "items", all);
    return printed(o);
}

/* All about a title with its videos, from that source and in that voice, or as it comes. play: with their addresses, and those are new. */
static char *title(const char *id, const char *source, const char *voice, int play, int *status)
{
    char path[1000];
    snprintf(path, sizeof path, "/v2/view/%s", id);
    cJSON *view = look(path, 0, status);
    if (!view) return NULL;
    const cJSON *d = at(view, "details"), *s;
    cJSON *o = cJSON_CreateObject(), *item = item_of(d), *list;
    int serial = truth(at(d, "is_tv")), k;
    cJSON_AddItemToObject(o, "item", item);
    cJSON_AddStringToObject(item, "director", str(d, "director"));
    people(item, at(view, "casts"));
    list = cJSON_AddArrayToObject(item, "sources");
    for (unsigned tried = 0; (s = source_of(view, serial, NULL, tried, &k)); tried |= 1u << k) cJSON_AddItemToArray(list, cJSON_CreateString(s->string));
    int there = 0;
    unsigned tried = 0;
    for (int i = 0; i < 4 && !there && (s = source_of(view, serial, source, tried, &k)); i++, tried |= 1u << k) {
        int got;
        path_of(str(s, "playlist_url"), path, sizeof path);
        cJSON *a = look(path, play, &got);
        if (a) voices(item, a, voice, path, sizeof path);
        if (a && *path) {
            cJSON *b = look(path, play, &got);
            if (b) cJSON_Delete(a), a = b;
            else cJSON_ReplaceItemInObjectCaseSensitive(item, "voice", cJSON_CreateString(""));
        }
        there = videos(item, at(a, "channels"), id, play);
        if (there && play && at(item, "seasons") && !at(item, "voices")) qualities(item, a, id);
        cJSON_Delete(a);
        if (there) cJSON_AddStringToObject(item, "source", s->string);
        else cJSON_DeleteItemFromObjectCaseSensitive(item, "voices"), cJSON_DeleteItemFromObjectCaseSensitive(item, "voice"), say("vokino: nothing from %s", s->string);
    }
    cJSON_Delete(view);
    return printed(o);
}

static const char *const genres[] = { "боевик", "фэнтези", "фантастика", "триллер", "военный", "детектив", "комедия", "драма", "ужасы", "криминал", "мелодрама", "вестерн", "биография", "детский", "фильм-нуар",
                                      "история", "короткометражка", "музыка", "мюзикл", "приключения", "семейный", "спорт", "дорама" };
static const char *const countries[] = { "США", "Россия", "СССР", "Великобритания", "Франция", "Германия", "Италия", "Испания", "Канада", "Австралия", "Япония", "Корея Южная", "Китай", "Гонконг", "Индия", "Турция",
                                         "Украина", "Беларусь", "Казахстан", "Польша", "Чехия", "Венгрия", "Бельгия", "Нидерланды", "Австрия", "Швейцария", "Швеция", "Дания", "Норвегия", "Финляндия", "Ирландия",
                                         "Исландия", "Португалия", "Греция", "Израиль", "Мексика", "Бразилия", "Аргентина", "Новая Зеландия", "Таиланд" };
enum { GENRES = sizeof genres / sizeof *genres, COUNTRIES = sizeof countries / sizeof *countries };

/* The filters' names, which it tells nowhere. */
static char *names(const char *const *name, int n)
{
    cJSON *o = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(o, "items"), *v;
    for (int i = 0; i < n; i++) {
        cJSON_AddItemToArray(list, v = cJSON_CreateObject());
        cJSON_AddNumberToObject(v, "id", i + 1);
        cJSON_AddStringToObject(v, "title", name[i]);
    }
    return printed(o);
}

static char *user(const cJSON *auth)
{
    cJSON *o = cJSON_CreateObject(), *u = cJSON_AddObjectToObject(o, "user");
    SDL_LockMutex(lock);
    cJSON_AddStringToObject(u, "username", email);
    SDL_UnlockMutex(lock);
    cJSON_AddBoolToObject(cJSON_AddObjectToObject(u, "subscription"), "active", num(auth, "is_vip") >= 3); /* as its player sees it */
    return printed(o);
}

/* A path is one of theirs, or a word of our own (see below) and what it's about. */
static Reply call(const char *path, const char *post)
{
    Reply a = { 0 };
    char id[40] = "", address[60];
    const char *more = strchr(path, ' ');
    if (more) copy(id, sizeof id, more + 1, strcspn(more + 1, "|"));
    snprintf(address, sizeof address, "/v2/view/%s", id);
    cJSON *o = NULL;
    if (!strcmp(path, "genres")) a.status = 200, a.body = names(genres, GENRES);
    else if (!strcmp(path, "countries")) a.status = 200, a.body = names(countries, COUNTRIES);
    else if (!strcmp(path, "nothing")) a.status = 200, a.body = strdup("{\"items\":[]}");
    else if (!strncmp(path, "about ", 6)) a.body = title(id, NULL, "", 0, &a.status);
    else if (!strncmp(path, "files ", 6)) { /* the source and the voice after it */
        char source[40] = "", voice[250] = "";
        const char *s = strchr(path, '|'), *v = s ? strchr(s + 1, '|') : NULL;
        if (v) copy(source, sizeof source, s + 1, (size_t)(v - s - 1)), snprintf(voice, sizeof voice, "%s", v + 1);
        a.body = title(id, source, voice, 1, &a.status);
    }
    else if (!strncmp(path, "kept ", 5)) { /* as KinoPub tells the folders a title is in */
        o = look(address, 0, &a.status);
        a.body = o ? strdup(truth(at(at(o, "bookmarks"), "watch")) ? "{\"folders\":[{\"id\":1}]}" : "{\"folders\":[]}") : NULL;
    }
    else if (!strncmp(path, "all ", 4)) a.body = many(path + 4, 8, strstr(path, "timeline") ? 40 : 1000, &a.status);
    else if (!strncmp(path, "similar ", 8)) o = look(address, 0, &a.status), a.body = o ? similar(o) : NULL;
    else {
        Reply r = get(path);
        a.status = r.status;
        o = r.status == 200 && r.body ? cJSON_Parse(r.body) : NULL;
        free(r.body);
        if (strstr(path, "watch?") || !strncmp(path, "/v2/bookmarks/", 14)) forget_had(); /* it says otherwise now */
        if (!strcmp(path, "/v2/check_auth")) {
            if (o && cJSON_IsFalse(at(o, "auth"))) a.status = 401;
            a.body = o ? user(o) : NULL;
        }
        else a.body = o ? titles(o) : NULL;
        if (!o && a.status == 200) a.status = 500;
    }
    cJSON_Delete(o);
    a.len = a.body ? strlen(a.body) : 0;
    return a;
}

/* 401, 403: the token may be of a device that's no longer in the account, and another of those that share the sign-in may have a new one.
 * With none there one has to sign in again, for the others too. Lists still come with such a token, so a 403 alone doesn't tell. */
static Reply call_shared(const char *path, const char *post)
{
    Reply a = call(path, post);
    if (a.status != 401 && a.status != 403) return a;
    if (shared_newer(&vokino)) {
        free(a.body);
        a = call(path, post);
    }
    if (a.status == 403) {
        Reply b = call("/v2/check_auth", NULL);
        if (b.status == 401) a.status = 401;
        free(b.body);
    }
    return a;
}

/* ---- what it's asked for ---- */

static const char *list_address(const List *l, int page)
{
    static const char *const sort[] = { [KP_NEW] = "new", [KP_VIEWED] = "hybrid", [KP_LIKED] = "rating", [KP_LATELY] = "hybrid", [KP_HOT] = "watching", [KP_POPULAR] = "hybrid" };
    static char path[600];
    char coded[200];
    int n = 0;
    /* only what it has: the years one by one, no ratings, nothing that's KinoPub's */
    if ((l->from != l->to) || l->kinopoisk || l->imdb || l->finished) return NULL;
    if (l->type && (!strcmp(l->type, "concert") || !strcmp(l->type, "3D"))) return NULL;
#define ADD(...) (n += snprintf(path + n, sizeof path - (size_t)n, __VA_ARGS__))
    if (l->what == KP_GENRES) return "genres";
    if (l->what == KP_COUNTRIES) return "countries";
    if (l->what == KP_HISTORY) return "all /v2/timeline/list";
    if (l->what == KP_FOLDER) return "all /v2/bookmarks/bookmark_list";
    if (l->what == KP_BEGUN) return "/v2/continue-watching/list";
    if (l->what == KP_COLLECTIONS) ADD("/v2/compilations/list");
    else if (l->what == KP_COLLECTION) ADD("/v2/compilations/content/%s", kp_key(l->id));
    else if (l->what >= (int)(sizeof sort / sizeof *sort) || !sort[l->what]) return NULL;
    else {
        ADD("/v2/list?sort=%s&type=%s", sort[l->what], l->type);
        if (l->genre > 0 && l->genre <= GENRES) encode(coded, sizeof coded, genres[l->genre - 1]), ADD("&genre=%s", coded);
        if (l->country > 0 && l->country <= COUNTRIES) encode(coded, sizeof coded, countries[l->country - 1]), ADD("&country=%s", coded);
        if (l->to) ADD("&year=%d", l->to);
        if (l->uhd) ADD("&uhd=true");
    }
    if (page > 1) ADD("%cpage=%d", strchr(path, '?') ? '&' : '?', page);
#undef ADD
    return path;
}

static const char *about_address(int id)
{
    static char path[60];
    snprintf(path, sizeof path, "about %s", kp_key(id));
    return path;
}

static void ask_list(const List *l, int page, int tag, int a, int b)
{
    const char *path = list_address(l, page);
    job_api(path ? path : "nothing", NULL, tag, a, b);
}

static void ask_about(int id, int tag, int a, int b) { job_api(about_address(id), NULL, tag, a, b); }
static void ask_user(int tag, int a, int b) { job_api("/v2/check_auth", NULL, tag, a, b); }

static void ask_similar(int id, int tag, int a, int b)
{
    char path[60];
    snprintf(path, sizeof path, "similar %s", kp_key(id));
    job_api(path, NULL, tag, a, b);
}

static void ask_folders_of(int id, int tag, int a, int b)
{
    char path[60];
    snprintf(path, sizeof path, "kept %s", kp_key(id));
    job_api(path, NULL, tag, a, b);
}

/* Its marks are all set by asking for an address. A film's or an episode's name in them: */
static const char *ident(int id, int season, int video)
{
    static char s[80];
    if (season) snprintf(s, sizeof s, "%s_%d_%d", kp_key(id), season, video);
    else snprintf(s, sizeof s, "%s", kp_key(id));
    return s;
}

static void tell_time(int id, int season, int video, int seconds, int length, int tag, int a, int b)
{
    char path[200];
    snprintf(path, sizeof path, "/v2/timeline/watch?ident=%s&current=%d&time=%d&webplayer=true", ident(id, season, video), seconds, length);
    job_api(length > 0 ? path : "nothing", NULL, tag, a, b);
}

static void tell_seen(int id, int season, int video, int seen, int tag, int a, int b)
{
    char path[200];
    snprintf(path, sizeof path, seen ? "/v2/timeline/watch?ident=%s&current=60&time=60&webplayer=true" : "/v2/timeline/unwatch?ident=%s", ident(id, season, video));
    job_api(path, NULL, tag, a, b);
}

static void tell_forget(int id, int tag, int a, int b)
{
    char path[120];
    snprintf(path, sizeof path, "/v2/timeline/unwatch?ident=%s&all=true", kp_key(id));
    job_api(path, NULL, tag, a, b);
}

static void tell_folder(int folder, int id, int in, int tag, int a, int b)
{
    char path[120];
    snprintf(path, sizeof path, "/v2/bookmarks/%s?id=%s", in ? "add" : "remove", kp_key(id));
    job_api(path, NULL, tag, a, b);
}

static void ask_files(int id, const char *source, const char *voice, int tag, int a, int b)
{
    char path[400];
    snprintf(path, sizeof path, "files %s|%s|%.*s", kp_key(id), source, (int)kp_key_name(voice), voice);
    job_api(path, NULL, tag, a, b);
}

/* It looks in titles alone. */
static void ask_search(const char *what, int where, int many, int page, int tag, int a, int b)
{
    char path[900], coded[800];
    encode(coded, sizeof coded, what);
    snprintf(path, sizeof path, "/v2/search?name=%s&page=%d", coded, page);
    job_api(where == IN_TITLES ? path : "nothing", NULL, tag, a, b);
}

static void ask_person(const char *name, int directs, int tag, int a, int b)
{
    char path[500], coded[370];
    int k = 0;
    encode(coded, sizeof coded, name);
    snprintf(path, sizeof path, "/v2/list?sort=hybrid&director=%s", coded);
    SDL_LockMutex(lock);
    while (k < 300 && strcmp(person[k].name, name)) k++;
    if (!directs && k < 300) snprintf(path, sizeof path, "/v2/list?sort=hybrid&cast=%s", person[k].id);
    SDL_UnlockMutex(lock);
    job_api(directs || k < 300 ? path : "nothing", NULL, tag, a, b);
}

const Cinema vokino = {
    .name = "VoKino", .key = "v", .at_once = 2, /* (get() makes them wait for each other) */
    .init = init,
    .signed_in = signed_in,
    .sign_out = sign_out,
    .keep = keep,
    .take = take,
    .leave = leave,
    .call = call_shared,
    .ask_code = ask_code,
    .poll_code = poll_code,
    .list_address = list_address,
    .about_address = about_address,
    .ask_list = ask_list,
    .ask_search = ask_search,
    .ask_person = ask_person,
    .ask_similar = ask_similar,
    .ask_about = ask_about,
    .ask_files = ask_files,
    .ask_folders_of = ask_folders_of,
    .tell_time = tell_time,
    .tell_seen = tell_seen,
    .tell_forget = tell_forget,
    .tell_folder = tell_folder,
    .ask_user = ask_user,
};
