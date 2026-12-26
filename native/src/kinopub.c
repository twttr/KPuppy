#include "kinopub.h"
#include "cJSON.h"
#include "log.h"
#include "words.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdarg.h>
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
static SDL_mutex *one;  /* search for a server at a time */
static char access_token[512], refresh_token[512], leaving[512]; /* leaving: of the sign-in just given up */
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

static int truth(const cJSON *v) { return cJSON_IsTrue(v) || (cJSON_IsNumber(v) && v->valuedouble); }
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

/* shortcut: a token out of date by then (it's good for a day) leaves the TV in the account's list, as an unanswered call does. */
void kp_unlink(Result *r)
{
    char url[300];
    snprintf(url, sizeof url, "%s/v1/device/unlink", base);
    Reply a = http(url, "", leaving);
    say("the TV out of the account's list: status %d", a.status);
    r->status = a.status;
    free(a.body);
}

void kp_sign_out(void)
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

/* For an address. */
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

Reply kp_call(const char *path, const char *post)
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
        a = http(url, post, token);
        if (a.status != 401) break;
    }
    int n = (int)strcspn(path, "?");
    say("api %.*s: %d, %zu bytes", n, path, a.status, a.len);
    if (a.status >= 400 && a.body) say("api says: %.120s", a.body);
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
    if (num(o, "new")) it->fresh = (int)num(o, "new");
    if (num(o, "year")) it->year = (int)num(o, "year");
    if (num(o, "kinopoisk_rating")) it->kinopoisk = (float)num(o, "kinopoisk_rating");
    if (num(o, "imdb_rating")) it->imdb = (float)num(o, "imdb_rating");
    if (at(o, "rating_votes")) { /* rating is the likes less the dislikes, and has a new vote before rating_votes does */
        int votes = (int)num(o, "rating_votes"), rating = (int)num(o, "rating");
        it->likes = (votes + rating + 1) / 2;
        it->dislikes = (votes - rating + 1) / 2;
    }
    double d = num(at(o, "duration"), "average");
    if (d) it->minutes = (int)(d > 300 ? d / 60 : d); /* seconds, but for some titles minutes */
    const char *type = str(o, "type");
    if (*type) it->serial = !strcmp(type, "serial") || !strcmp(type, "docuserial") || !strcmp(type, "tvshow");
    if (at(o, "genres")) names(at(o, "genres"), it->genres, sizeof it->genres, 3);
    if (at(o, "countries")) names(at(o, "countries"), it->countries, sizeof it->countries, 3);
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
    const cJSON *list = at(o, "history") ? at(o, "history") : at(o, "items"), *v;
    int count = cJSON_GetArraySize(list);
    Item *items = count ? calloc((size_t)count, sizeof *items) : NULL;
    if (items) {
        cJSON_ArrayForEach(v, list) {
            const cJSON *inside = at(v, "item"); /* the history's entries */
            int before = *n;
            fill(&items[*n], inside ? inside : v);
            for (int i = 0; inside && i < *n; i++) if (items[i].id == items[*n].id) before = i;
            if (items[*n].id && before == *n) (*n)++;
            else kp_item_free(&items[*n]);
        }
    }
    cJSON_Delete(o);
    return items;
}

int kp_more(const char *json)
{
    /* only that part is read again: a collection's answer can be a megabyte. In a text the quotes would be escaped */
    const char *p = json ? strstr(json, "\"pagination\"") : NULL;
    cJSON *o = p && (p = strchr(p, '{')) ? cJSON_Parse(p) : NULL;
    int more = num(o, "current") < num(o, "total");
    cJSON_Delete(o);
    return more;
}

Item *kp_channels(const char *json, int *n)
{
    *n = 0;
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *list = at(o, "channels") ? at(o, "channels") : at(o, "items"), *v;
    int count = cJSON_GetArraySize(list);
    Item *items = count ? calloc((size_t)count, sizeof *items) : NULL;
    if (items) {
        cJSON_ArrayForEach(v, list) {
            const char *name = *str(v, "title") ? str(v, "title") : str(v, "name"), *url = *str(v, "stream") ? str(v, "stream") : str(v, "url");
            const cJSON *logos = at(v, "logos");
            const char *logo = *str(logos, "m") ? str(logos, "m") : *str(logos, "s") ? str(logos, "s") : str(v, "logo");
            Item *it = &items[*n];
            if (!*name || !*url || !(it->plot = strdup(url))) continue;
            it->id = -1 - (int)num(v, "id");
            copy(it->title, sizeof it->title, name, strlen(name));
            if (strlen(logo) < sizeof it->poster) strcpy(it->poster, logo);
            (*n)++;
        }
    }
    cJSON_Delete(o);
    return items;
}

Option *kp_options(const char *json, const char *type, int *n)
{
    if (type) type = !strcmp(type, "concert") ? "music" : !strncmp(type, "docu", 4) ? "docu" : !strcmp(type, "tvshow") ? "tvshow" : "movie";
    *n = 0;
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *list = at(o, "items"), *v;
    int count = cJSON_GetArraySize(list);
    Option *all = count ? calloc((size_t)count, sizeof *all) : NULL;
    if (all) {
        cJSON_ArrayForEach(v, list) {
            const char *t = str(v, "title");
            if (!num(v, "id") || !*t || (type && strcmp(str(v, "type"), type))) continue;
            all[*n].id = (int)num(v, "id");
            snprintf(all[(*n)++].title, sizeof all->title, "%s", t);
        }
    }
    cJSON_Delete(o);
    return all;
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

int kp_vote(const char *json, Item *it)
{
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    int counted = truth(at(o, "voted"));
    if (at(o, "positive") && at(o, "negative")) {
        it->likes = (int)num(o, "positive");
        it->dislikes = (int)num(o, "negative");
    }
    cJSON_Delete(o);
    return counted;
}

void kp_item_free(Item *it)
{
    free(it->plot);
    memset(it, 0, sizeof *it);
}

/* hls first: it's of one quality. The others are adaptive, and the TV begins them at their worst for some ten seconds.
 * hls4 also has a playlist for each voice and subtitle, and one of them missing on KinoPub's side
 * ends the whole film.
 * 1080p at most first, so that the best isn't taken unasked. */
int kp_adaptive;

static void addresses(Play *p, const cJSON *video)
{
    static const char *quality[] = { "1080p", "720p", "480p", "2160p" }, *fixed[] = { "hls", "hls2", "hls4", "http" }, *adaptive[] = { "hls2", "hls4", "hls", "http" };
    const char **kind = kp_adaptive ? adaptive : fixed;
    const int most = sizeof p->from_where / sizeof *p->from_where;
    const cJSON *files = at(video, "files"), *f;
    for (int q = 0; q < 4; q++)
        cJSON_ArrayForEach(f, files) {
            if (strcmp(str(f, "quality"), quality[q])) continue;
            for (int k = 0; k < 4; k++) {
                const char *url = str(at(f, "url"), kind[k]);
                if (!*url || strlen(url) >= sizeof p->from_where->url || p->n == most) continue;
                snprintf(p->from_where[p->n].kind, sizeof p->from_where->kind, "%s %s", quality[q], kind[k]);
                snprintf(p->from_where[p->n].codec, sizeof p->from_where->codec, "%s", str(f, "codec"));
                strcpy(p->from_where[p->n++].url, url);
            }
        }
}

static int add_episode(Title *t, const cJSON *v, int season)
{
    Episode *more = realloc(t->ep, (size_t)(t->n + 1) * sizeof *more);
    if (!more) return 0;
    t->ep = more;
    Episode *e = &t->ep[t->n++];
    const cJSON *w = at(v, "watching");
    const char *title = str(v, "title"), *thumb = str(v, "thumbnail");
    *e = (Episode){ .number = (int)num(v, "number"), .season = season, .seconds = (int)num(v, "duration"), .time = (int)num(w, "time") };
    if (!e->number) e->number = 1;
    e->seen = num(w, "status") == 1 || num(v, "watched") == 1;
    if (e->seen) e->time = 0; /* from the start again */
    copy(e->title, sizeof e->title, title, strlen(title));
    if (strlen(thumb) < sizeof e->thumb) strcpy(e->thumb, thumb);
    return 1;
}

int kp_title(const char *json, Title *t)
{
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *item = at(o, "item"), *s, *e;
    int ok = cJSON_IsObject(item);
    if (ok) {
        const char *director = str(item, "director"), *cast = str(item, "cast"), *trailer = str(at(item, "trailer"), "url");
        fill(&t->it, item);
        t->it.detailed = 1;
        copy(t->director, sizeof t->director, director, strlen(director));
        copy(t->cast, sizeof t->cast, cast, strlen(cast));
        /* (some are only a page of YouTube's) */
        int plays = !strncmp(trailer, "http", 4) && !strstr(trailer, "youtu") && strlen(trailer) < sizeof t->trailer;
        strcpy(t->trailer, plays ? trailer : "");
        free(t->ep);
        t->ep = NULL;
        t->n = 0;
        cJSON_ArrayForEach(s, at(item, "seasons")) cJSON_ArrayForEach(e, at(s, "episodes")) add_episode(t, e, (int)num(s, "number"));
        if (!t->n) cJSON_ArrayForEach(e, at(item, "videos")) add_episode(t, e, 0);
    }
    cJSON_Delete(o);
    return ok;
}

int kp_next(const Title *t)
{
    for (int i = 0; i < t->n; i++) if (!t->ep[i].seen) return i;
    return t->n ? 0 : -1;
}

const char *kp_language(const char *code)
{
    static const char *const names[][2] = { { "rus", "русский" }, { "ukr", "украинский" }, { "eng", "английский" }, { "fre", "французский" }, { "fra", "французский" },
        { "ger", "немецкий" }, { "deu", "немецкий" }, { "spa", "испанский" }, { "ita", "итальянский" }, { "jpn", "японский" }, { "kor", "корейский" }, { "chi", "китайский" },
        { "zho", "китайский" }, { "pol", "польский" }, { "por", "португальский" }, { "tur", "турецкий" }, { "kaz", "казахский" }, { "swe", "шведский" }, { "dan", "датский" },
        { "nor", "норвежский" }, { "fin", "финский" }, { "dut", "нидерландский" }, { "nld", "нидерландский" }, { "cze", "чешский" }, { "heb", "иврит" }, { "ara", "арабский" }, { "hin", "хинди" } };
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strncmp(code, names[i][0], 3)) return T(names[i][1]);
    return code;
}

int kp_same_language(const char *a, const char *b) { return *a && *b && !strcmp(kp_language(a), kp_language(b)); }

static void append(char *out, size_t cap, const char *s)
{
    size_t n = strlen(out);
    if (*s) snprintf(out + n, cap - n, "%s%s", n ? ", " : "", s);
}

static void tracks(Play *p, const cJSON *video)
{
    const cJSON *t;
    cJSON_ArrayForEach(t, at(video, "audios")) {
        if (p->voices == sizeof p->voice / sizeof *p->voice) break;
        Track *v = &p->voice[p->voices++]; /* (none left out: the streams count them all) */
        const char *type = str(at(t, "type"), "title"), *author = str(at(t, "author"), "title"), *lang = kp_language(str(t, "lang"));
        const char *name = *author ? author : *type ? type : *lang ? lang : T("Без названия");
        int channels = (int)num(t, "channels");
        snprintf(v->lang, sizeof v->lang, "%s", str(t, "lang"));
        copy(v->name, sizeof v->name, name, strlen(name));
        if (name != type) append(v->more, sizeof v->more, type);
        if (name != lang) append(v->more, sizeof v->more, lang);
        if (channels > 2) append(v->more, sizeof v->more, channels == 8 ? "7.1" : channels == 6 ? "5.1" : T("многоканальный"));
    }
    cJSON_ArrayForEach(t, at(video, "subtitles")) {
        if (p->subs == sizeof p->sub / sizeof *p->sub) break;
        Track *s = &p->sub[p->subs];
        const char *url = str(t, "url"), *lang = kp_language(str(t, "lang"));
        if (!*url || strlen(url) >= sizeof s->url) continue;
        strcpy(s->url, url);
        snprintf(s->lang, sizeof s->lang, "%s", str(t, "lang"));
        if (!*lang) lang = T("без названия");
        copy(s->name, sizeof s->name, lang, strlen(lang));
        s->forced = truth(at(t, "forced"));
        if (s->forced) strcpy(s->more, T("только надписи"));
        s->shift = (int)(num(t, "shift") * 1000);
        /* two of one language are told apart by their number */
        int same = 1;
        for (int i = 0; i < p->subs; i++) same += !strcmp(p->sub[i].name, s->name) && !strncmp(p->sub[i].more, s->more, strlen(s->more));
        char number[20];
        snprintf(number, sizeof number, "%d", same);
        if (same > 1) append(s->more, sizeof s->more, number);
        p->subs++;
    }
}

int kp_voice_address(const char *url, int k, char *out, size_t cap)
{
    const char *v = strstr(url, "master-v1a"), *digits = v ? v + strlen("master-v1a") : NULL;
    size_t n = digits ? strspn(digits, "0123456789") : 0;
    if (!n) snprintf(out, cap, "%s", url);
    else snprintf(out, cap, "%.*s%d%s", (int)(digits - url), url, k + 1, digits + n);
    return n > 0;
}

int kp_play(const char *json, int season, int video, Play *p)
{
    memset(p, 0, sizeof *p);
    Title t = { 0 };
    kp_title(json, &t);
    int k = kp_next(&t);
    if (video)
        for (k = t.n - 1; k >= 0 && (t.ep[k].season != season || t.ep[k].number != video);) k--;
    if (k >= 0) {
        const Episode *e = &t.ep[k];
        cJSON *o = cJSON_Parse(json);
        const cJSON *item = at(o, "item"), *s, *v = NULL;
        int left = k; /* the k-th, counted as kp_title() does */
        cJSON_ArrayForEach(s, at(item, "seasons")) {
            int here = cJSON_GetArraySize(at(s, "episodes"));
            if (left < here) {
                v = cJSON_GetArrayItem(at(s, "episodes"), left);
                break;
            }
            left -= here;
        }
        if (!v) v = cJSON_GetArrayItem(at(item, "videos"), k);
        addresses(p, v);
        tracks(p, v);
        if (num(item, "imdb") > 0) snprintf(p->imdb, sizeof p->imdb, "tt%07d", (int)num(item, "imdb"));
        cJSON_Delete(o);
        p->video = e->number;
        p->season = e->season;
        p->from = e->time;
        if (k + 1 < t.n) {
            p->next_video = e[1].number;
            p->next_season = e[1].season;
        }
        if (k) {
            p->before_video = e[-1].number;
            p->before_season = e[-1].season;
        }
        if (e->season) snprintf(p->label, sizeof p->label, T("Сезон %d, серия %d%s%.120s"), e->season, e->number, *e->title ? ": " : "", e->title);
        else if (t.n > 1) snprintf(p->label, sizeof p->label, "%.180s", e->title);
    }
    kp_item_free(&t.it);
    free(t.ep);
    return p->n > 0;
}

void kp_skips(const char *json, Skip skip[SKIPS])
{
    static const char *const names[SKIPS] = { "recap", "intro", "outro" };
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    for (int i = 0; i < SKIPS; i++) {
        const cJSON *part = at(o, names[i]);
        double from = num(part, "start_ms"), to = num(part, "end_ms");
        skip[i] = (Skip){ 0 };
        if (from >= 0 && to > from + 3000 && to < 1e8) skip[i] = (Skip){ (int)from, (int)to };
    }
    cJSON_Delete(o);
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

int this_year(void)
{
    time_t t = time(NULL);
    struct tm tm;
    return localtime_r(&t, &tm) ? tm.tm_year + 1900 : 2026;
}

const char *kp_list_address(const List *l, int page)
{
    static const char *const order[] = { [KP_NEW] = "created-", [KP_VIEWED] = "views-", [KP_LIKED] = "rating-", [KP_BY_KINOPOISK] = "kinopoisk_rating-",
                                         [KP_BY_IMDB] = "imdb_rating-", [KP_BY_YEAR] = "year-", [KP_LATELY] = "views-" };
    static const char *const other[] = { [KP_HOT] = "items/hot", [KP_POPULAR] = "items/popular", [KP_GENRES] = "genres", [KP_COUNTRIES] = "countries",
                                         [KP_COLLECTIONS] = "collections", [KP_COLLECTION] = "collections/view", [KP_CHANNELS] = "tv", [KP_BEGUN] = "watching/movies?subscribed=1",
                                         [KP_FOLLOWED] = "watching/serials?subscribed=1", [KP_HISTORY] = "history", [KP_FOLDERS] = "bookmarks", [KP_FOLDER] = "bookmarks" };
    static char path[400];
    int n, from = l->from, to = l->to;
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

const char *kp_about_address(int id)
{
    static char path[64];
    snprintf(path, sizeof path, "/v1/items/%d?nolinks=1", id);
    return path;
}

void kp_ask_list(const List *l, int page, int tag, int a, int b) { job_api(kp_list_address(l, page), NULL, tag, a, b); }
void kp_ask_about(int id, int tag, int a, int b) { job_api(kp_about_address(id), NULL, tag, a, b); }
void kp_ask_user(int tag, int a, int b) { job_api("/v1/user", NULL, tag, a, b); }
void kp_ask_device(int tag, int a, int b) { job_api("/v1/device/info", NULL, tag, a, b); }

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

void kp_ask_similar(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/items/similar?id=%d", id); }
void kp_ask_files(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/items/%d", id); }
void kp_ask_folders_of(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/bookmarks/get-item-folders?item=%d", id); }
void kp_tell_follow(int id, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/watching/togglewatchlist?id=%d", id); }
void kp_tell_vote(int id, int good, int tag, int a, int b) { ask(tag, a, b, NULL, "/v1/items/vote?id=%d&like=%d", id, good); }
void kp_tell_forget(int id, int tag, int a, int b) { ask(tag, a, b, "", "/v1/history/clear-for-item?id=%d", id); } /* in a body it's a 400 */

void kp_ask_search(const char *words, int where, int many, int page, int tag, int a, int b)
{
    /* it looks in titles alone, unless it's told where */
    static const char *const places[PLACES] = { "", "&field=director", "&field=cast" };
    char path[900], coded[800];
    encode(coded, sizeof coded, words);
    snprintf(path, sizeof path, "/v1/items/search?perpage=%d&page=%d%s&q=%s", many, page, places[where], coded);
    job_api(path, NULL, tag, a, b);
}

void kp_ask_person(const char *name, int directs, int tag, int a, int b)
{
    char path[500], coded[370];
    encode(coded, sizeof coded, name);
    snprintf(path, sizeof path, "/v1/items?%s=%s&sort=views-&perpage=50", directs ? "director" : "actor", coded);
    job_api(path, NULL, tag, a, b);
}

/* A film has no season: 0. */
void kp_tell_time(int id, int season, int video, int seconds, int tag, int a, int b)
{
    if (season) ask(tag, a, b, NULL, "/v1/watching/marktime?id=%d&time=%d&video=%d&season=%d", id, seconds, video, season);
    else ask(tag, a, b, NULL, "/v1/watching/marktime?id=%d&time=%d&video=%d", id, seconds, video);
}

void kp_tell_seen(int id, int season, int video, int tag, int a, int b)
{
    if (!video) ask(tag, a, b, NULL, "/v1/watching/toggle?id=%d&season=%d", id, season);
    else if (season) ask(tag, a, b, NULL, "/v1/watching/toggle?id=%d&video=%d&season=%d", id, video, season);
    else ask(tag, a, b, NULL, "/v1/watching/toggle?id=%d&video=%d", id, video);
}

void kp_tell_folder(int folder, int id, int in, int tag, int a, int b)
{
    char body[80];
    snprintf(body, sizeof body, "{\"item\":%d,\"folder\":%d}", id, folder);
    job_api(in ? "/v1/bookmarks/add" : "/v1/bookmarks/remove-item", body, tag, a, b);
}

void kp_tell_new_folder(const char *name, int tag, int a, int b)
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

void kp_tell_no_folder(int folder, int tag, int a, int b)
{
    char body[40];
    snprintf(body, sizeof body, "{\"folder\":%d}", folder);
    job_api("/v1/bookmarks/remove-folder", body, tag, a, b);
}

void kp_tell_setting(int device, const char *key, int value, int tag, int a, int b)
{
    char body[80];
    snprintf(body, sizeof body, "{\"%s\":%d}", key, value);
    ask(tag, a, b, body, "/v1/device/%d/settings", device);
}

void kp_tell_name(const char *hardware, int tag, int a, int b)
{
    char body[200];
    snprintf(body, sizeof body, "{\"title\":\"LG webOS TV\",\"hardware\":\"%s\",\"software\":\"KPuppy " KPUPPY_VERSION "\"}", hardware);
    say("the TV's name: %s", body);
    job_api("/v1/device/notify", body, tag, a, b);
}

/* ---- another of its servers ---- */

static int tell_server(int device, int server)
{
    char path[60], body[60];
    snprintf(path, sizeof path, "/v1/device/%d/settings", device);
    snprintf(body, sizeof body, "{\"serverLocation\":%d}", server);
    Reply a = kp_call(path, body);
    free(a.body);
    return a.status == 200;
}

void kp_find_server(Result *r)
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
    Reply d = kp_call("/v1/device/info", NULL);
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
            Reply a = kp_call(path, NULL);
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

Folder *kp_folders(const char *json, const char *key, int *n)
{
    *n = 0;
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *list = at(o, key), *v;
    int count = cJSON_GetArraySize(list);
    Folder *f = count ? calloc((size_t)count, sizeof *f) : NULL;
    if (f) cJSON_ArrayForEach(v, list) {
        const char *t = str(v, "title");
        if (!num(v, "id")) continue;
        f[*n].id = (int)num(v, "id");
        f[*n].count = (int)num(v, "count");
        copy(f[*n].title, sizeof f->title, t, strlen(t));
        ++*n;
    }
    cJSON_Delete(o);
    return f;
}
