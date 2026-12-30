/* What the cinemas have in common: what the app's screens show, read from the answers. */
#include "cinema.h"
#include "json.h"
#include "log.h"
#include "words.h"

#include <fcntl.h>
#include <time.h>
#include <unistd.h>

const Cinema *cinema = &kinopub;
DeviceCode kp_code;

const Cinema *other_cinema(void) { return cinema == &kinopub ? &vokino : &kinopub; }

void code_given(Result *r, const DeviceCode *c)
{
    if ((r->body = malloc(sizeof *c))) memcpy(r->body, c, sizeof *c);
}

enum { KEYS = 1 << 16 };
static struct { int id; char *key; } keys[KEYS];

/* Where that number is, or would be. */
static int key_place(int id)
{
    int i = id % KEYS;
    while (keys[i].key && keys[i].id != id) i = (i + 1) % KEYS;
    return i;
}

int kp_id(const char *key)
{
    static int n;
    unsigned h = 2166136261u;
    for (const char *c = key; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
    int id = (int)(h & 0x7ffffffe) + 1, i;
    while (keys[i = key_place(id)].key && strcmp(keys[i].key, key)) id = id % 0x7ffffffe + 1; /* two have one number: the next */
    if (!keys[i].key) {
        if (!*key || n > KEYS * 3 / 4 || !(keys[i].key = strdup(key))) return 0;
        keys[i].id = id;
        n++;
    }
    return id;
}

const char *kp_key(int id)
{
    const char *key = id > 0 ? keys[key_place(id)].key : NULL;
    return key ? key : "";
}

int keep_file(const char *path, const char *text)
{
    char tmp[620];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    int ok = fd >= 0 && text && write(fd, text, strlen(text)) == (ssize_t)strlen(text) && fsync(fd) == 0;
    if (fd >= 0) close(fd);
    return ok && !rename(tmp, path);
}

const char *named(const char *russian)
{
    static char s[200];
    snprintf(s, sizeof s, T(russian), T(cinema->name));
    return s;
}

int this_year(void)
{
    time_t t = time(NULL);
    struct tm tm;
    return localtime_r(&t, &tm) ? tm.tm_year + 1900 : 2026;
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
/* ---- titles ---- */

static void fill(Item *it, const cJSON *o)
{
    const cJSON *posters = at(o, "posters");
    const char *t = str(o, "title"), *cut = strstr(t, " / ");
    const char *id = str(o, "id"); /* (a short one is a number in quotes) */
    if (*id) it->id = strlen(id) < 10 ? atoi(id) : kp_id(id);
    else if (num(o, "id")) it->id = (int)num(o, "id");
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
            if (!num(v, "id") || !*t || (type && *str(v, "type") && strcmp(str(v, "type"), type))) continue;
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
    static const char *quality[] = { "1080p", "1080p60", "720p", "480p", "2160p" }, *fixed[] = { "hls", "hls2", "hls4", "http" }, *adaptive[] = { "hls2", "hls4", "hls", "http" };
    const char **kind = kp_adaptive ? adaptive : fixed;
    const int most = sizeof p->from_where / sizeof *p->from_where;
    const cJSON *files = at(video, "files"), *f;
    for (int q = 0; q < 5; q++)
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

/* Watched to the end, by the cinema's word or by where it was left: the credits aren't waited out. */
static int over(const Episode *e) { return e->seen || (e->seconds > 0 && e->time >= e->seconds - 30); }

/* It goes on from where the watching has got to, not from the first one without a mark: the seasons before may never have been marked. */
int kp_next(const Title *t)
{
    int last = -1, first = -1;
    for (int i = 0; i < t->n; i++) {
        if (over(&t->ep[i])) last = i;
        else if (first < 0) first = i;
    }
    for (int i = t->n - 1; i > last; i--) if (t->ep[i].time > 0) return i; /* one that's begun, past all that are watched */
    if (last >= 0 && last + 1 < t->n) return last + 1;
    return first >= 0 ? first : t->n ? 0 : -1;
}

int kp_place(const char *json, Item *it)
{
    Title t = { 0 };
    if (!kp_title(json, &t)) return 0;
    int k = kp_next(&t);
    const Episode *e = k < 0 ? NULL : &t.ep[k];
    kp_details(json, it);
    it->placed = !e ? 0 : over(e) ? -1 : 1; /* (after the last one it's the first again) */
    if (e) {
        it->season = e->season;
        it->number = e->season || t.n > 1 ? e->number : 0;
        it->time = e->time;
        it->seconds = e->seconds ? e->seconds : t.n == 1 ? it->minutes * 60 : 0;
        strcpy(it->thumb, e->thumb);
    }
    free(t.ep);
    kp_item_free(&t.it);
    return 1;
}

const char *kp_language(const char *code)
{
    static const char *const names[][2] = { { "rus", "русский" }, { "ukr", "украинский" }, { "eng", "английский" }, { "fre", "французский" }, { "fra", "французский" },
        { "ger", "немецкий" }, { "deu", "немецкий" }, { "spa", "испанский" }, { "ita", "итальянский" }, { "jpn", "японский" }, { "kor", "корейский" }, { "chi", "китайский" },
        { "zho", "китайский" }, { "pol", "польский" }, { "por", "португальский" }, { "tur", "турецкий" }, { "kaz", "казахский" }, { "swe", "шведский" }, { "dan", "датский" },
        { "nor", "норвежский" }, { "fin", "финский" }, { "dut", "нидерландский" }, { "nld", "нидерландский" }, { "cze", "чешский" }, { "heb", "иврит" }, { "ara", "арабский" }, { "hin", "хинди" },
        /* the TV's own codes */
        { "ru", "русский" }, { "uk", "украинский" }, { "en", "английский" }, { "fr", "французский" }, { "de", "немецкий" }, { "es", "испанский" }, { "it", "итальянский" }, { "ja", "японский" }, { "ko", "корейский" }, { "zh", "китайский" }, { "pl", "польский" } };
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strncmp(code, names[i][0], 3)) return T(names[i][1]);
    return code;
}

size_t kp_key_name(const char *key)
{
    size_t n = strlen(key);
    for (int bars = 0; n && bars < 2;) bars += key[--n] == '|';
    return n;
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

/* What only some cinemas have: sources, and voices that are videos of their own. */
static void ways(Play *p, const cJSON *item)
{
    const cJSON *v;
    cJSON_ArrayForEach(v, at(item, "sources")) {
        if (p->sources == sizeof p->source / sizeof *p->source || !cJSON_IsString(v)) break;
        if (!strcmp(v->valuestring, str(item, "source"))) p->source_now = p->sources;
        copy(p->source[p->sources++], sizeof *p->source, v->valuestring, strlen(v->valuestring));
    }
    cJSON_ArrayForEach(v, at(item, "voices")) {
        if (!p->apart) p->voices = 0;
        if (p->voices == sizeof p->voice / sizeof *p->voice) break;
        p->apart = 1;
        if (!strcmp(str(v, "title"), str(item, "voice"))) p->voice_now = p->voices;
        Track *t = &p->voice[p->voices++];
        *t = (Track){ 0 };
        copy(t->name, sizeof t->name, str(v, "title"), strlen(str(v, "title")));
    }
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
        ways(p, item);
        if (num(item, "imdb") > 0) snprintf(p->imdb, sizeof p->imdb, "tt%07d", (int)num(item, "imdb"));
        cJSON_Delete(o);
        p->video = e->number;
        p->season = e->season;
        p->from = over(e) ? 0 : e->time; /* (left in its last seconds, it would end at once) */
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

static const char *own_name(const Item *it) { return it->original[0] ? it->original : it->title; }

void kp_imdb_address(const Item *it, char *path, size_t cap)
{
    char name[500];
    encode(name, sizeof name, own_name(it));
    snprintf(path, cap, "/catalog/series/top/search=%s.json", name);
}

void kp_imdb(const char *json, const Item *it, char out[16])
{
    cJSON *o = json ? cJSON_Parse(json) : NULL;
    const cJSON *m;
    const char *name = own_name(it);
    int foreign = 0; /* Cinemeta has the English names */
    for (const char *c = name; *c; c++) foreign |= (unsigned char)*c >= 0x80;
    out[0] = 0;
    cJSON_ArrayForEach(m, at(o, "metas")) {
        const char *id = str(m, "id");
        if (strncmp(id, "tt", 2) || strlen(id) > 15 || id[2 + strspn(id + 2, "0123456789")] || !it->year || atoi(str(m, "releaseInfo")) != it->year) continue;
        if (!foreign && strcasecmp(str(m, "name"), name)) continue;
        strcpy(out, id);
        break;
    }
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
