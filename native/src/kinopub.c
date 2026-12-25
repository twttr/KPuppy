#include "kinopub.h"
#include "cJSON.h"
#include "log.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef KPUPPY_CLIENT_SECRET
#define KPUPPY_CLIENT_SECRET ""
#endif
#define CLIENT "client_id=xbmc&client_secret=" KPUPPY_CLIENT_SECRET

static char base[200] = "https://api.service-kp.com";
static char file[600];
static SDL_mutex *lock; /* the tokens, and renewing them once */
static char access_token[512], refresh_token[512];
static long long expires;
DeviceCode kp_code;

/* ---- small JSON helpers ---- */

static const char *str(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static double num(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? v->valuedouble : cJSON_IsString(v) ? atof(v->valuestring) : 0;
}

static const cJSON *at(const cJSON *o, const char *key) { return cJSON_GetObjectItemCaseSensitive(o, key); }

/* Copies text without cutting a UTF-8 character in half. */
static void copy(char *out, size_t cap, const char *s, size_t n)
{
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    }
    memcpy(out, s, n);
    out[n] = 0;
}

static void names(const cJSON *list, char *out, size_t cap, int most)
{
    const cJSON *v;
    out[0] = 0;
    cJSON_ArrayForEach(v, list) {
        const char *t = str(v, "title");
        size_t n = strlen(out);
        if (!most-- || n + strlen(t) + 3 > cap) break;
        if (*t) snprintf(out + n, cap - n, "%s%s", n ? ", " : "", t);
    }
}

/* ---- tokens ---- */

static void save(void)
{
    char tmp[620];
    snprintf(tmp, sizeof tmp, "%s.new", file);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "access", access_token);
    cJSON_AddStringToObject(o, "refresh", refresh_token);
    cJSON_AddNumberToObject(o, "expires", (double)expires);
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    int ok = fd >= 0 && text && write(fd, text, strlen(text)) == (ssize_t)strlen(text) && fsync(fd) == 0;
    if (fd >= 0) close(fd);
    if (!ok || rename(tmp, file)) say("sign-in could not be saved: it will be asked for again");
    free(text);
}

void kp_init(const char *data_dir)
{
    lock = SDL_CreateMutex();
    const char *other = getenv("KPUPPY_API"); /* (a stand-in, on a computer) */
    if (other) snprintf(base, sizeof base, "%s", other);
    snprintf(file, sizeof file, "%s/tokens.json", data_dir);
    int fd = open(file, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    char text[2048];
    ssize_t n = read(fd, text, sizeof text - 1);
    close(fd);
    text[n > 0 ? n : 0] = 0;
    cJSON *o = cJSON_Parse(text);
    snprintf(access_token, sizeof access_token, "%s", str(o, "access"));
    snprintf(refresh_token, sizeof refresh_token, "%s", str(o, "refresh"));
    expires = (long long)num(o, "expires");
    cJSON_Delete(o);
}

int kp_signed_in(void)
{
    SDL_LockMutex(lock);
    int in = refresh_token[0] != 0;
    SDL_UnlockMutex(lock);
    return in;
}

void kp_sign_out(void)
{
    SDL_LockMutex(lock);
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

static void encode(char *out, size_t cap, const char *s)
{
    size_t n = 0;
    for (; *s && n + 4 < cap; s++) {
        if (isalnum((unsigned char)*s) || strchr("-_.~", *s)) out[n++] = *s;
        else n += (size_t)snprintf(out + n, cap - n, "%%%02X", (unsigned char)*s);
    }
    out[n] = 0;
}

/* Under lock. 1: there's a good token; 0: no answer (the sign-in stays); -1: it's no longer valid. */
static int renew(void)
{
    char url[260], coded[1600], body[2000];
    encode(coded, sizeof coded, refresh_token);
    snprintf(url, sizeof url, "%s/oauth2/token", base);
    snprintf(body, sizeof body, "grant_type=refresh_token&" CLIENT "&refresh_token=%s", coded);
    Reply a = http(url, body, NULL);
    int ok = a.status == 200 && take_tokens(a.body);
    say("sign-in renewed: status %d", a.status);
    int refused = a.status == 400 || a.status == 401;
    free(a.body);
    return ok ? 1 : refused ? -1 : 0;
}

Reply kp_get(const char *path)
{
    Reply a = { 0 };
    char url[1024], token[512];
    snprintf(url, sizeof url, "%s%s", base, path);
    for (int again = 0; again < 2; again++) {
        SDL_LockMutex(lock);
        /* 401 with the token another worker has renewed meanwhile: only try again */
        int stale = time(NULL) >= expires || (again && !strcmp(token, access_token));
        int state = !refresh_token[0] ? -1 : stale ? renew() : 1;
        snprintf(token, sizeof token, "%s", access_token);
        SDL_UnlockMutex(lock);
        if (state <= 0) {
            a.status = state < 0 ? 401 : 0;
            return a;
        }
        free(a.body);
        a = http(url, NULL, token);
        if (a.status != 401) break;
    }
    int n = (int)strcspn(path, "?");
    say("api %.*s: %d, %zu bytes", n, path, a.status, a.len);
    return a;
}

void kp_ask_code(Result *r)
{
    char url[260];
    snprintf(url, sizeof url, "%s/oauth2/device", base);
    Reply a = http(url, "grant_type=device_code&" CLIENT, NULL);
    cJSON *o = a.body ? cJSON_Parse(a.body) : NULL;
    snprintf(kp_code.code, sizeof kp_code.code, "%s", str(o, "code"));
    snprintf(kp_code.user_code, sizeof kp_code.user_code, "%s", str(o, "user_code"));
    snprintf(kp_code.address, sizeof kp_code.address, "%s", str(o, "verification_uri"));
    kp_code.interval = (int)num(o, "interval");
    if (kp_code.interval < 3) kp_code.interval = 5;
    r->status = kp_code.user_code[0] ? 200 : a.status == 200 ? 500 : a.status;
    say("sign-in code: status %d", a.status);
    cJSON_Delete(o);
    free(a.body);
}

void kp_poll_code(Result *r)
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
        say("sign-in: %s", r->status == 200 ? "done" : "the code no longer works");
    }
    cJSON_Delete(o);
    free(a.body);
}

/* ---- titles ---- */

static void fill(Item *it, const cJSON *o)
{
    const cJSON *posters = at(o, "posters");
    const char *t = str(o, "title"), *cut = strstr(t, " / ");
    if (num(o, "id")) it->id = (int)num(o, "id");
    if (*t) {
        copy(it->title, sizeof it->title, t, cut ? (size_t)(cut - t) : strlen(t));
        copy(it->original, sizeof it->original, cut ? cut + 3 : "", cut ? strlen(cut + 3) : 0);
    }
    if (num(o, "year")) it->year = (int)num(o, "year");
    if (num(o, "kinopoisk_rating")) it->kinopoisk = (float)num(o, "kinopoisk_rating");
    if (num(o, "imdb_rating")) it->imdb = (float)num(o, "imdb_rating");
    double d = num(at(o, "duration"), "average");
    if (d) it->minutes = (int)(d > 300 ? d / 60 : d); /* seconds, but for some titles minutes */
    const char *type = str(o, "type");
    if (*type) it->serial = !strcmp(type, "serial") || !strcmp(type, "docuserial") || !strcmp(type, "tvshow");
    if (at(o, "genres")) names(at(o, "genres"), it->genres, sizeof it->genres, 3);
    if (at(o, "countries")) names(at(o, "countries"), it->countries, sizeof it->countries, 2);
    if (*str(o, "plot")) {
        free(it->plot);
        it->plot = strdup(str(o, "plot"));
        for (char *p = it->plot; p && *p; p++) if (*p == '\n' || *p == '\r' || *p == '\t') *p = ' ';
    }
    struct { const char *key; char *to; } pic[] = { { "medium", it->poster }, { "big", it->big }, { "wide", it->wide } };
    for (int i = 0; i < 3; i++) {
        const char *u = str(posters, pic[i].key);
        if (*u && strlen(u) < sizeof it->poster) strcpy(pic[i].to, u);
    }
}

Item *kp_items(const char *json, int *n)
{
    *n = 0;
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *list = at(o, "items"), *v;
    int count = cJSON_GetArraySize(list);
    Item *items = count ? calloc((size_t)count, sizeof *items) : NULL;
    if (items) {
        cJSON_ArrayForEach(v, list) {
            fill(&items[*n], v);
            if (items[*n].id) (*n)++;
            else kp_item_free(&items[*n]);
        }
    }
    cJSON_Delete(o);
    return items;
}

int kp_details(const char *json, Item *it)
{
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *item = at(o, "item");
    int ok = cJSON_IsObject(item);
    if (ok) {
        fill(it, item);
        it->detailed = 1;
    }
    cJSON_Delete(o);
    return ok;
}

void kp_item_free(Item *it)
{
    free(it->plot);
    memset(it, 0, sizeof *it);
}

/* hls2 before the web app's hls4: that has a playlist for each voice and subtitle, takes the TV 7 s to start instead of 3,
 * and one of them missing on KinoPub's side ends the whole film. It'll be needed once voices can be chosen.
 * 1080p at most first, as the prototype is to show that films play at all, then the best there is. */
static void addresses(Play *p, const cJSON *video)
{
    static const char *quality[] = { "1080p", "720p", "480p", "2160p" }, *kind[] = { "hls2", "hls4", "hls", "http" };
    const int most = sizeof p->from_where / sizeof *p->from_where;
    const cJSON *files = at(video, "files"), *f;
    for (int q = 0; q < 4; q++)
        cJSON_ArrayForEach(f, files) {
            if (strcmp(str(f, "quality"), quality[q])) continue;
            for (int k = 0; k < 4; k++) {
                const char *url = str(at(f, "url"), kind[k]);
                if (!*url || strlen(url) >= sizeof p->from_where->url || p->n == most) continue;
                snprintf(p->from_where[p->n].kind, sizeof p->from_where->kind, "%s %s", quality[q], kind[k]);
                strcpy(p->from_where[p->n++].url, url);
            }
        }
}

static int take_video(Play *p, const cJSON *v, int season)
{
    const cJSON *watching = at(v, "watching");
    addresses(p, v);
    if (!p->n) return 0;
    p->video = (int)num(v, "number");
    if (!p->video) p->video = 1;
    p->season = season;
    /* status 1: watched to the end, so from the start again */
    p->from = num(watching, "status") == 1 ? 0 : (int)num(watching, "time");
    if (season) {
        const char *t = str(v, "title");
        snprintf(p->label, sizeof p->label, "Сезон %d, серия %d%s%.120s", season, p->video, *t ? ": " : "", t);
    }
    return 1;
}

int kp_play(const char *json, Play *p)
{
    memset(p, 0, sizeof *p);
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *item = at(o, "item"), *s, *e, *first = NULL, *next = NULL;
    int first_season = 0, next_season = 0;
    cJSON_ArrayForEach(s, at(item, "seasons")) {
        cJSON_ArrayForEach(e, at(s, "episodes")) {
            int number = (int)num(s, "number");
            if (!first) first = e, first_season = number;
            if (!next && num(at(e, "watching"), "status") != 1) next = e, next_season = number;
        }
    }
    int ok;
    if (next) ok = take_video(p, next, next_season);
    else if (first) ok = take_video(p, first, first_season);
    else ok = take_video(p, cJSON_GetArrayItem(at(item, "videos"), 0), 0);
    cJSON_Delete(o);
    return ok;
}
