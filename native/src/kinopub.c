/* KinoPub: its sign-in and tokens, and what it's asked for. Its answers are read in cinema.c. */
#include "cinema.h"
#include "json.h"
#include "log.h"
#include "platform.h"
#include "shared.h"

#include <fcntl.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>

#ifndef KPUPPY_CLIENT_SECRET
#define KPUPPY_CLIENT_SECRET ""
#endif
#define CLIENT "client_id=xbmc&client_secret=" KPUPPY_CLIENT_SECRET

static char base[200] = "https://api.service-kp.com";
static char file[600];
static SDL_mutex *lock; /* the tokens; never held over a request: the screen asks under it */
static SDL_mutex *renewing; /* one renewal at a time */
static SDL_mutex *one;  /* search for a server at a time */
static char access_token[512], refresh_token[512], leaving[512]; /* leaving: of the sign-in just given up */
static long long expires;

/* ---- tokens ---- */

/* Under lock. */
static char *as_text(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "access", access_token);
    cJSON_AddStringToObject(o, "refresh", refresh_token);
    cJSON_AddNumberToObject(o, "expires", (double)expires);
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return text;
}

static void save(void)
{
    char *text = as_text();
    if (!keep_file(file, text)) say("sign-in could not be saved: it will be asked for again");
    free(text);
}

static void from_text(const char *text)
{
    cJSON *o = cJSON_Parse(text);
    snprintf(access_token, sizeof access_token, "%s", str(o, "access"));
    snprintf(refresh_token, sizeof refresh_token, "%s", str(o, "refresh"));
    expires = (long long)num(o, "expires");
    cJSON_Delete(o);
}

static char *keep(void)
{
    SDL_LockMutex(lock);
    char *text = refresh_token[0] ? as_text() : NULL;
    SDL_UnlockMutex(lock);
    return text;
}

static void take(const char *text)
{
    SDL_LockMutex(lock);
    from_text(text);
    save();
    SDL_UnlockMutex(lock);
}

static void init(const char *data_dir)
{
    lock = SDL_CreateMutex();
    renewing = SDL_CreateMutex();
    one = SDL_CreateMutex();
    const char *other = getenv("KPUPPY_API"); /* (a stand-in, on a computer) */
    if (other) snprintf(base, sizeof base, "%s", other);
    snprintf(file, sizeof file, "%s/tokens.json", data_dir);
    int fd = open(file, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    char text[2048];
    ssize_t n = read(fd, text, sizeof text - 1);
    close(fd);
    text[n > 0 ? n : 0] = 0;
    from_text(text);
}

static int signed_in(void)
{
    SDL_LockMutex(lock);
    int in = refresh_token[0] != 0;
    SDL_UnlockMutex(lock);
    return in;
}

/* shortcut: a token out of date by then (it's good for a day) leaves the TV in the account's list, as an unanswered call does. */
static void leave(Result *r)
{
    char url[300];
    snprintf(url, sizeof url, "%s/v1/device/unlink", base);
    Reply a = http(url, "", leaving);
    say("the TV out of the account's list: status %d", a.status);
    r->status = a.status;
    free(a.body);
}

static void sign_out(void)
{
    SDL_LockMutex(lock);
    strcpy(leaving, access_token);
    access_token[0] = refresh_token[0] = 0;
    unlink(file);
    SDL_UnlockMutex(lock);
}

/* Takes the tokens out of an answer (under lock). */
static int take_tokens(const char *json)
{
    cJSON *o = cJSON_Parse(json);
    const char *a = str(o, "access_token"), *r = str(o, "refresh_token");
    int ok = *a && *r && strlen(a) < sizeof access_token && strlen(r) < sizeof refresh_token;
    if (ok) {
        strcpy(access_token, a);
        strcpy(refresh_token, r);
        expires = (long long)time(NULL) + (long long)num(o, "expires_in") - 60;
        save();
    }
    cJSON_Delete(o);
    return ok;
}

/* 1: there's a good token; 0: no answer (the sign-in stays); -1: it's no longer valid. Not under lock: it takes as long as a request. */
static int renew(const char *refresh)
{
    char url[260], coded[1600], body[2000];
    encode(coded, sizeof coded, refresh);
    snprintf(url, sizeof url, "%s/oauth2/token", base);
    snprintf(body, sizeof body, "grant_type=refresh_token&" CLIENT "&refresh_token=%s", coded);
    Reply a = http(url, body, NULL);
    say("sign-in renewed: status %d", a.status);
    /* only KinoPub's own refusal ends the sign-in: a 400 of something on the way has no such body */
    cJSON *o = a.body ? cJSON_Parse(a.body) : NULL;
    int refused = (a.status == 400 || a.status == 401) && *str(o, "error");
    cJSON_Delete(o);
    SDL_LockMutex(lock);
    int same = !strcmp(refresh, refresh_token); /* (not signed out meanwhile) */
    int ok = same && a.status == 200 && take_tokens(a.body);
    if (same && refused) say("sign-in: the token to renew with was refused");
    SDL_UnlockMutex(lock);
    free(a.body);
    return ok ? 1 : !same || refused ? -1 : 0;
}

/* Under lock: what there is to ask with. 1: a good token; 0: it has to be renewed; -1: no sign-in. was: the token that got a 401, or NULL. */
static int token_now(char *token, size_t cap, char *refresh, const char *was)
{
    /* 401 with the token another worker has renewed meanwhile: only try again */
    int stale = time(NULL) >= expires || (was && !strcmp(was, access_token));
    strcpy(refresh, refresh_token);
    snprintf(token, cap, "%s", access_token);
    return !refresh_token[0] ? -1 : stale ? 0 : 1;
}

/* Another of the devices that share the sign-in may have renewed it: then its token is taken. As token_now() answers. */
static int token_there(char *token, size_t cap, char *refresh, const char *was)
{
    if (!shared_newer(&kinopub)) return 0;
    SDL_LockMutex(lock);
    int state = token_now(token, cap, refresh, was);
    SDL_UnlockMutex(lock);
    return state;
}

/* The token to ask with, renewed if it has to be. As renew() answers. */
static int token_for(char *token, size_t cap, const char *was)
{
    char refresh[sizeof refresh_token];
    SDL_LockMutex(lock);
    int state = token_now(token, cap, refresh, was);
    SDL_UnlockMutex(lock);
    if (state) return state;
    SDL_LockMutex(renewing);
    SDL_LockMutex(lock); /* once more: the one before may have done it */
    state = token_now(token, cap, refresh, was);
    SDL_UnlockMutex(lock);
    if (!state) state = token_there(token, cap, refresh, was);
    if (!state) {
        state = renew(refresh);
        if (state > 0) shared_tell(&kinopub);
        /* refused: another device was quicker a moment ago, and the server has its token once that device has told */
        for (int i = 0; i < 4 && state < 0 && shared_on(); i++) {
            SDL_Delay(i * 1000);
            if (token_there(token, cap, refresh, was) > 0) state = 1;
        }
        SDL_LockMutex(lock);
        snprintf(token, cap, "%s", access_token);
        SDL_UnlockMutex(lock);
    }
    SDL_UnlockMutex(renewing);
    return state;
}

static Reply call(const char *path, const char *post)
{
    Reply a = { 0 };
    char url[1024], token[512] = "", was[512];
    snprintf(url, sizeof url, "%s%s", base, path);
    for (int again = 0; again < 2; again++) {
        snprintf(was, sizeof was, "%s", token);
        int state = token_for(token, sizeof token, again ? was : NULL);
        if (state <= 0) {
            free(a.body);
            a = (Reply){ .status = state < 0 ? 401 : 0 };
            return a;
        }
        free(a.body);
        a = http(url, post, token);
        if (a.status != 401) break;
        /* still 401 with a token just given: it isn't the sign-in that's refused, so the sign-in stays */
        if (again) a.status = 403;
    }
    int n = (int)strcspn(path, "?");
    say("api %.*s: %d, %zu bytes", n, path, a.status, a.len);
    if (a.status >= 400 && a.body) say("api says: %.120s", a.body);
    return a;
}

static void ask_code(Result *r)
{
    char url[260];
    snprintf(url, sizeof url, "%s/oauth2/device", base);
    Reply a = http(url, "grant_type=device_code&" CLIENT, NULL);
    DeviceCode c = { 0 };
    cJSON *o = a.body ? cJSON_Parse(a.body) : NULL;
    snprintf(c.code, sizeof c.code, "%s", str(o, "code"));
    snprintf(c.user_code, sizeof c.user_code, "%s", str(o, "user_code"));
    snprintf(c.address, sizeof c.address, "%s", str(o, "verification_uri"));
    c.interval = (int)num(o, "interval");
    if (c.interval < 3) c.interval = 5;
    r->status = c.user_code[0] ? 200 : a.status == 200 ? 500 : a.status;
    code_given(r, &c);
    say("sign-in code: status %d", a.status);
    cJSON_Delete(o);
    free(a.body);
}

static void poll_code(Result *r)
{
    char url[260], coded[400], body[800];
    encode(coded, sizeof coded, kp_code.code);
    snprintf(url, sizeof url, "%s/oauth2/device", base);
    snprintf(body, sizeof body, "grant_type=device_token&" CLIENT "&code=%s", coded);
    Reply a = http(url, body, NULL);
    cJSON *o = a.body ? cJSON_Parse(a.body) : NULL;
    if (!strcmp(str(o, "error"), "authorization_pending") || a.status == 0) {
        r->status = 202;
    } else {
        SDL_LockMutex(lock);
        r->status = a.status == 200 && take_tokens(a.body) ? 200 : 410;
        SDL_UnlockMutex(lock);
        if (r->status == 200) shared_tell(&kinopub);
        say("sign-in: %s", r->status == 200 ? "done" : "the code no longer works");
    }
    cJSON_Delete(o);
    free(a.body);
}

/* ---- another server ---- */

static SDL_atomic_t finding; /* the number of the search waited for */
static char tried[80];       /* under lock */

void kp_find_for(int number) { SDL_AtomicSet(&finding, number); }

void kp_finding(char *server, size_t cap)
{
    SDL_LockMutex(lock);
    snprintf(server, cap, "%s", tried);
    SDL_UnlockMutex(lock);
}

/* ---- what KinoPub is asked for ---- */
static const char *list_address(const List *l, int page)
{
    static const char *const order[] = { [KP_NEW] = "created-", [KP_VIEWED] = "views-", [KP_LIKED] = "rating-", [KP_BY_KINOPOISK] = "kinopoisk_rating-",
                                         [KP_BY_IMDB] = "imdb_rating-", [KP_BY_YEAR] = "year-", [KP_LATELY] = "views-" };
    static const char *const other[] = { [KP_HOT] = "items/hot", [KP_POPULAR] = "items/popular", [KP_GENRES] = "genres", [KP_COUNTRIES] = "countries",
                                         [KP_COLLECTIONS] = "collections", [KP_COLLECTION] = "collections/view", [KP_CHANNELS] = "tv", [KP_BEGUN] = "watching/movies?subscribed=1",
                                         [KP_FOLLOWED] = "watching/serials?subscribed=1", [KP_HISTORY] = "history", [KP_FOLDERS] = "bookmarks", [KP_FOLDER] = "bookmarks" };
    static char path[400];
    int n, from = l->from, to = l->to;
    if (l->type && (!strncmp(l->type, "mult", 4) || !strcmp(l->type, "anime"))) return NULL; /* they're films and series here */
    if (l->what == KP_FOLDER && !l->id) return NULL;
#define ADD(...) (n += snprintf(path + n, sizeof path - (size_t)n, __VA_ARGS__))
#define PARAM(...) (ADD("%c", strchr(path, '?') ? '&' : '?'), ADD(__VA_ARGS__))
    if (l->what <= KP_LATELY) n = snprintf(path, sizeof path, "/v1/items?type=%s&sort=%s", l->type, order[l->what]);
    else n = snprintf(path, sizeof path, "/v1/%s", other[l->what]);
    if (l->what == KP_HOT || l->what == KP_POPULAR) PARAM("type=%s", l->type);
    if (l->what == KP_COLLECTION) PARAM("id=%d", l->id);
    if (l->what == KP_FOLDER) ADD("/%d", l->id);
    if (l->what == KP_LATELY) to = this_year(), from = to - 1;
    if (l->many) PARAM("perpage=%d", l->many);
    if (page) PARAM("page=%d", page);
    if (l->genre) PARAM("genre=%d", l->genre);
    if (l->country) PARAM("country=%d", l->country);
    if (from && from == to) PARAM("year=%d", to);
    else if (from) PARAM("year=%d-%d", from, to);
    if (l->kinopoisk || l->imdb) PARAM("conditions%%5B0%%5D=%s_rating%%3E%%3D%d", l->kinopoisk ? "kinopoisk" : "imdb", l->kinopoisk ? l->kinopoisk : l->imdb);
    if (l->uhd) PARAM("quality=4");
    if (l->finished) PARAM("finished=1"); /* (KinoPub ignores 0) */
#undef PARAM
#undef ADD
    return path;
}

static const char *about_address(int id)
{
    static char path[64];
    snprintf(path, sizeof path, "/v1/items/%d?nolinks=1", id);
    return path;
}

static void ask_list(const List *l, int page, int tag, int a, int b) { job_api(list_address(l, page), NULL, tag, a, b); }
static void ask_about(int id, int tag, int a, int b) { job_api(about_address(id), NULL, tag, a, b); }
static void ask_user(int tag, int a, int b) { job_api("/v1/user", NULL, tag, a, b); }
static void ask_device(int tag, int a, int b) { job_api("/v1/device/info", NULL, tag, a, b); }

/* An address with the numbers in it. */
static void ask(int tag, int a, int b, const char *post, const char *format, ...)
{
    char path[160];
    va_list v;
    va_start(v, format);
    vsnprintf(path, sizeof path, format, v);
    va_end(v);
    job_api(path, post, tag, a, b);
}

static void ask_similar(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/items/similar?id=%d", id); }
static void ask_files(int id, const char *source, const char *voice, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/items/%d", id); }
static void ask_folders_of(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/bookmarks/get-item-folders?item=%d", id); }
static void tell_follow(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/watching/togglewatchlist?id=%d", id); }
static void tell_vote(int id, int good, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/items/vote?id=%d&like=%d", id, good); }
static void tell_forget(int id, int tag, int a, int b) { ask(tag, a, b, "", "/v1/history/clear-for-item?id=%d", id); } /* in a body it's a 400 */

static void ask_search(const char *words, int where, int many, int page, int tag, int a, int b)
{
    /* it looks in titles alone, unless it's told where */
    static const char *const places[PLACES] = { "", "&field=director", "&field=cast" };
    char path[900], coded[800];
    encode(coded, sizeof coded, words);
    snprintf(path, sizeof path, "/v1/items/search?perpage=%d&page=%d%s&q=%s", many, page, places[where], coded);
    job_api(path, NULL, tag, a, b);
}

static void ask_person(const char *name, int directs, int tag, int a, int b)
{
    char path[500], coded[370];
    encode(coded, sizeof coded, name);
    snprintf(path, sizeof path, "/v1/items?%s=%s&sort=views-&perpage=50", directs ? "director" : "actor", coded);
    job_api(path, NULL, tag, a, b);
}

/* A film has no season: 0. */
static void tell_time(int id, int season, int video, int seconds, int length, int tag, int a, int b)
{
    if (season) ask(tag, a, b, NULL, "/v1/watching/marktime?id=%d&time=%d&video=%d&season=%d", id, seconds, video, season);
    else ask(tag, a, b, NULL, "/v1/watching/marktime?id=%d&time=%d&video=%d", id, seconds, video);
}

/* It only takes the other way round than it was. */
static void tell_seen(int id, int season, int video, int seen, int tag, int a, int b)
{
    if (season) ask(tag, a, b, NULL, "/v1/watching/toggle?id=%d&video=%d&season=%d", id, video, season);
    else ask(tag, a, b, NULL, "/v1/watching/toggle?id=%d&video=%d", id, video);
}

static void tell_season(int id, int season, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/watching/toggle?id=%d&season=%d", id, season); }

static void tell_folder(int folder, int id, int in, int tag, int a, int b)
{
    char body[80];
    snprintf(body, sizeof body, "{\"item\":%d,\"folder\":%d}", id, folder);
    job_api(in ? "/v1/bookmarks/add" : "/v1/bookmarks/remove-item", body, tag, a, b);
}

static void tell_new_folder(const char *name, int tag, int a, int b)
{
    char body[400];
    int n = snprintf(body, sizeof body, "{\"title\":\"");
    for (const char *c = name; *c && n < (int)sizeof body - 5; c++) {
        if (*c == '"' || *c == '\\') body[n++] = '\\';
        if ((unsigned char)*c >= ' ') body[n++] = *c;
    }
    strcpy(body + n, "\"}");
    job_api("/v1/bookmarks/create", body, tag, a, b);
}

static void tell_no_folder(int folder, int tag, int a, int b)
{
    char body[40];
    snprintf(body, sizeof body, "{\"folder\":%d}", folder);
    job_api("/v1/bookmarks/remove-folder", body, tag, a, b);
}

static void tell_setting(int device, const char *key, int value, int tag, int a, int b)
{
    char body[80];
    snprintf(body, sizeof body, "{\"%s\":%d}", key, value);
    ask(tag, a, b, body, "/v1/device/%d/settings", device);
}

static void tell_name(const char *hardware, int tag, int a, int b)
{
    char body[200];
    snprintf(body, sizeof body, "{\"title\":\"%s\",\"hardware\":\"%s\",\"software\":\"KPuppy " KPUPPY_VERSION "\"}", platform_name, hardware);
    say("the TV's name: %s", body);
    job_api("/v1/device/notify", body, tag, a, b);
}

/* ---- another of its servers ---- */

static int tell_server(int device, int server)
{
    char path[60], body[60];
    snprintf(path, sizeof path, "/v1/device/%d/settings", device);
    snprintf(body, sizeof body, "{\"serverLocation\":%d}", server);
    Reply a = call(path, body);
    free(a.body);
    return a.status == 200;
}

static void find_server(Result *r)
{
    char path[64];
    int id = 0, season = 0, video = 0, was = -1, device, found = 0, moved = 0;
    sscanf(r->body ? r->body : "", "%d %d %d", &id, &season, &video);
    free(r->body);
    r->body = NULL;
    r->status = 0;
    SDL_LockMutex(one);
    SDL_LockMutex(lock);
    tried[0] = 0;
    SDL_UnlockMutex(lock);
    snprintf(path, sizeof path, "/v1/items/%d", id);
    Reply d = call("/v1/device/info", NULL);
    cJSON *o = d.body ? cJSON_Parse(d.body) : NULL;
    const cJSON *list = at(at(at(at(o, "device"), "settings"), "serverLocation"), "value");
    device = (int)num(at(o, "device"), "id");
    int n = device ? cJSON_GetArraySize(list) : 0;
    for (int k = 0; k < n; k++) if (num(cJSON_GetArrayItem(list, k), "selected")) was = k;
    if (was < 0) n = 0; /* which to go back to isn't known */
    Play *p = malloc(sizeof *p);
    /* -1: where it was, as its addresses go out of date and each time name another machine */
    for (int k = -1; p && d.status == 200 && k < n && !found && SDL_AtomicGet(&finding) == r->b; k++) {
        const cJSON *server = cJSON_GetArrayItem(list, k);
        if (k == was && k >= 0) continue;
        if (k >= 0) {
            SDL_LockMutex(lock);
            copy(tried, sizeof tried, str(server, "label"), strlen(str(server, "label")));
            SDL_UnlockMutex(lock);
            moved = 1;
            if (!tell_server(device, (int)num(server, "id"))) continue;
        }
        /* the change may take KinoPub a moment */
        for (int again = 0; again < (k < 0 ? 1 : 3) && !found && SDL_AtomicGet(&finding) == r->b; again++) {
            if (again) SDL_Delay(1500);
            Reply a = call(path, NULL);
            int status = a.status == 200 && kp_play(a.body, season, video, p) ? stream_status(p->from_where[0].url) : 0;
            say("another server: %s: status %d", k < 0 ? "the same one, asked anew" : str(server, "label"), status);
            found = status == 200;
            if (found) r->body = a.body;
            else free(a.body);
        }
    }
    if (moved && (!found || SDL_AtomicGet(&finding) != r->b))
        for (int i = 0; i < 3 && !tell_server(device, (int)num(cJSON_GetArrayItem(list, was), "id")); i++) SDL_Delay(1000);
    SDL_UnlockMutex(one);
    r->status = found ? 200 : d.status == 401 ? 401 : 0;
    free(p);
    free(d.body);
    cJSON_Delete(o);
}

const Cinema kinopub = {
    .name = "Кинопаб", .key = "",
    .init = init,
    .signed_in = signed_in,
    .sign_out = sign_out,
    .keep = keep,
    .take = take,
    .leave = leave,
    .call = call,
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
    .ask_user = ask_user,
    .ask_device = ask_device,
    .tell_time = tell_time,
    .tell_seen = tell_seen,
    .tell_season = tell_season,
    .tell_follow = tell_follow,
    .tell_vote = tell_vote,
    .tell_forget = tell_forget,
    .tell_folder = tell_folder,
    .tell_new_folder = tell_new_folder,
    .tell_no_folder = tell_no_folder,
    .tell_setting = tell_setting,
    .tell_name = tell_name,
    .find_server = find_server,
};
