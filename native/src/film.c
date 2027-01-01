/* See film.h. */
#include "film.h"
#include "ahead.h"
#include "downloads.h"
#include "mkv.h"
#include "cJSON.h"
#include "log.h"
#include "platform.h"
#include "settings.h"
#include "title.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIZE, PLACE, BACK, DELAY, STYLES };
enum { TRY_FOR = 20000 }; /* ms: no other address is tried after that */
enum { SLOW = 20000, SMOOTH = 300000 }; /* ms: standing still for that long in all, with less than SMOOTH of playing between, it's too much for the network */
enum { STEADY = 30000 }; /* ms: playing for that long, it's well; standing still for that long, it broke off */
enum { OFFER_FOR = 12000 }; /* ms: that long the intro may be passed over with OK, which is a pause otherwise */
enum { PIECE = 12000 }; /* ms: a seek lands at the beginning of a piece of the stream, up to that much early. So nearer to its end an intro isn't passed over: it could go back */
enum { NEXT_AFTER = 8000 }; /* ms between the end of an episode and the next */
static const char *const qualities[] = { "2160p", "1080p", "1080p60", "720p", "480p" };
enum { QUALITIES = sizeof qualities / sizeof *qualities };


Film F = { .subs = -1, .offer = -1, .other = -1 };

/* ---- what's chosen ---- */

static cJSON *choices(void)
{
    char *text = NULL;
    size_t n = 0;
    FILE *f = fopen(F.file, "r");
    if (f) {
        if ((text = calloc(1, 200001))) n = fread(text, 1, 200000, f);
        fclose(f);
    }
    cJSON *o = n ? cJSON_Parse(text) : NULL;
    free(text);
    if (cJSON_IsObject(o)) return o;
    cJSON_Delete(o);
    return cJSON_CreateObject();
}

void film_key(const Track *t, char *out, size_t cap) { snprintf(out, cap, "%s|%s|%s", t->name, t->more, t->lang); }

static Choice recall(int title)
{
    char id[24];
    Choice its = { 0 };
    snprintf(id, sizeof id, "%s%d", cinema->key, title);
    cJSON *o = choices();
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(o, id), *v;
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "voice"))) snprintf(its.voice, sizeof its.voice, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "subs"))) snprintf(its.subs, sizeof its.subs, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "quality"))) snprintf(its.quality, sizeof its.quality, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "source"))) snprintf(its.source, sizeof its.source, "%s", v->valuestring);
    if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(c, "delay")) && fabs(v->valuedouble) <= 60000) its.delay = (int)v->valuedouble;
    cJSON_Delete(o);
    return its;
}

static void remember(void)
{
    char id[24];
    if (!F.id) return;
    snprintf(id, sizeof id, "%s%d", cinema->key, F.id);
    cJSON *o = choices(), *c = cJSON_CreateObject();
    cJSON_AddStringToObject(c, "voice", F.c.voice);
    cJSON_AddStringToObject(c, "subs", F.c.subs);
    cJSON_AddStringToObject(c, "quality", F.c.quality);
    if (F.c.source[0]) cJSON_AddStringToObject(c, "source", F.c.source);
    cJSON_AddNumberToObject(c, "delay", F.c.delay);
    cJSON_DeleteItemFromObjectCaseSensitive(o, id);
    cJSON_AddItemToObject(o, id, c);
    while (cJSON_GetArraySize(o) > 200) cJSON_DeleteItemFromArray(o, 0); /* the oldest */
    char *text = cJSON_PrintUnformatted(o);
    keep_file(F.file, text);
    free(text);
    cJSON_Delete(o);
}

/* The track that was chosen, else one of its name, else of its language, else other. */
static int chosen(const Track *t, int n, const char *key, int other)
{
    int by_name = -1, by_lang = -1;
    const char *lang = strrchr(key, '|');
    size_t name = kp_key_name(key);
    for (int i = n - 1; i >= 0 && *key; i--) {
        char k[250];
        film_key(&t[i], k, sizeof k);
        if (!strcmp(k, key)) return i;
        if (strlen(t[i].name) == name && !strncmp(t[i].name, key, name)) by_name = i;
        if (lang && lang[1] && !strcmp(t[i].lang, lang + 1)) by_lang = i;
    }
    return by_name >= 0 ? by_name : by_lang >= 0 ? by_lang : other;
}

/* The first in that language, whole subtitles before those that are only signs. */
static int in_language(const Track *t, int n, const char *lang, int other)
{
    int signs = other;
    for (int i = n - 1; i >= 0; i--) if (kp_same_language(t[i].lang, lang)) signs = i;
    for (int i = 0; i < n; i++) if (kp_same_language(t[i].lang, lang) && !t[i].forced) return i;
    return signs;
}

int film_voice(int id, const char *key, const Play *p)
{
    Choice c = { 0 };
    if (!key) c = recall(id), key = c.voice;
    return chosen(p->voice, p->voices, key, in_language(p->voice, p->voices, settings.voice, 0));
}

static int is_quality(int address, const char *q) { return !strncmp(F.p.from_where[address].kind, q, strlen(q)) && F.p.from_where[address].kind[strlen(q)] == ' '; }

/* The first address of that quality; -1: there's none. */
static int of_quality(const char *q)
{
    for (int i = 0; *q && i < F.p.n; i++) if (is_quality(i, q)) return i;
    return -1;
}

/* ---- the stream ---- */

static struct Told { const Cinema *from; int id, season, video, s, length; } told; /* the last mark sent */

/* 0: there was nothing new to tell. whole: it's told as watched to the end (left in the credits for the next one). */
static int mark_it(int whole)
{
    VideoInfo v = video_info();
    int s = v.position / 1000;
    if (!F.id || !cinema->tell_time || s < 5 || abs(s - F.mark_at) < 3) return 0;
    F.mark_at = s;
    if (whole) s = v.duration / 1000;
    say("mark: %d s of video %d, season %d", s, F.p.video, F.p.season);
    told = (struct Told){ cinema, F.id, F.p.season, F.p.video, s, v.duration / 1000 };
    downloads_place(F.id, F.p.season, F.p.video, s, v.duration / 1000);
    cinema->tell_time(F.id, F.p.season, F.p.video, s, v.duration / 1000, TAG_MARK, 0, 0);
    F.marks++;
    return 1;
}

static int mark(void) { return mark_it(0); }

/* A mark that got no answer is sent once more: it may be the last of a film that's been left. */
static void mark_again(const Result *r)
{
    if (r->a || (r->status && r->status < 500) || told.from != cinema || !told.from->tell_time) return;
    say("mark: once more");
    told.from->tell_time(told.id, told.season, told.video, told.s, told.length, TAG_MARK, 1, 0);
    F.marks++;
}

static void play_address(int i)
{
    char url[2100];
    if (F.inside) F.inside = F.p.voices = F.voice = 0; /* another file may have others */
    int by_address = kp_voice_address(F.p.from_where[i].url, F.p.apart ? 0 : F.voice, url, sizeof url) || F.p.apart;
    F.address = i;
    free(F.names);
    F.names = NULL;
    F.names_serial++;
    if (strstr(F.p.from_where[i].url, ".mkv")) job_call(mkv_look, F.p.from_where[i].url, TAG_NAMES, F.names_serial);
    if (F.p.season) say("play: season %d, episode %d", F.p.season, F.p.video);
    say("play: %s %s, %d of %d, voice %d of %d%s", F.p.from_where[i].kind, F.p.from_where[i].codec, i + 1, F.p.n, F.voice + 1, F.p.voices, by_address ? "" : ", by the stream's tracks");
    video_play(video_alone && settings.ahead && !F.live ? ahead_url(url) : url, F.p.from * 1000, F.voice > 0 && !by_address ? F.voice : -1);
}

int film_at(const VideoInfo *v) { return F.seek_to >= 0 ? F.seek_to : v->shown && v->position > 0 ? v->position : F.p.from * 1000; }

/* Why it doesn't play is found out again. */
static void look_anew(void)
{
    F.looked = 0;
    F.look_status = -1;
    F.look_serial++;
}

/* The same film from where it is: another voice or quality. */
static void play_again(int address)
{
    VideoInfo v = video_info();
    F.p.from = film_at(&v) / 1000;
    F.seek_to = -1;
    F.seek_at = F.slow = 0;
    F.tried_at = F.moved_at = F.slow_at = SDL_GetTicks();
    look_anew();
    F.first_address = address;
    play_address(address);
}

static void drop_subs(void)
{
    subs_free(F.cue, F.cues);
    F.cue = NULL;
    F.cues = 0;
    F.said[0] = 0;
    F.subs_serial++;
}

static void take_subs(int k)
{
    drop_subs();
    F.subs = k;
    if (k >= 0) job_file(F.p.sub[k].url, TAG_SUBS, 0, F.subs_serial);
}

/* The best address from that quality down; -1: there's none. */
static int no_better(int q, const char *why)
{
    char s[120];
    for (; q < QUALITIES; q++) {
        int i = of_quality(qualities[q]);
        if (i < 0) continue;
        snprintf(s, sizeof s, why, qualities[q]);
        message(s, 6000);
        return i;
    }
    return -1;
}

/* Only a source's files: no other server has them, and each is of one size. */
static void go_lower(void)
{
    for (int q = 0; F.p.sources > 1 && F.p.n && q < QUALITIES; q++) if (is_quality(F.address, qualities[q])) F.below = q + 1;
}

static void start(void)
{
    if (!F.on) player_screen(1, 0);
    F.on = 1;
    F.starts++;
    F.seek_to = -1;
    F.seek_at = F.next_at = F.again_at = 0;
    F.length = F.inside = 0;
    F.back_at = 0;
    F.failed = F.steady = F.position = 0;
    F.offer = -1;
    F.mark_at = F.p.from;
    F.tried_at = F.moved_at = F.slow_at = SDL_GetTicks();
    F.slow = 0;
    look_anew();
    F.voice = F.p.apart ? F.p.voice_now : chosen(F.p.voice, F.p.voices, F.c.voice, in_language(F.p.voice, F.p.voices, settings.voice, 0));
    take_subs(!strcmp(F.c.subs, "-") ? -1 : chosen(F.p.sub, F.p.subs, F.c.subs, in_language(F.p.sub, F.p.subs, settings.subs, -1)));
    int i = of_quality(F.c.quality);
    for (int q = 0, on = 0; i < 0 && q < QUALITIES; q++) { /* the one set for all, or the next lower */
        on |= !strcmp(qualities[q], settings.quality);
        if (on) i = of_quality(qualities[q]);
    }
    int lower = F.below ? no_better(F.below, T("Видео обрывается, качество теперь %s")) : -1;
    if (lower >= 0) i = lower;
    F.first_address = i < 0 ? 0 : i;
    play_address(F.first_address);
}

static void drop_ahead(void)
{
    free(F.ahead);
    F.ahead = NULL;
    F.ahead_asked = 0;
}

static void ask_title(void)
{
    F.asked = F.id;
    const Download *d = F.stream || !F.video || cinema != &kinopub ? NULL : downloads_find(F.id, F.season, F.video);
    F.kept = d && d->state == D_THERE;
    if (F.kept) {
        drop_ahead();
        say("play: it's kept here");
        job_file(download_file(d, "title.json"), TAG_PLAY, F.id, 0);
        return;
    }
    if (F.ahead && SDL_GetTicks() - F.ahead_at < 600000) return; /* film_tick() has it */
    drop_ahead();
    cinema->ask_files(F.id, F.source, F.c.voice, TAG_PLAY, F.id, 0);
}

static void ask(int season, int video)
{
    F.season = season;
    F.video = video;
    F.breaks = F.again = F.by_choice = F.searched = F.skips_asked = F.below = F.stream = 0;
    F.gone = 0;
    F.back_at = 0;
    memset(F.skip, 0, sizeof F.skip);
    ask_title();
}

/* ---- after a break ---- */

/* The film goes on by itself from where it was, a little later each time. 0: that was tried often enough. */
static int go_on(const VideoInfo *v)
{
    static const int waits[] = { 300, 2000, 4000, 8000, 15000, 15000, 15000, 15000 };
    if (F.breaks == sizeof waits / sizeof *waits) return 0;
    if (F.breaks) go_lower();
    if (!F.breaks || v->shown) F.place = film_at(v) / 1000;
    mark();
    say("play: broke off at %d s, once more in %d ms", F.place, waits[F.breaks]);
    video_stop();
    F.back_at = SDL_GetTicks() + (Uint32)waits[F.breaks++];
    F.seek_to = -1;
    F.seek_at = 0;
    F.closes++;
    return 1;
}

/* KinoPub's addresses go out of date, and each time name another machine: they're asked for anew. */
static void resume(void)
{
    drop_ahead();
    F.back_at = 0;
    F.failed = 0;
    if (F.id) {
        F.again = 1;
        F.season = F.p.season;
        F.video = F.p.video;
        ask_title();
        return;
    }
    F.p.from = F.live ? 0 : F.place;
    F.tried_at = F.moved_at = F.slow_at = SDL_GetTicks();
    F.steady = F.first_address = 0;
    look_anew();
    play_address(0);
}

/* The same place of it from the source and with the voice that are chosen now. */
static void ask_otherwise(void)
{
    VideoInfo v = video_info();
    F.place = film_at(&v) / 1000;
    mark();
    video_stop();
    drop_subs();
    F.seek_to = -1;
    F.breaks = 0;
    F.seek_at = 0;
    F.closes++;
    resume();
    F.by_choice = 1;
}

/* The source gave no video: the next one that hasn't been tried. 0: there's none. */
static int next_source(void)
{
    char s[200];
    F.gone |= 1u << F.p.source_now;
    if (!strcmp(F.c.source, F.p.source[F.p.source_now])) { /* the next time not from there */
        F.c.source[0] = 0;
        remember();
    }
    for (int i = 0; i < F.p.sources; i++) {
        if (F.gone >> i & 1) continue;
        snprintf(s, sizeof s, T("%s не отдаёт видео. Пробую %s"), F.p.source[F.p.source_now], F.p.source[i]);
        message(s, 6000);
        strcpy(F.source, F.p.source[i]);
        ask_otherwise();
        return 1;
    }
    return 0;
}

static void search(void)
{
    char what[60];
    F.searched = F.again = F.searching = 1;
    drop_ahead();
    if (!F.breaks) F.place = F.p.from;
    F.asked = F.id;
    F.season = F.p.season;
    F.video = F.p.video;
    kp_find_for(++F.search);
    snprintf(what, sizeof what, "%d %d %d", F.id, F.season, F.video);
    job_call(cinema->find_server, what, TAG_PLAY, F.search);
}

void play_title(const Item *it, int season, int video)
{
    if (F.aside) player_leave();
    if (F.asked) return;
    drop_ahead();
    F.live = 0;
    F.id = it->id;
    snprintf(F.title, sizeof F.title, "%s", it->title);
    F.c = recall(F.id);
    strcpy(F.source, F.c.source);
    F.anew = 0;
    ask(season, video);
}

void play_title_anew(const Item *it, int season, int video)
{
    if (player_asked()) return;
    play_title(it, season, video);
    F.anew = 1;
}

/* A stream that isn't of a title. */
static void play_other(const char *title, const char *label, const char *kind, const char *url)
{
    drop_ahead();
    F.id = F.asked = F.breaks = F.again = F.kept = 0;
    memset(F.skip, 0, sizeof F.skip);
    F.t.n = 0;
    snprintf(F.title, sizeof F.title, "%s", title);
    F.c = (Choice){ 0 };
    F.p = (Play){ .n = 1 };
    strcpy(F.p.label, label);
    strcpy(F.p.from_where[0].kind, kind);
    snprintf(F.p.from_where[0].url, sizeof F.p.from_where->url, "%s", url);
    start();
}

void play_trailer(const Item *it, const char *url)
{
    if (F.aside) player_leave();
    F.live = 0;
    play_other(it->title, T("Трейлер"), "trailer", url);
}

void play_channel(const char *title, const char *url)
{
    if (F.aside) player_leave();
    F.live = 1;
    play_other(title, T("Прямой эфир"), "channel", url);
}

void film_episode(int season, int video)
{
    if (!video || F.asked) return;
    mark();
    video_stop();
    drop_subs();
    F.next_at = 0;
    F.closes++;
    F.p.label[0] = 0;
    ask(season, video);
}

/* From the credits on, the one that's left counts as watched: else it's offered again, to go on in its credits. */
void film_next(void)
{
    VideoInfo v = video_info();
    int credits = F.skip[CREDITS].from;
    if (F.p.next_video && !F.asked && v.duration > 0 && ((credits > 0 && v.position >= credits) || v.position >= v.duration / 20 * 19)) mark_it(1);
    film_episode(F.p.next_season, F.p.next_video);
}

int player_saving(void) { return F.marks > 0; }
int player_asked(void) { return F.aside ? 0 : F.asked; }
int player_aside(void) { return F.aside; }
void player_forget(void)
{
    F.asked = F.searching = 0;
    kp_find_for(0);
}

void player_leave(void)
{
    if (!F.on) return;
    int told = mark();
    video_stop();
    drop_subs();
    player_forget();
    drop_ahead();
    F.on = F.aside = 0;
    video_small(0);
    F.other = -1;
    F.next_at = F.back_at = 0;
    player_screen(0, told || !F.id);
}

/* (a search says its number, not the title's) */
int player_mine(const Result *r) { return r->tag == TAG_PLAY && F.asked && (F.searching ? r->b == F.search : r->a == F.asked && !r->b); }

/* Where the episode's intro and credits are. The series' number first, when the cinema doesn't tell it. */
static void ask_skips(void)
{
    char url[640], path[540];
    const char *other = getenv("KPUPPY_SKIPS"); /* (a stand-in, on a computer) */
    F.skips_asked = 1;
    if (!F.p.imdb[0] && F.imdb_of == F.id) strcpy(F.p.imdb, F.imdb);
    if (F.p.imdb[0]) {
        snprintf(url, sizeof url, "%s/segments?imdb_id=%s&season=%d&episode=%d", other ? other : "https://api.introdb.app", F.p.imdb, F.p.season, F.p.video);
        job_file(url, TAG_SKIPS, F.id, F.p.season * 10000 + F.p.video);
    } else if (F.imdb_of != F.id) {
        kp_imdb_address(&F.t.it, path, sizeof path);
        snprintf(url, sizeof url, "%s%s", other ? other : "https://v3-cinemeta.strem.io", path);
        job_file(url, TAG_NUMBER, F.id, 0);
    }
}

void film_take(Result *r)
{
    switch (r->tag) {
    case TAG_PLAY:
        if (!player_mine(r)) return;
        F.asked = 0;
        int searched = F.searching, again = F.again;
        F.searching = F.again = F.by_choice = 0;
        static Play p; /* (large) */
        if (!kp_play(r->body, F.season, F.video, &p)) {
            if (searched) {
                F.failed = 1;
                return;
            }
            if (again) {
                VideoInfo v = { 0 };
                if (!go_on(&v)) F.failed = 1;
                return;
            }
            message(r->status == 200 ? T("У этого названия нет видео") : named("%s не отвечает"), 5000);
            player_leave();
            return;
        }
        if (searched) {
            char server[80], s[200];
            kp_finding(server, sizeof server);
            snprintf(s, sizeof s, T("Видео теперь идёт с сервера «%s»"), server);
            if (*server) message(s, 6000);
        }
        F.p = p;
        if (F.kept) downloads_play(F.id, &F.p);
        F.other = -1;
        if (again) F.p.from = F.place;
        else if (F.anew) F.other = F.p.from > 0 ? F.p.from * 1000 : -1, F.p.from = 0;
        else if (F.p.from > 0) F.other = 0;
        F.anew = 0;
        drop_ahead();
        kp_title(r->body, &F.t);
        start();
        if (settings.skips && F.p.season && !F.skips_asked) ask_skips();
        break;
    case TAG_NUMBER:
        if (!F.on || r->a != F.id) return;
        kp_imdb(r->status == 200 ? r->body : NULL, &F.t.it, F.imdb);
        say("skips: Cinemeta, status %d: %s", r->status, *F.imdb ? F.imdb : "not known");
        if (r->status == 200) F.imdb_of = F.id;
        if (*F.imdb) ask_skips();
        break;
    case TAG_SKIPS:
        if (!F.on || r->a != F.id || r->b != F.p.season * 10000 + F.p.video) return;
        kp_skips(r->status == 200 ? r->body : NULL, F.skip);
        say("skips: status %d, recap to %d, intro to %d, credits from %d s", r->status, F.skip[RECAP].to / 1000, F.skip[INTRO].to / 1000, F.skip[CREDITS].from / 1000);
        break;
    case TAG_AHEAD:
        if (r->status != 200 || !F.on || F.asked || r->a != F.id || r->a != F.ahead_asked || F.ahead) return;
        F.ahead = r->body;
        F.ahead_at = SDL_GetTicks();
        r->body = NULL;
        break;
    case TAG_MARK:
        F.marks--;
        say("mark: %.60s", r->body ? r->body : "no answer");
        if (r->status == 200 && told.from == r->from) downloads_told(told.id, told.season, told.video, told.s);
        mark_again(r);
        rows_stale();
        if (!F.on) title_refresh();
        break;
    case TAG_NAMES:
        if (r->b != F.names_serial || r->status != 200) return;
        free(F.names);
        F.names = strdup(r->body);
        if (F.inside) F.inside = F.p.voices = 0; /* film_tick() takes them once more, with these */
        break;
    case TAG_LOOK:
        if (r->b == F.look_serial) F.look_status = r->status;
        break;
    case TAG_SUBS:
        if (r->b != F.subs_serial) return;
        F.cue = r->status == 200 ? subs_read(r->body, &F.cues) : NULL;
        say("subtitles: status %d, %d lines", r->status, F.cues);
        if (!F.cues) message(T("Субтитры не загрузились"), 4000);
        break;
    }
}

/* ---- what there is to choose from ---- */

int film_has(int k)
{
    switch (k) {
    case VOICE: return F.p.voices > 1;
    case SUBS: return F.p.subs > 0;
    case QUALITY:
        for (int i = 1, first = (int)strcspn(F.p.from_where[0].kind, " "); i < F.p.n; i++) if (strncmp(F.p.from_where[i].kind, F.p.from_where[0].kind, (size_t)first)) return 1;
        return 0;
    case SOURCE: return F.p.sources > 1;
    case EPISODES: return F.t.n > 1;
    default: return F.p.next_video > 0;
    }
}

int film_rows(int list)
{
    if (list == VOICE) return F.p.voices;
    if (list == SUBS) return F.p.subs + 1 + (F.subs >= 0); /* the first turns them off, the last is how they look */
    if (list == SOURCE) return F.p.sources;
    if (list == EPISODES) return F.t.n;
    if (list == STYLE) return STYLES;
    int n = 0;
    for (int q = 0; q < QUALITIES; q++) n += of_quality(qualities[q]) >= 0;
    return n;
}

static const char *quality_row(int k)
{
    for (int q = 0; q < QUALITIES; q++) if (of_quality(qualities[q]) >= 0 && !k--) return qualities[q];
    return "";
}

int film_row(int list)
{
    if (list == VOICE) return F.voice;
    if (list == SUBS) return F.subs + 1;
    if (list == SOURCE) return F.p.source_now;
    if (list == STYLE) return -1;
    for (int k = 0; list == EPISODES && k < F.t.n; k++) if (F.t.ep[k].season == F.p.season && F.t.ep[k].number == F.p.video) return k;
    for (int k = 0; k < film_rows(QUALITY); k++) if (is_quality(F.address, quality_row(k))) return k;
    return 0;
}

static const char *style_name(int k)
{
    static const char *const names[] = { "Размер", "Положение", "Фон", "Задержка" };
    return T(names[k]);
}

static const char *style_now(int k)
{
    static const char *const size[] = { "мелкий", "обычный", "крупный", "очень крупный" }, *const place[] = { "внизу", "чуть выше", "ещё выше", "вверху" },
                      *const back[] = { "нет", "полупрозрачный", "чёрный" };
    static char s[40];
    if (k == SIZE) return T(size[settings.subs_size]);
    if (k == PLACE) return T(place[settings.subs_place]);
    if (k == BACK) return T(back[settings.subs_back]);
    snprintf(s, sizeof s, T("%+.2f с"), F.c.delay / 1000.0);
    return s;
}

void film_says(int k, char *s, size_t cap)
{
    const char *kind = F.p.from_where[F.address].kind;
    if (k == VOICE) snprintf(s, cap, T("Озвучка: %s"), F.p.voice[F.voice].name);
    else if (k == SUBS) snprintf(s, cap, T("Субтитры: %s"), F.subs < 0 ? T("выключены") : F.p.sub[F.subs].name);
    else if (k == SOURCE) snprintf(s, cap, T("Источник: %s"), F.p.source[F.p.source_now]);
    else if (k == QUALITY) snprintf(s, cap, T("Качество: %.*s"), (int)strcspn(kind, " "), kind);
    else snprintf(s, cap, "%s", k == EPISODES ? T("Серии") : T("Следующая серия"));
}

void film_row_says(int list, int k, char *name, char *more, size_t cap)
{
    const Track *t = list == VOICE ? &F.p.voice[k] : list == SUBS && k && k <= F.p.subs ? &F.p.sub[k - 1] : NULL;
    *more = 0;
    if (t) {
        snprintf(name, cap, "%s", t->name);
        snprintf(more, cap, "%s", t->more);
    } else if (list == SUBS) {
        snprintf(name, cap, "%s", k ? T("Вид и задержка") : T("Выключить"));
    } else if (list == STYLE) {
        snprintf(name, cap, "%s", style_name(k));
        snprintf(more, cap, "%s", style_now(k));
    } else if (list == EPISODES) {
        const Episode *e = &F.t.ep[k];
        if (*e->title) snprintf(name, cap, "%d. %s", e->number, e->title);
        else snprintf(name, cap, T("Серия %d"), e->number);
        if (e->season) snprintf(more, cap, T("Сезон %d"), e->season);
    } else {
        snprintf(name, cap, "%s", list == SOURCE ? F.p.source[k] : quality_row(k));
    }
}

void film_style(int k, int way, int round)
{
    int *const what[] = { &settings.subs_size, &settings.subs_place, &settings.subs_back }, n[] = { 4, 4, 3 };
    if (k == DELAY) {
        F.c.delay += way * 250;
        if (F.c.delay > 60000 || F.c.delay < -60000) F.c.delay -= way * 250;
        remember();
        return;
    }
    int now = *what[k] + way;
    if (round) now %= n[k];
    if (now < 0 || now >= n[k]) return;
    *what[k] = now;
    settings_save();
}

void film_choose(int list, int k)
{
    if (k == film_row(list) && !(list == SUBS && F.subs >= 0 && !F.cues)) return; /* (subtitles that didn't come: again) */
    if (list == VOICE) {
        F.voice = k;
        film_key(&F.p.voice[F.voice], F.c.voice, sizeof F.c.voice);
        if (F.inside) video_voice(F.voice);
        else if (F.p.apart) ask_otherwise();
        else play_again(F.address);
    } else if (list == SOURCE) {
        strcpy(F.c.source, F.p.source[k]);
        strcpy(F.source, F.c.source);
        F.gone = 0;
        ask_otherwise();
    } else if (list == SUBS) {
        take_subs(k - 1);
        strcpy(F.c.subs, "-");
        if (F.subs >= 0) film_key(&F.p.sub[F.subs], F.c.subs, sizeof F.c.subs);
    } else if (list == EPISODES) {
        film_episode(F.t.ep[k].season, F.t.ep[k].number);
        return;
    } else {
        F.below = 0;
        snprintf(F.c.quality, sizeof F.c.quality, "%s", quality_row(k));
        play_again(of_quality(F.c.quality));
    }
    remember();
}

/* ---- moving about in it ---- */

void film_jump(const VideoInfo *v, int by)
{
    if (F.live || v->duration <= 0) return;
    int most = v->duration > 5000 ? v->duration - 5000 : 0;
    F.offer = F.other = -1;
    F.seek_to = (F.seek_to >= 0 ? F.seek_to : v->position) + by;
    if (F.seek_to > most) F.seek_to = most;
    if (F.seek_to < 0) F.seek_to = 0;
    F.seek_at = SDL_GetTicks();
}

void film_seek(int to, int at_once)
{
    int most = F.length > 5000 ? F.length - 5000 : 0;
    F.offer = F.other = -1;
    F.seek_to = to < most ? to : most;
    F.seek_at = SDL_GetTicks() - (at_once ? 501 : 0);
    if (at_once) say("play: a finger's jump to %d s", F.seek_to / 1000);
}

int film_offers(void) { return F.offer >= 0 && F.seek_to < 0 && (F.offer == CREDITS || SDL_GetTicks() - F.offer_at < OFFER_FOR); }

const char *film_offer_says(void)
{
    static char from[60];
    char at[24];
    if (F.offer != SKIPS) return F.offer == CREDITS ? T("Следующая серия") : F.offer == INTRO ? T("Пропустить заставку") : T("Пропустить пересказ");
    if (F.other <= 0) return T("Смотреть с начала");
    clock_text(at, sizeof at, F.other);
    snprintf(from, sizeof from, T("Продолжить с %s"), at);
    return from;
}

void film_pass_over(void)
{
    if (F.offer == CREDITS) {
        film_next();
        return;
    }
    F.seek_to = F.offer == SKIPS ? F.other : F.skip[F.offer].to;
    if (F.offer == SKIPS) say("play: the other place to begin at, %d s", F.other / 1000);
    F.seek_at = SDL_GetTicks() - 501; /* at once */
    F.offer = F.other = -1;
}

void film_offer_goes(void) { F.offer_at = SDL_GetTicks() - OFFER_FOR; }

void film_aside(int on)
{
    F.aside = on;
    if (!on) video_small(0);
    player_screen(!on, 1);
}

void film_pause(int on)
{
    video_pause(on);
    if (on) mark();
}

void film_pause_or_go(const VideoInfo *v)
{
    if (v->state != VIDEO_PLAYING && v->state != VIDEO_PAUSED) return;
    film_pause(v->state == VIDEO_PLAYING);
}

void player_pause(void)
{
    VideoInfo v = video_info();
    if (F.on && v.state != VIDEO_PAUSED) film_pause(1);
}

void film_retry(void)
{
    if (F.asked || F.back_at) return;
    if (!F.breaks) F.place = F.p.from;
    F.breaks = F.searched = 0;
    resume();
}

/* ---- time ---- */

static void take_voices(const VideoInfo *v)
{
    int lines = 0, was = F.voice;
    const char *line = F.names ? F.names : "";
    for (const char *c = line; *c; c++) lines += *c == '\n';
    if (lines != v->voices) line = ""; /* the server left some out: whose they are isn't known */
    F.inside = 1;
    F.p.voices = v->voices;
    for (int i = 0; i < v->voices; i++) {
        Track *t = &F.p.voice[i];
        *t = (Track){ 0 };
        snprintf(t->lang, sizeof t->lang, "%s", v->voice[i].lang);
        snprintf(t->name, sizeof t->name, T("Дорожка %d"), i + 1);
        snprintf(t->more, sizeof t->more, "%s%s", kp_language(t->lang), v->voice[i].channels == 6 ? ", 5.1" : v->voice[i].channels == 8 ? ", 7.1" : "");
        if (!*line) continue;
        size_t name = strcspn(line, "\t"), codec = strcspn(line + name + 1, "\n"), had = strlen(t->more);
        if (name) snprintf(t->name, sizeof t->name, "%.*s", (int)name, line);
        if (codec) snprintf(t->more + had, sizeof t->more - had, ", %.*s", (int)codec, line + name + 1);
        line += name + codec + 2;
    }
    F.voice = chosen(F.p.voice, F.p.voices, F.c.voice, in_language(F.p.voice, F.p.voices, settings.voice, 0));
    say("play: %d voices in the stream, the %d. of them, %s", F.p.voices, F.voice + 1, F.p.voice[F.voice].name);
    if (F.voice != was) video_voice(F.voice);
}

void film_tick(Uint32 now, const VideoInfo *v)
{
    if (F.asked) {
        if (!F.ahead || F.searching) return;
        Result r = { .tag = TAG_PLAY, .a = F.asked, .status = 200, .body = F.ahead };
        F.ahead = NULL;
        say("play: the cinema was asked ahead");
        film_take(&r);
        free(r.body);
        return;
    }
    if (F.next_at) {
        if ((Sint32)(now - F.next_at) >= 0) film_next();
        return;
    }
    if (F.back_at) {
        if ((Sint32)(now - F.back_at) >= 0) resume();
        return;
    }
    if (F.failed) return;
    if (F.kept && v->cast[0]) { /* a TV can't come here for it */
        F.stream = 1;
        ask_otherwise();
        return;
    }
    if (v->cast[0] && !F.cast) { /* what plays here may not play there: all addresses are tried anew */
        F.tried_at = now;
        F.first_address = F.address;
        look_anew();
    }
    F.cast = v->cast[0] != 0;
    if (F.cast && !v->shown && v->position > 0) F.p.from = v->position / 1000; /* where it was sent there from */
    /* a stream may stop coming and say nothing, at its very end too */
    int still = (int)(now - F.moved_at);
    if (v->state != VIDEO_PLAYING || !v->shown || F.seek_to >= 0 || v->position != F.position) {
        if (still > 2000) F.slow += still, F.slow_at = now;
        else if (now - F.slow_at > SMOOTH) F.slow = 0;
        F.moved_at = now;
        still = 0;
    }
    F.position = v->position;
    int at_end = F.length > 0 && v->position > F.length - 20000, ended = v->state == VIDEO_ENDED || (at_end && now - F.moved_at > 8000);
    if (!ended && ((v->state == VIDEO_FAILED && v->shown) || now - F.moved_at > STEADY)) {
        if (!go_on(v)) F.failed = 1;
        return;
    }
    if (!at_end && still > 2000 && F.slow + still > SLOW) {
        int was = F.below;
        go_lower();
        int lower = F.below != was ? no_better(F.below, T("Видео не успевает загружаться, качество теперь %s")) : -1;
        F.slow = 0; /* (there may be nothing lower) */
        if (lower >= 0) {
            say("play: stood still for too long at %d s", v->position / 1000);
            play_again(lower);
            return;
        }
    }
    if (!F.steady && v->shown && F.moved_at == now && v->state == VIDEO_PLAYING && now - F.slow_at > STEADY) {
        F.steady = 1;
        F.breaks = F.searched = 0;
        if (F.gone && !F.kept) { /* the next time from the one that did */
            snprintf(F.c.source, sizeof F.c.source, "%s", F.p.source[F.p.source_now]);
            remember();
        }
    }
    int in = -1;
    for (int i = 0; i < SKIPS && v->shown && F.seek_to < 0; i++)
        if (v->position >= F.skip[i].from && v->position < F.skip[i].to - (i == CREDITS ? 2000 : PIECE) && (i != CREDITS || F.p.next_video)) in = i;
    if (F.other >= 0 && F.offer == SKIPS && now - F.offer_at >= OFFER_FOR) F.other = -1; /* offered once, at the start */
    if (in >= 0) F.other = -1; /* (a part to pass over comes first, and then it's late for this) */
    if (in < 0 && F.other >= 0 && v->shown && F.seek_to < 0) in = SKIPS; /* (not one of the parts: the other place to begin at) */
    if (in != F.offer) F.offer = in, F.offer_at = now, F.times++;
    if (F.seek_to >= 0 && F.seek_at && now - F.seek_at > 500) {
        video_seek(F.seek_to);
        F.seek_at = F.slow = 0; /* (each jump has to load) */
        F.sought_at = now;
        F.seeks++;
    } else if (F.seek_to >= 0 && !F.seek_at && (abs(v->position - F.seek_to) < PIECE || now - F.sought_at > 6000)) {
        F.seek_to = -1;
    }
    if (v->duration > 0) F.length = v->duration;
    if (!F.p.voices && F.id && v->shown && v->voices > 1) take_voices(v);
    if (v->position / 1000 - F.mark_at > 60) mark();
    if (F.id && F.p.next_video && !F.ahead_asked && v->shown && F.length > 0 && v->position > (F.skip[CREDITS].to ? F.skip[CREDITS].from : F.length - 60000) - 15000) {
        F.ahead_asked = F.id;
        cinema->ask_files(F.id, F.source, F.c.voice, TAG_AHEAD, F.id, 0);
    }
    if (F.cues) {
        /* the TV tells the position now and then, the words change in between */
        int ms = v->position, since = (int)(now - v->at);
        char say_now[sizeof F.said];
        if (v->state == VIDEO_PLAYING && !v->buffering && since > 0) ms += since < 1500 ? since : 1500;
        subs_at(F.cue, F.cues, ms - F.p.sub[F.subs].shift - F.c.delay, say_now, sizeof say_now);
        if (strcmp(say_now, F.said)) {
            strcpy(F.said, say_now);
            F.times++;
        }
    }
    if (v->state == VIDEO_FAILED && !v->shown) {
        if (!F.looked) job_call(stream_look, F.p.from_where[F.address].url, TAG_LOOK, F.look_serial);
        F.looked = 1;
        /* 4K is the last of them, and what's lower comes after it. A source's files may each take long to fail */
        int next = F.p.n ? (F.address + 1) % F.p.n : 0, more = F.p.n && next != F.first_address && now - F.tried_at < TRY_FOR * (F.p.sources > 1 ? 4 : 1);
        if (more) {
            int was = F.address;
            char s[120];
            play_address(next);
            snprintf(s, sizeof s, T("Видео не запустилось, качество теперь %s"), quality_row(film_row(QUALITY)));
            if (strncmp(F.p.from_where[was].kind, F.p.from_where[next].kind, strcspn(F.p.from_where[was].kind, " ") + 1)) message(s, 6000);
        }
        if (F.live && now - F.tried_at < CHANNEL_FOR) {
            if (!F.again_at) F.again_at = now + 2000;
            else if ((Sint32)(now - F.again_at) >= 0) F.again_at = 0, play_address(0);
        } else if (F.look_status >= 0 && !more) { /* no address is left, and it's known why */
            int refused = F.look_status == 403, silent = !F.look_status || F.look_status >= 500, gone = F.look_status == 404 || F.look_status == 410;
            if (cinema->find_server && F.id && !F.searched && (refused || (silent && !F.breaks))) search();
            else if (!F.breaks && next_source()) return;
            else if (!F.breaks || gone || F.live || !go_on(v)) F.failed = 1;
        }
    } else if (ended) {
        if (!F.p.next_video) {
            player_leave();
            return;
        }
        mark();
        F.closes++;
        F.next_at = now + NEXT_AFTER;
    }
}

void player_init(const char *data_dir) { snprintf(F.file, sizeof F.file, "%s/choices.json", data_dir); }
