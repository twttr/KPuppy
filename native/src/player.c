/* See player.h. */
#include "mkv.h"
#include "player.h"
#include "cJSON.h"
#include "grid.h"
#include "log.h"
#include "platform.h"
#include "settings.h"
#include "subs.h"
#include "title.h"
#include "ui.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { TAG_PLAY = TAG_PLAYER, TAG_MARK, TAG_SUBS, TAG_LOOK, TAG_SKIPS, TAG_AHEAD, TAG_NAMES, TAG_NUMBER };
enum { VOICE, SUBS, QUALITY, SOURCE, EPISODES, NEXT, PILLS, STYLE }; /* STYLE: a list of its own, at the end of the subtitles' */
enum { SIZE, PLACE, BACK, DELAY, STYLES };
enum { LIST_SEEN = 8, ROW_H = 66, PILL_H = 62, PILL_MOST = 350, PAUSE_R = 74 };
#define LIST_W FIT(760)
#define SUBS_W (W - (TALL ? 60 : 220))
#define LOW (DOWN - P.lift)
#define MIDDLE (TALL ? DOWN / 2 : 0)
#define PILL_Y (974 + LOW)
#define CENTRE ((float)(H - U.top) / 2 - (DOWN < 0 ? 40 : 0)) /* the film's middle; sideways on a phone there has to be room for the words under the button */
enum { TRY_FOR = 20000, CHANNEL_FOR = 70000 }; /* ms: no other address is tried after that; a channel, which KinoPub may start only when asked, is waited for that long */
#define PAUSE_Y (TALL ? fminf(CENTRE, 540 + LOW) : CENTRE) /* over what may be offered */
enum { SLOW = 20000, SMOOTH = 300000 }; /* ms: standing still for that long in all, with less than SMOOTH of playing between, it's too much for the network */
enum { STEADY = 30000 }; /* ms: playing for that long, it's well; standing still for that long, it broke off */
enum { OFFER_FOR = 12000 }; /* ms: that long the intro may be passed over with OK, which is a pause otherwise */
enum { PIECE = 12000 }; /* ms: a seek lands at the beginning of a piece of the stream, up to that much early. So nearer to its end an intro isn't passed over: it could go back */
enum { NEXT_AFTER = 8000 }; /* ms between the end of an episode and the next */
static const char *const qualities[] = { "2160p", "1080p", "1080p60", "720p", "480p" };
enum { QUALITIES = sizeof qualities / sizeof *qualities };

/* What was chosen for a title, kept for its next episodes and evenings. */
typedef struct { char voice[250], subs[250], quality[8], source[40]; int delay; } Choice; /* subs "-": none; "": as the settings say; delay: theirs, ms */
static const int sizes[] = { 40, 48, 58, 70 }, places[] = { 0, 50, 100, 800 }; /* px; above the foot */

static struct {
    char title[160], file[600];
    char source[40]; /* the one the video is asked from: the one chosen, till it gives none */
    int id, asked, season, video; /* the title; asked: its id while the cinema is waited for */
    int on, live; /* live: a TV channel, which has no length and no seeking */
    Play p;
    Title t; /* its episodes */
    Choice c;
    int voice, subs, address; /* subs -1: off */
    int inside; /* the cinema told of no voices, and these were found in the stream by the TV */
    int seek_to, mark_at, length;
    int anew; /* asked for from its start, wherever it was left */
    int other; /* ms: the place offered at the start in place of the one it began at (0, or where it was left); -1: none */
    Uint32 seek_at, key_at, next_at, tried_at, again_at; /* tried_at: when the first address was; again_at: when a channel is */
    int marks; /* on their way to the cinema */
    int looked, look_serial, look_status; /* looked: at why it doesn't play */
    /* after a break */
    int breaks, again, place, failed; /* how many in a row; again: what's asked for goes on from place, in s; failed: given up */
    Uint32 slow_at;                   /* when it last stood still, or began */
    int slow;                         /* for how long it did so, ms */
    Uint32 back_at, moved_at;         /* when to go on; when the film's position last changed */
    int by_choice;                    /* again, as another source or voice was chosen */
    char *names;                      /* the file's own for its voices, a line for each (mkv.h) */
    int names_serial;
    int below;                        /* the best of the qualities that may still be tried, after what broke off; 0: all */
    int first_address;                /* tried of those there are */
    unsigned gone;                    /* the sources that gave no video, a bit for each */
    int position, steady, searched, search; /* searched: another server was looked for; search: its number */
    int searching, skips_asked;
    char *ahead; /* the title as the cinema has it now, asked for in the credits, so that the next episode doesn't wait for it */
    int ahead_asked; /* the title's id; 0: not yet */
    Uint32 ahead_at;
    Skip skip[SKIPS];
    char imdb[16]; /* the series' number, found by its name for all its episodes; imdb_of: whose it is */
    int imdb_of;
    int offer; /* the part it's in, or -1 */
    Uint32 offer_at;
    float bar;
    int zone, list, row, first; /* zone 0: the film, 1: the pills; list: of which pill, or -1 */
    int pill;
    float list_in;
    int cast; /* it's on another screen */
    float cast_x; /* where the button for another screen begins */
    Uint32 tap_at, jump_at, level_at; /* a tap that may be the first of two; the last of those that jumped; when a level was changed */
    int tap_side, jumped;     /* by how much in all, s */
    int loud;                 /* which level: 0 the screen's light, 1 the sound */
    float level;
    Cue *cue;
    int cues, subs_serial;
    char said[600];
    int lift; /* how much higher all is for the buttons' rows, on a phone held upright */
    struct { float x, y, w, h; int list, k; } hit[PILLS + LIST_SEEN + 1];
    int hits;
} P = { .list = -1, .subs = -1, .offer = -1, .other = -1 };

/* ---- what's chosen ---- */

static cJSON *choices(void)
{
    char *text = NULL;
    size_t n = 0;
    FILE *f = fopen(P.file, "r");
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

static void key_name(const Track *t, char *out, size_t cap) { snprintf(out, cap, "%s|%s|%s", t->name, t->more, t->lang); }

static void recall(void)
{
    char id[24];
    P.c = (Choice){ 0 };
    snprintf(id, sizeof id, "%s%d", cinema->key, P.id);
    cJSON *o = choices();
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(o, id), *v;
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "voice"))) snprintf(P.c.voice, sizeof P.c.voice, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "subs"))) snprintf(P.c.subs, sizeof P.c.subs, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "quality"))) snprintf(P.c.quality, sizeof P.c.quality, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "source"))) snprintf(P.c.source, sizeof P.c.source, "%s", v->valuestring);
    if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(c, "delay")) && fabs(v->valuedouble) <= 60000) P.c.delay = (int)v->valuedouble;
    cJSON_Delete(o);
}

static void remember(void)
{
    char id[24];
    if (!P.id) return;
    snprintf(id, sizeof id, "%s%d", cinema->key, P.id);
    cJSON *o = choices(), *c = cJSON_CreateObject();
    cJSON_AddStringToObject(c, "voice", P.c.voice);
    cJSON_AddStringToObject(c, "subs", P.c.subs);
    cJSON_AddStringToObject(c, "quality", P.c.quality);
    if (P.c.source[0]) cJSON_AddStringToObject(c, "source", P.c.source);
    cJSON_AddNumberToObject(c, "delay", P.c.delay);
    cJSON_DeleteItemFromObjectCaseSensitive(o, id);
    cJSON_AddItemToObject(o, id, c);
    while (cJSON_GetArraySize(o) > 200) cJSON_DeleteItemFromArray(o, 0); /* the oldest */
    char *text = cJSON_PrintUnformatted(o);
    keep_file(P.file, text);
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
        key_name(&t[i], k, sizeof k);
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

static int is_quality(int address, const char *q) { return !strncmp(P.p.from_where[address].kind, q, strlen(q)) && P.p.from_where[address].kind[strlen(q)] == ' '; }

/* The first address of that quality; -1: there's none. */
static int of_quality(const char *q)
{
    for (int i = 0; *q && i < P.p.n; i++) if (is_quality(i, q)) return i;
    return -1;
}

/* ---- the stream ---- */

static struct Told { const Cinema *from; int id, season, video, s, length; } told; /* the last mark sent */

/* 0: there was nothing new to tell. whole: it's told as watched to the end (left in the credits for the next one). */
static int mark_it(int whole)
{
    VideoInfo v = video_info();
    int s = v.position / 1000;
    if (!P.id || !cinema->tell_time || s < 5 || abs(s - P.mark_at) < 3) return 0;
    P.mark_at = s;
    if (whole) s = v.duration / 1000;
    say("mark: %d s of video %d, season %d", s, P.p.video, P.p.season);
    told = (struct Told){ cinema, P.id, P.p.season, P.p.video, s, v.duration / 1000 };
    cinema->tell_time(P.id, P.p.season, P.p.video, s, v.duration / 1000, TAG_MARK, 0, 0);
    P.marks++;
    return 1;
}

static int mark(void) { return mark_it(0); }

/* A mark that got no answer is sent once more: it may be the last of a film that's been left. */
static void mark_again(const Result *r)
{
    if (r->a || (r->status && r->status < 500) || told.from != cinema || !told.from->tell_time) return;
    say("mark: once more");
    told.from->tell_time(told.id, told.season, told.video, told.s, told.length, TAG_MARK, 1, 0);
    P.marks++;
}

static void play_address(int i)
{
    char url[2100];
    if (P.inside) P.inside = P.p.voices = P.voice = 0; /* another file may have others */
    int by_address = kp_voice_address(P.p.from_where[i].url, P.p.apart ? 0 : P.voice, url, sizeof url) || P.p.apart;
    P.address = i;
    free(P.names);
    P.names = NULL;
    P.names_serial++;
    if (strstr(P.p.from_where[i].url, ".mkv")) job_call(mkv_look, P.p.from_where[i].url, TAG_NAMES, P.names_serial);
    if (P.p.season) say("play: season %d, episode %d", P.p.season, P.p.video);
    say("play: %s %s, %d of %d, voice %d of %d%s", P.p.from_where[i].kind, P.p.from_where[i].codec, i + 1, P.p.n, P.voice + 1, P.p.voices, by_address ? "" : ", by the stream's tracks");
    video_play(url, P.p.from * 1000, P.voice > 0 && !by_address ? P.voice : -1);
}

static int now_at(const VideoInfo *v) { return P.seek_to >= 0 ? P.seek_to : v->shown && v->position > 0 ? v->position : P.p.from * 1000; }

/* Why it doesn't play is found out again. */
static void look_anew(void)
{
    P.looked = 0;
    P.look_status = -1;
    P.look_serial++;
}

/* The same film from where it is: another voice or quality. */
static void play_again(int address)
{
    VideoInfo v = video_info();
    P.p.from = now_at(&v) / 1000;
    P.seek_to = -1;
    P.seek_at = P.slow = 0;
    P.tried_at = P.moved_at = P.slow_at = SDL_GetTicks();
    look_anew();
    P.first_address = address;
    play_address(address);
}

static void drop_subs(void)
{
    subs_free(P.cue, P.cues);
    P.cue = NULL;
    P.cues = 0;
    P.said[0] = 0;
    P.subs_serial++;
}

static void take_subs(int k)
{
    drop_subs();
    P.subs = k;
    if (k >= 0) job_file(P.p.sub[k].url, TAG_SUBS, 0, P.subs_serial);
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
    for (int q = 0; P.p.sources > 1 && P.p.n && q < QUALITIES; q++) if (is_quality(P.address, qualities[q])) P.below = q + 1;
}

static void start(void)
{
    if (!P.on) player_screen(1, 0);
    P.on = 1;
    P.seek_to = P.list = -1;
    P.seek_at = P.next_at = P.again_at = 0;
    P.zone = P.pill = P.length = P.inside = 0;
    P.back_at = 0;
    P.failed = P.steady = P.position = 0;
    P.offer = -1;
    P.list_in = 0;
    P.mark_at = P.p.from;
    P.key_at = P.tried_at = P.moved_at = P.slow_at = SDL_GetTicks();
    P.slow = 0;
    look_anew();
    P.bar = 1;
    P.voice = P.p.apart ? P.p.voice_now : chosen(P.p.voice, P.p.voices, P.c.voice, in_language(P.p.voice, P.p.voices, settings.voice, 0));
    take_subs(!strcmp(P.c.subs, "-") ? -1 : chosen(P.p.sub, P.p.subs, P.c.subs, in_language(P.p.sub, P.p.subs, settings.subs, -1)));
    int i = of_quality(P.c.quality);
    for (int q = 0, on = 0; i < 0 && q < QUALITIES; q++) { /* the one set for all, or the next lower */
        on |= !strcmp(qualities[q], settings.quality);
        if (on) i = of_quality(qualities[q]);
    }
    int lower = P.below ? no_better(P.below, T("Видео обрывается, качество теперь %s")) : -1;
    if (lower >= 0) i = lower;
    P.first_address = i < 0 ? 0 : i;
    play_address(P.first_address);
}

static void drop_ahead(void)
{
    free(P.ahead);
    P.ahead = NULL;
    P.ahead_asked = 0;
}

static void ask_title(void)
{
    P.asked = P.id;
    if (P.ahead && SDL_GetTicks() - P.ahead_at < 600000) return; /* player_tick() has it */
    drop_ahead();
    cinema->ask_files(P.id, P.source, P.c.voice, TAG_PLAY, P.id, 0);
}

static void ask(int season, int video)
{
    P.season = season;
    P.video = video;
    P.breaks = P.again = P.by_choice = P.searched = P.skips_asked = P.below = 0;
    P.gone = 0;
    P.back_at = 0;
    memset(P.skip, 0, sizeof P.skip);
    ask_title();
}

/* ---- after a break ---- */

/* The film goes on by itself from where it was, a little later each time. 0: that was tried often enough. */
static int go_on(const VideoInfo *v)
{
    static const int waits[] = { 300, 2000, 4000, 8000, 15000, 15000, 15000, 15000 };
    if (P.breaks == sizeof waits / sizeof *waits) return 0;
    if (P.breaks) go_lower();
    if (!P.breaks || v->shown) P.place = now_at(v) / 1000;
    mark();
    say("play: broke off at %d s, once more in %d ms", P.place, waits[P.breaks]);
    video_stop();
    P.back_at = SDL_GetTicks() + (Uint32)waits[P.breaks++];
    P.list = P.seek_to = -1;
    P.seek_at = 0;
    P.zone = 0;
    return 1;
}

/* KinoPub's addresses go out of date, and each time name another machine: they're asked for anew. */
static void resume(void)
{
    drop_ahead();
    P.back_at = 0;
    P.failed = 0;
    if (P.id) {
        P.again = 1;
        P.season = P.p.season;
        P.video = P.p.video;
        ask_title();
        return;
    }
    P.p.from = P.live ? 0 : P.place;
    P.tried_at = P.moved_at = P.slow_at = SDL_GetTicks();
    P.steady = P.first_address = 0;
    look_anew();
    play_address(0);
}

/* The same place of it from the source and with the voice that are chosen now. */
static void ask_otherwise(void)
{
    VideoInfo v = video_info();
    P.place = now_at(&v) / 1000;
    mark();
    video_stop();
    drop_subs();
    P.list = P.seek_to = -1;
    P.zone = P.breaks = 0;
    P.seek_at = 0;
    resume();
    P.by_choice = 1;
}

/* The source gave no video: the next one that hasn't been tried. 0: there's none. */
static int next_source(void)
{
    char s[200];
    P.gone |= 1u << P.p.source_now;
    if (!strcmp(P.c.source, P.p.source[P.p.source_now])) { /* the next time not from there */
        P.c.source[0] = 0;
        remember();
    }
    for (int i = 0; i < P.p.sources; i++) {
        if (P.gone >> i & 1) continue;
        snprintf(s, sizeof s, T("%s не отдаёт видео. Пробую %s"), P.p.source[P.p.source_now], P.p.source[i]);
        message(s, 6000);
        strcpy(P.source, P.p.source[i]);
        ask_otherwise();
        return 1;
    }
    return 0;
}

static void search(void)
{
    char what[60];
    P.searched = P.again = P.searching = 1;
    drop_ahead();
    if (!P.breaks) P.place = P.p.from;
    P.asked = P.id;
    P.season = P.p.season;
    P.video = P.p.video;
    kp_find_for(++P.search);
    snprintf(what, sizeof what, "%d %d %d", P.id, P.season, P.video);
    job_call(cinema->find_server, what, TAG_PLAY, P.search);
}

void play_title(const Item *it, int season, int video)
{
    if (P.asked) return;
    drop_ahead();
    P.live = 0;
    P.id = it->id;
    snprintf(P.title, sizeof P.title, "%s", it->title);
    recall();
    strcpy(P.source, P.c.source);
    P.anew = 0;
    ask(season, video);
}

void play_title_anew(const Item *it, int season, int video)
{
    if (P.asked) return;
    play_title(it, season, video);
    P.anew = 1;
}

/* A stream that isn't of a title. */
static void play_other(const char *title, const char *label, const char *kind, const char *url)
{
    drop_ahead();
    P.id = P.asked = P.breaks = P.again = 0;
    memset(P.skip, 0, sizeof P.skip);
    P.t.n = 0;
    snprintf(P.title, sizeof P.title, "%s", title);
    P.c = (Choice){ 0 };
    P.p = (Play){ .n = 1 };
    strcpy(P.p.label, label);
    strcpy(P.p.from_where[0].kind, kind);
    snprintf(P.p.from_where[0].url, sizeof P.p.from_where->url, "%s", url);
    start();
}

void play_trailer(const Item *it, const char *url)
{
    P.live = 0;
    play_other(it->title, T("Трейлер"), "trailer", url);
}

void play_channel(const char *title, const char *url)
{
    P.live = 1;
    play_other(title, T("Прямой эфир"), "channel", url);
}

static void play_episode(int season, int video)
{
    if (!video || P.asked) return;
    mark();
    video_stop();
    drop_subs();
    P.next_at = 0;
    P.list = -1;
    P.zone = 0;
    P.p.label[0] = 0;
    ask(season, video);
}

/* From the credits on, the one that's left counts as watched: else it's offered again, to go on in its credits. */
static void play_next(void)
{
    VideoInfo v = video_info();
    int credits = P.skip[CREDITS].from;
    if (P.p.next_video && !P.asked && v.duration > 0 && ((credits > 0 && v.position >= credits) || v.position >= v.duration / 20 * 19)) mark_it(1);
    play_episode(P.p.next_season, P.p.next_video);
}

int player_saving(void) { return P.marks > 0; }
int player_asked(void) { return P.asked; }
void player_forget(void)
{
    P.asked = P.searching = 0;
    kp_find_for(0);
}

void player_leave(void)
{
    if (!P.on) return;
    int told = mark();
    video_stop();
    drop_subs();
    player_forget();
    drop_ahead();
    P.on = 0;
    P.other = -1;
    P.next_at = P.back_at = 0;
    player_screen(0, told || !P.id);
}

/* (a search says its number, not the title's) */
int player_mine(const Result *r) { return r->tag == TAG_PLAY && P.asked && (P.searching ? r->b == P.search : r->a == P.asked && !r->b); }

/* Where the episode's intro and credits are. The series' number first, when the cinema doesn't tell it. */
static void ask_skips(void)
{
    char url[640], path[540];
    const char *other = getenv("KPUPPY_SKIPS"); /* (a stand-in, on a computer) */
    P.skips_asked = 1;
    if (!P.p.imdb[0] && P.imdb_of == P.id) strcpy(P.p.imdb, P.imdb);
    if (P.p.imdb[0]) {
        snprintf(url, sizeof url, "%s/segments?imdb_id=%s&season=%d&episode=%d", other ? other : "https://api.introdb.app", P.p.imdb, P.p.season, P.p.video);
        job_file(url, TAG_SKIPS, P.id, P.p.season * 10000 + P.p.video);
    } else if (P.imdb_of != P.id) {
        kp_imdb_address(&P.t.it, path, sizeof path);
        snprintf(url, sizeof url, "%s%s", other ? other : "https://v3-cinemeta.strem.io", path);
        job_file(url, TAG_NUMBER, P.id, 0);
    }
}

void player_take(Result *r)
{
    switch (r->tag) {
    case TAG_PLAY:
        if (!player_mine(r)) return;
        P.asked = 0;
        int searched = P.searching, again = P.again;
        P.searching = P.again = P.by_choice = 0;
        static Play p; /* (large) */
        if (!kp_play(r->body, P.season, P.video, &p)) {
            if (searched) {
                P.failed = 1;
                return;
            }
            if (again) {
                VideoInfo v = { 0 };
                if (!go_on(&v)) P.failed = 1;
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
        P.p = p;
        P.other = -1;
        if (again) P.p.from = P.place;
        else if (P.anew) P.other = P.p.from > 0 ? P.p.from * 1000 : -1, P.p.from = 0;
        else if (P.p.from > 0) P.other = 0;
        P.anew = 0;
        drop_ahead();
        kp_title(r->body, &P.t);
        start();
        if (settings.skips && P.p.season && !P.skips_asked) ask_skips();
        break;
    case TAG_NUMBER:
        if (!P.on || r->a != P.id) return;
        kp_imdb(r->status == 200 ? r->body : NULL, &P.t.it, P.imdb);
        say("skips: Cinemeta, status %d: %s", r->status, *P.imdb ? P.imdb : "not known");
        if (r->status == 200) P.imdb_of = P.id;
        if (*P.imdb) ask_skips();
        break;
    case TAG_SKIPS:
        if (!P.on || r->a != P.id || r->b != P.p.season * 10000 + P.p.video) return;
        kp_skips(r->status == 200 ? r->body : NULL, P.skip);
        say("skips: status %d, recap to %d, intro to %d, credits from %d s", r->status, P.skip[RECAP].to / 1000, P.skip[INTRO].to / 1000, P.skip[CREDITS].from / 1000);
        break;
    case TAG_AHEAD:
        if (r->status != 200 || !P.on || P.asked || r->a != P.id || r->a != P.ahead_asked || P.ahead) return;
        P.ahead = r->body;
        P.ahead_at = SDL_GetTicks();
        r->body = NULL;
        break;
    case TAG_MARK:
        P.marks--;
        say("mark: %.60s", r->body ? r->body : "no answer");
        mark_again(r);
        rows_stale();
        if (!P.on) title_refresh();
        break;
    case TAG_NAMES:
        if (r->b != P.names_serial || r->status != 200) return;
        free(P.names);
        P.names = strdup(r->body);
        if (P.inside) P.inside = P.p.voices = 0; /* player_tick() takes them once more, with these */
        break;
    case TAG_LOOK:
        if (r->b == P.look_serial) P.look_status = r->status;
        break;
    case TAG_SUBS:
        if (r->b != P.subs_serial) return;
        P.cue = r->status == 200 ? subs_read(r->body, &P.cues) : NULL;
        say("subtitles: status %d, %d lines", r->status, P.cues);
        if (!P.cues) message(T("Субтитры не загрузились"), 4000);
        break;
    }
}

/* ---- the panel ---- */

static int has_pill(int k)
{
    switch (k) {
    case VOICE: return P.p.voices > 1;
    case SUBS: return P.p.subs > 0;
    case QUALITY:
        for (int i = 1, first = (int)strcspn(P.p.from_where[0].kind, " "); i < P.p.n; i++) if (strncmp(P.p.from_where[i].kind, P.p.from_where[0].kind, (size_t)first)) return 1;
        return 0;
    case SOURCE: return P.p.sources > 1;
    case EPISODES: return P.t.n > 1;
    default: return P.p.next_video > 0;
    }
}

static int rows_n(int list)
{
    if (list == VOICE) return P.p.voices;
    if (list == SUBS) return P.p.subs + 1 + (P.subs >= 0); /* the first turns them off, the last is how they look */
    if (list == SOURCE) return P.p.sources;
    if (list == EPISODES) return P.t.n;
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

static int current_row(int list)
{
    if (list == VOICE) return P.voice;
    if (list == SUBS) return P.subs + 1;
    if (list == SOURCE) return P.p.source_now;
    if (list == STYLE) return -1;
    for (int k = 0; list == EPISODES && k < P.t.n; k++) if (P.t.ep[k].season == P.p.season && P.t.ep[k].number == P.p.video) return k;
    for (int k = 0; k < rows_n(QUALITY); k++) if (is_quality(P.address, quality_row(k))) return k;
    return 0;
}

static void open_list(int list)
{
    if (list != STYLE && !has_pill(list)) {
        if (list == VOICE || list == SUBS) message(list == VOICE ? T("Здесь одна озвучка") : T("Здесь нет субтитров"), 3000);
        return;
    }
    int n = rows_n(list);
    P.list = list;
    P.zone = 1;
    if (list != STYLE) P.pill = list;
    P.row = current_row(list);
    if (P.row < 0) P.row = 0;
    P.first = P.row - LIST_SEEN / 2;
    if (P.first > n - LIST_SEEN) P.first = n - LIST_SEEN;
    if (P.first < 0) P.first = 0;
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
    snprintf(s, sizeof s, T("%+.2f с"), P.c.delay / 1000.0);
    return s;
}

/* Left and right change a line of it, OK goes round. */
static void restyle(int way, int round)
{
    int *const what[] = { &settings.subs_size, &settings.subs_place, &settings.subs_back }, n[] = { 4, 4, 3 };
    if (P.row == DELAY) {
        P.c.delay += way * 250;
        if (P.c.delay > 60000 || P.c.delay < -60000) P.c.delay -= way * 250;
        remember();
        return;
    }
    int k = *what[P.row] + way;
    if (round) k %= n[P.row];
    if (k < 0 || k >= n[P.row]) return;
    *what[P.row] = k;
    settings_save();
}

static void choose(void)
{
    int list = P.list, was = current_row(list);
    if (list == STYLE) {
        restyle(1, 1);
        return;
    }
    if (list == SUBS && P.row > P.p.subs) {
        open_list(STYLE);
        return;
    }
    P.list = -1;
    if (P.row == was && !(list == SUBS && P.subs >= 0 && !P.cues)) return; /* (subtitles that didn't come: again) */
    if (list == VOICE) {
        P.voice = P.row;
        key_name(&P.p.voice[P.voice], P.c.voice, sizeof P.c.voice);
        if (P.inside) video_voice(P.voice);
        else if (P.p.apart) ask_otherwise();
        else play_again(P.address);
    } else if (list == SOURCE) {
        strcpy(P.c.source, P.p.source[P.row]);
        strcpy(P.source, P.c.source);
        P.gone = 0;
        ask_otherwise();
    } else if (list == SUBS) {
        take_subs(P.row - 1);
        strcpy(P.c.subs, "-");
        if (P.subs >= 0) key_name(&P.p.sub[P.subs], P.c.subs, sizeof P.c.subs);
    } else if (list == EPISODES) {
        play_episode(P.t.ep[P.row].season, P.t.ep[P.row].number);
        return;
    } else {
        P.below = 0;
        snprintf(P.c.quality, sizeof P.c.quality, "%s", quality_row(P.row));
        play_again(of_quality(P.c.quality));
    }
    remember();
}

/* The next season's first episode in the list, or this one's and the one before's. */
static void step_season(int way)
{
    int k = P.row;
    if (way > 0) while (k < P.t.n - 1 && P.t.ep[k].season == P.t.ep[P.row].season) k++;
    else if (k) for (k--; k && P.t.ep[k - 1].season == P.t.ep[k].season;) k--;
    strip_move(P.t.n, &P.row, &P.first, LIST_SEEN, k - P.row);
}

static void step_pill(int dx)
{
    int k = P.pill + dx;
    while (k >= 0 && k < PILLS && !has_pill(k)) k += dx;
    if (k >= 0 && k < PILLS) P.pill = k;
}

static void jump(const VideoInfo *v, int by)
{
    if (P.live || v->duration <= 0) return;
    int most = v->duration > 5000 ? v->duration - 5000 : 0;
    P.offer = P.other = -1;
    P.seek_to = (P.seek_to >= 0 ? P.seek_to : v->position) + by;
    if (P.seek_to > most) P.seek_to = most;
    if (P.seek_to < 0) P.seek_to = 0;
    P.seek_at = P.key_at;
}

/* A held key goes by minutes after the first ten steps. */
static void seek(const VideoInfo *v, int way)
{
    static Uint32 last;
    static int held;
    held = P.key_at - last < 300 ? held + 1 : 0;
    last = P.key_at;
    jump(v, way * (held < 10 ? 15000 : 60000));
}

/* F12 is a remote's one key for a pause and for going on (KPuppyActivity.java). */
int player_media_key(SDL_Keycode k)
{
    return k == SDLK_AUDIOPLAY || k == SDLK_F12 || k == SDLK_PAUSE || k == SDLK_AUDIOSTOP || k == SDLK_AUDIONEXT || k == SDLK_AUDIOPREV || k == SDLK_PAGEUP || k == SDLK_PAGEDOWN;
}

/* To where a finger is on the bar. */
static void seek_there(int x, int at_once)
{
    int to = (int)(fmaxf(0, fminf(1, (float)(x - LEFT) / (W - 2 * LEFT))) * (float)P.length), most = P.length > 5000 ? P.length - 5000 : 0;
    P.offer = P.other = -1;
    P.seek_to = to < most ? to : most;
    P.seek_at = P.key_at - (at_once ? 501 : 0);
    if (at_once) say("play: a finger's jump to %d s", P.seek_to / 1000);
}

/* Whether OK passes over the part of the episode it's in. */
static int offered(void) { return P.offer >= 0 && !P.zone && P.list < 0 && P.seek_to < 0 && (P.offer == CREDITS || SDL_GetTicks() - P.offer_at < OFFER_FOR); }

static void pass_over(void)
{
    if (P.offer == CREDITS) {
        play_next();
        return;
    }
    P.seek_to = P.offer == SKIPS ? P.other : P.skip[P.offer].to;
    if (P.offer == SKIPS) say("play: the other place to begin at, %d s", P.other / 1000);
    P.seek_at = P.key_at - 500; /* at once */
    P.offer = P.other = -1;
}

static void pause_or_go(const VideoInfo *v)
{
    if (v->state != VIDEO_PLAYING && v->state != VIDEO_PAUSED) return;
    video_pause(v->state == VIDEO_PLAYING);
    if (v->state == VIDEO_PLAYING) mark();
}

static void media_key(SDL_Keycode k, const VideoInfo *v)
{
    if (k == SDLK_AUDIOSTOP) player_leave();
    else if (P.asked) return;
    else if ((k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) && P.live) grid_next_channel(k == SDLK_PAGEUP ? 1 : -1);
    else if (k == SDLK_PAGEUP) play_next();
    else if (k == SDLK_PAGEDOWN) play_episode(P.p.before_season, P.p.before_video);
    else if (P.next_at) {
        if (k == SDLK_AUDIOPLAY || k == SDLK_F12) play_next();
    } else if (k == SDLK_AUDIONEXT || k == SDLK_AUDIOPREV) seek(v, k == SDLK_AUDIONEXT ? 1 : -1);
    else if (k == SDLK_F12) pause_or_go(v);
    else if (v->state == (k == SDLK_PAUSE ? VIDEO_PLAYING : VIDEO_PAUSED)) {
        video_pause(k == SDLK_PAUSE);
        if (k == SDLK_PAUSE) mark();
    }
}

void player_pause(void)
{
    VideoInfo v = video_info();
    if (P.on && v.state != VIDEO_PAUSED) video_pause(1), mark();
}

void player_key(SDL_Keycode k)
{
    VideoInfo v = video_info();
    P.key_at = SDL_GetTicks();
    if (player_media_key(k)) {
        media_key(k, &v);
        return;
    }
    if (P.next_at) { /* between two episodes */
        if (k == SDLK_RETURN) play_next();
        else if (k == SDLK_ESCAPE) player_leave();
        return;
    }
    if (P.asked || P.back_at || P.failed || v.state == VIDEO_FAILED) {
        if (k == SDLK_ESCAPE) player_leave();
        else if (k == SDLK_RETURN && !P.asked && !P.back_at) { /* once more */
            if (!P.breaks) P.place = P.p.from;
            P.breaks = P.searched = 0;
            resume();
        }
        return;
    }
    if (P.live && (k == SDLK_UP || k == SDLK_DOWN)) {
        grid_next_channel(k == SDLK_UP ? 1 : -1);
    } else if (k == SDLK_v || k == SDLK_s || k == SDLK_y) {
        int list = k == SDLK_v ? VOICE : k == SDLK_s ? SUBS : QUALITY;
        if (P.list == list) P.list = -1;
        else open_list(list);
    } else if (P.list >= 0) {
        if (k == SDLK_ESCAPE && P.list == STYLE) open_list(SUBS); /* back to where it was opened from */
        else if (k == SDLK_ESCAPE) P.list = -1;
        else if (k == SDLK_RETURN) choose();
        else if (k == SDLK_LEFT || k == SDLK_RIGHT) {
            if (P.list == STYLE) restyle(k == SDLK_LEFT ? -1 : 1, 0);
            if (P.list == EPISODES) step_season(k == SDLK_LEFT ? -1 : 1);
        } else strip_move(rows_n(P.list), &P.row, &P.first, LIST_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
    } else if (P.zone) {
        if (k == SDLK_UP || k == SDLK_ESCAPE) P.zone = 0;
        else if (k == SDLK_LEFT || k == SDLK_RIGHT) step_pill(k == SDLK_LEFT ? -1 : 1);
        else if (k == SDLK_RETURN && P.pill == NEXT) play_next();
        else if (k == SDLK_RETURN) open_list(P.pill);
    } else if (k == SDLK_ESCAPE) {
        player_leave();
    } else if (k == SDLK_DOWN) {
        P.pill = -1;
        step_pill(1);
        P.zone = P.pill >= 0;
    } else if (k == SDLK_RETURN && offered()) {
        pass_over();
    } else if (k == SDLK_RETURN && (v.state == VIDEO_PLAYING || v.state == VIDEO_PAUSED)) {
        pause_or_go(&v);
    } else if (k == SDLK_LEFT || k == SDLK_RIGHT) {
        seek(&v, k == SDLK_LEFT ? -1 : 1);
    }
}

/* A tap at a side of the film: two of them jump by 10 s, each one more by as much again. One alone waits a little till it's that. */
static void tap_side(const VideoInfo *v, int side)
{
    enum { TWO = 300, MORE = 700 };
    Uint32 now = SDL_GetTicks();
    int more = P.tap_side == side && P.jump_at && now - P.jump_at < MORE;
    if (!more && !(P.tap_at && P.tap_side == side)) {
        P.tap_side = side;
        P.tap_at = now;
        P.jump_at = 0;
        return;
    }
    P.jumped = more ? P.jumped + 10 : 10;
    P.tap_at = 0;
    P.jump_at = P.key_at = now;
    jump(v, side * 10000);
    say("play: %d s by taps", side * P.jumped);
}

/* A finger up or down the film: the light at the left, the sound at the right. */
static void turn(int loud, float by, int end)
{
    if (loud && P.cast && video_casts() == CASTS_BY_AIRPLAY) { /* the system's level moves, but a TV needn't follow it: an LG doesn't */
        if (end) message(T("Громкость меняется пультом телевизора"), 3000);
        return;
    }
    if (!P.level_at || P.loud != loud || SDL_GetTicks() - P.level_at > 600) P.level = platform_level(loud, -1);
    if (P.level < 0) return;
    P.loud = loud;
    P.level = fmaxf(0, fminf(1, P.level + by));
    P.level_at = SDL_GetTicks();
    platform_level(loud, P.level);
    if (end) say("level: %s %.2f", loud ? "sound" : "light", P.level);
}

static int in_the_way(const VideoInfo *v) { return P.next_at || P.asked || P.back_at || P.failed || v->state == VIDEO_FAILED; }

/* A tap shows what's over the film and hides it, the button in the middle pauses, and the bar goes where the finger is. */
void player_finger(Uint32 type, int x, int y)
{
    static int from_x, from_y, last_y, was, moved, seeking, turning;
    VideoInfo v = video_info();
    Uint32 now = SDL_GetTicks();
    Uint32 key_was = P.key_at;
    int busy = in_the_way(&v), up = type == SDL_FINGERUP;
    if (type == SDL_FINGERDOWN) {
        from_x = x, from_y = last_y = y;
        moved = turning = 0;
        was = P.bar > 0.5f;
        seeking = was && !busy && !P.live && P.length > 0 && P.list < 0 && y > 820 + LOW && y < 950 + LOW;
    }
    if (abs(x - from_x) > 24 || abs(y - from_y) > 24) moved = 1;
    if (seeking) {
        P.key_at = now;
        P.zone = 0;
        if (!up || P.seek_at || P.seek_to < 0) seek_there(x, up);
        return;
    }
    if (P.list >= 0 && moved) {
        P.key_at = now;
        roll(&P.first, &P.row, rows_n(P.list), LIST_SEEN, (float)(last_y - y) / ROW_H);
        last_y = y;
        return;
    }
    if (moved && !turning) turning = busy || P.list >= 0 || abs(y - from_y) < abs(x - from_x) || from_y < 60 || from_y > H - 60 ? -1 : 1; /* (the edges are the system's) */
    if (turning > 0) turn(from_x > W / 2, (float)(last_y - y) / 800, up);
    last_y = y;
    if (!up || moved) return;
    if (x < BACK_W && y < BACK_H && (was || busy)) {
        player_key(SDLK_ESCAPE);
    } else if ((was || busy) && video_casts() && x > P.cast_x - 20 && y < BACK_H) {
        P.key_at = now;
        video_cast();
    } else if (busy) {
        player_key(SDLK_RETURN);
    } else if (P.list >= 0) {
        if (player_point(x, y)) player_key(SDLK_RETURN);
        else P.list = -1;
    } else if (offered() && x > W - LEFT - 620 && y > (TALL ? 620 : 690) + LOW && y < 1010 + DOWN) {
        player_key(SDLK_RETURN);
    } else if (was && player_point(x, y) && P.zone) {
        player_key(SDLK_RETURN);
    } else if (was && abs(x - W / 2) < PAUSE_R + 30 && abs(y - (int)PAUSE_Y) < PAUSE_R + 30) {
        pause_or_go(&v);
    } else if (!P.live && P.length > 0 && abs(x - W / 2) > W / 6) {
        P.key_at = key_was;
        tap_side(&v, x < W / 2 ? -1 : 1);
    } else {
        P.key_at = was ? now - 60000 : now;
    }
}

int player_point(int x, int y)
{
    P.key_at = SDL_GetTicks();
    if (P.next_at || P.asked || P.back_at) return 1;
    for (int i = P.hits - 1; i >= 0; i--) {
        if (x < P.hit[i].x || x >= P.hit[i].x + P.hit[i].w || y < P.hit[i].y || y >= P.hit[i].y + P.hit[i].h) continue;
        if (P.hit[i].list < 0 && P.list >= 0) return 0; /* under the list */
        if (P.hit[i].list >= 0) P.row = P.hit[i].k;
        else P.zone = 1, P.pill = P.hit[i].k;
        return 1;
    }
    if (P.list >= 0) return 0;
    P.zone = 0;
    return 1; /* the film itself: a pause */
}

/* ---- time ---- */

static void take_voices(const VideoInfo *v)
{
    int lines = 0, was = P.voice;
    const char *line = P.names ? P.names : "";
    for (const char *c = line; *c; c++) lines += *c == '\n';
    if (lines != v->voices) line = ""; /* the server left some out: whose they are isn't known */
    P.inside = 1;
    P.p.voices = v->voices;
    for (int i = 0; i < v->voices; i++) {
        Track *t = &P.p.voice[i];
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
    P.voice = chosen(P.p.voice, P.p.voices, P.c.voice, in_language(P.p.voice, P.p.voices, settings.voice, 0));
    say("play: %d voices in the stream, the %d. of them, %s", P.p.voices, P.voice + 1, P.p.voice[P.voice].name);
    if (P.voice != was) video_voice(P.voice);
}

void player_tick(Uint32 now, const VideoInfo *v)
{
    if (P.tap_at && now - P.tap_at > 300) { /* there was no second */
        P.tap_at = 0;
        P.key_at = P.bar > 0.5f ? now - 60000 : now;
        moving = 1;
    }
    if (P.asked) {
        if (!P.ahead || P.searching) return;
        Result r = { .tag = TAG_PLAY, .a = P.asked, .status = 200, .body = P.ahead };
        P.ahead = NULL;
        say("play: the cinema was asked ahead");
        player_take(&r);
        free(r.body);
        return;
    }
    if (P.next_at) {
        if ((Sint32)(now - P.next_at) >= 0) play_next();
        return;
    }
    if (P.back_at) {
        if ((Sint32)(now - P.back_at) >= 0) resume();
        return;
    }
    if (P.failed) return;
    if (v->cast[0] && !P.cast) { /* what plays here may not play there: all addresses are tried anew */
        P.tried_at = now;
        P.first_address = P.address;
        look_anew();
    }
    P.cast = v->cast[0] != 0;
    if (P.cast && !v->shown && v->position > 0) P.p.from = v->position / 1000; /* where it was sent there from */
    /* a stream may stop coming and say nothing, at its very end too */
    int still = (int)(now - P.moved_at);
    if (v->state != VIDEO_PLAYING || !v->shown || P.seek_to >= 0 || v->position != P.position) {
        if (still > 2000) P.slow += still, P.slow_at = now;
        else if (now - P.slow_at > SMOOTH) P.slow = 0;
        P.moved_at = now;
        still = 0;
    }
    P.position = v->position;
    int at_end = P.length > 0 && v->position > P.length - 20000, ended = v->state == VIDEO_ENDED || (at_end && now - P.moved_at > 8000);
    if (!ended && ((v->state == VIDEO_FAILED && v->shown) || now - P.moved_at > STEADY)) {
        if (!go_on(v)) P.failed = 1;
        return;
    }
    if (!at_end && still > 2000 && P.slow + still > SLOW) {
        int was = P.below;
        go_lower();
        int lower = P.below != was ? no_better(P.below, T("Видео не успевает загружаться, качество теперь %s")) : -1;
        P.slow = 0; /* (there may be nothing lower) */
        if (lower >= 0) {
            say("play: stood still for too long at %d s", v->position / 1000);
            play_again(lower);
            return;
        }
    }
    if (!P.steady && v->shown && P.moved_at == now && v->state == VIDEO_PLAYING && now - P.slow_at > STEADY) {
        P.steady = 1;
        P.breaks = P.searched = 0;
        if (P.live) grid_channel_stays();
    }
    int in = -1;
    for (int i = 0; i < SKIPS && v->shown && P.seek_to < 0; i++)
        if (v->position >= P.skip[i].from && v->position < P.skip[i].to - (i == CREDITS ? 2000 : PIECE) && (i != CREDITS || P.p.next_video)) in = i;
    if (P.other >= 0 && P.offer == SKIPS && now - P.offer_at >= OFFER_FOR) P.other = -1; /* offered once, at the start */
    if (in >= 0) P.other = -1; /* (a part to pass over comes first, and then it's late for this) */
    if (in < 0 && P.other >= 0 && v->shown && P.seek_to < 0) in = SKIPS; /* (not one of the parts: the other place to begin at) */
    if (in != P.offer) P.offer = in, P.offer_at = now, moving = 1;
    if (P.seek_to >= 0 && P.seek_at && now - P.seek_at > 500) {
        video_seek(P.seek_to);
        P.seek_at = P.slow = 0; /* (each jump has to load) */
        P.key_at = now;
    } else if (P.seek_to >= 0 && !P.seek_at && (abs(v->position - P.seek_to) < PIECE || now - P.key_at > 6000)) {
        P.seek_to = -1;
    }
    if (v->duration > 0) P.length = v->duration;
    if (!P.p.voices && P.id && v->shown && v->voices > 1) take_voices(v);
    if (v->position / 1000 - P.mark_at > 60) mark();
    if (P.id && P.p.next_video && !P.ahead_asked && v->shown && P.length > 0 && v->position > (P.skip[CREDITS].to ? P.skip[CREDITS].from : P.length - 60000) - 15000) {
        P.ahead_asked = P.id;
        cinema->ask_files(P.id, P.source, P.c.voice, TAG_AHEAD, P.id, 0);
    }
    if (P.cues) {
        /* the TV tells the position now and then, the words change in between */
        int ms = v->position, since = (int)(now - v->at);
        char say_now[sizeof P.said];
        if (v->state == VIDEO_PLAYING && !v->buffering && since > 0) ms += since < 1500 ? since : 1500;
        subs_at(P.cue, P.cues, ms - P.p.sub[P.subs].shift - P.c.delay, say_now, sizeof say_now);
        if (strcmp(say_now, P.said)) {
            strcpy(P.said, say_now);
            moving = 1;
        }
    }
    if (v->state == VIDEO_FAILED && !v->shown) {
        if (!P.looked) job_call(stream_look, P.p.from_where[P.address].url, TAG_LOOK, P.look_serial);
        P.looked = 1;
        /* 4K is the last of them, and what's lower comes after it. A source's files may each take long to fail */
        int next = P.p.n ? (P.address + 1) % P.p.n : 0, more = P.p.n && next != P.first_address && now - P.tried_at < TRY_FOR * (P.p.sources > 1 ? 4 : 1);
        if (more) play_address(next);
        if (P.live && now - P.tried_at < CHANNEL_FOR) {
            if (!P.again_at) P.again_at = now + 2000;
            else if ((Sint32)(now - P.again_at) >= 0) P.again_at = 0, play_address(0);
        } else if (P.look_status >= 0 && !more) { /* no address is left, and it's known why */
            int refused = P.look_status == 403, silent = !P.look_status || P.look_status >= 500, gone = P.look_status == 404 || P.look_status == 410;
            if (cinema->find_server && P.id && !P.searched && (refused || (silent && !P.breaks))) search();
            else if (!P.breaks && next_source()) return;
            else if (!P.breaks || gone || P.live || !go_on(v)) P.failed = 1;
        }
    } else if (ended) {
        if (!P.p.next_video) {
            player_leave();
            return;
        }
        mark();
        P.list = -1;
        P.zone = 0;
        P.next_at = now + NEXT_AFTER;
    }
}

void player_update(float dt, const VideoInfo *v)
{
    Uint32 quiet = SDL_GetTicks() - P.key_at;
    if (P.zone && P.list < 0 && quiet > 8000) P.zone = 0;
    int bar = v->state != VIDEO_PLAYING || !v->shown || P.seek_to >= 0 || P.list >= 0 || v->cast[0] || quiet < (P.zone ? 8000 : 4000);
    if (offered()) moving = 1; /* till it goes */
    fade(&P.bar, (float)bar, 0.25f, dt);
    fade(&P.list_in, (float)(P.list >= 0), 0.15f, dt);
}

/* ---- drawing ---- */

static void hit(float x, float y, float w, float h, int list, int k)
{
    if (P.hits < (int)(sizeof P.hit / sizeof *P.hit)) {
        P.hit[P.hits].x = x, P.hit[P.hits].y = y, P.hit[P.hits].w = w, P.hit[P.hits].h = h;
        P.hit[P.hits].list = list, P.hit[P.hits++].k = k;
    }
}

/* White with a dark rim or on a dark ground, from the foot up. */
static void draw_subs(const char *said, float foot)
{
    char s[sizeof P.said], cut[8][300], *line[8];
    int n = 0, px = sizes[settings.subs_size], step = px * 13 / 10;
    snprintf(s, sizeof s, "%s", said);
    for (char *at = s, *next; at && n < 8; at = next) {
        if ((next = strchr(at, '\n'))) *next++ = 0;
        /* one too long for the screen goes on in the next line, rather than lose its end */
        for (const char *rest = at; *rest && n < 8; n++) {
            if (text_w(U.semi, px, rest) <= SUBS_W) {
                line[n++] = (char *)rest;
                break;
            }
            rest = text_wrap(U.semi, (float)px, SUBS_W, rest, cut[n], sizeof cut[n], 0);
            line[n] = cut[n];
        }
    }
    for (int i = 0; i < n; i++) {
        float y = foot - (n - 1 - i) * step;
        int w = settings.subs_back ? text_w(U.semi, px, line[i]) : 0;
        if (w > SUBS_W) w = SUBS_W;
        if (w) r_shape((W - w) / 2.0f - 18, y - step / 2.0f, w + 36, step, 8, 0, 0, 0, settings.subs_back == 1 ? 150 : 255, 0, 1, 1);
        for (int k = 0; k < 8 && !w; k++) put_grey(U.semi, px, line[i], W / 2.0f + 3 * cosf(k * 0.7854f), y + 3 * sinf(k * 0.7854f), SUBS_W, 1, 0.8f, 0);
        put(U.semi, px, line[i], W / 2.0f, y, SUBS_W, 1, 1);
    }
}

static void pill_text(int k, char *s, size_t cap)
{
    const char *kind = P.p.from_where[P.address].kind;
    if (k == VOICE) snprintf(s, cap, T("Озвучка: %s"), P.p.voice[P.voice].name);
    else if (k == SUBS) snprintf(s, cap, T("Субтитры: %s"), P.subs < 0 ? T("выключены") : P.p.sub[P.subs].name);
    else if (k == SOURCE) snprintf(s, cap, T("Источник: %s"), P.p.source[P.p.source_now]);
    else if (k == QUALITY) snprintf(s, cap, T("Качество: %.*s"), (int)strcspn(kind, " "), kind);
    else snprintf(s, cap, "%s", k == EPISODES ? T("Серии") : T("Следующая серия"));
}

/* A line of the lists: its name and what's said beside it. */
static void row_text(int list, int k, char *name, char *more, size_t cap)
{
    const Track *t = list == VOICE ? &P.p.voice[k] : list == SUBS && k && k <= P.p.subs ? &P.p.sub[k - 1] : NULL;
    *more = 0;
    if (t) {
        snprintf(name, cap, "%s", t->name);
        snprintf(more, cap, "%s", t->more);
    } else if (list == SUBS) {
        snprintf(name, cap, "%s", k ? T("Вид и задержка") : T("Выключить"));
    } else if (list == STYLE) {
        snprintf(name, cap, "%s", style_name(k));
        snprintf(more, cap, k == P.row ? "‹  %s  ›" : "%s", style_now(k));
    } else if (list == EPISODES) {
        const Episode *e = &P.t.ep[k];
        if (*e->title) snprintf(name, cap, "%d. %s", e->number, e->title);
        else snprintf(name, cap, T("Серия %d"), e->number);
        if (e->season) snprintf(more, cap, T("Сезон %d"), e->season);
    } else {
        snprintf(name, cap, "%s", list == SOURCE ? P.p.source[k] : quality_row(k));
    }
}

static void draw_list(float x, float a)
{
    static int list; /* it's still seen as it goes */
    if (P.list >= 0) list = P.list;
    if (a <= 0) return;
    int n = rows_n(list), shown = n < LIST_SEEN ? n : LIST_SEEN, now = current_row(list);
    float h = shown * ROW_H + 40, y = PILL_Y - 24 - h + 16 * (1 - a);
    if (x > W - LEFT - LIST_W) x = W - LEFT - LIST_W;
    r_shape(x, y, LIST_W, h, 40, 26, 26, 31, (Uint8)(254 * a), 0, 1, 1);
    for (int k = P.first; k < n && k < P.first + shown; k++) {
        char name[200], more[200];
        row_text(list, k, name, more, sizeof name);
        float ry = y + 20 + (k - P.first) * ROW_H, mid = ry + ROW_H / 2.0f;
        int on = k == P.row, ink = on ? 20 : 255;
        if (on) r_shape(x + 20, ry + 2, LIST_W - 40, ROW_H - 4, 22, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
        if (k == now) put_grey(U.bold, 28, "✓", x + 54, mid, 0, 1, a, ink);
        int w = put_grey(U.semi, 28, name, x + 82, mid, !*more ? LIST_W - 160 : list == EPISODES ? LIST_W - 300 : 330, 0, a, ink);
        if (*more) put_grey(U.medium, 24, more, x + LIST_W - 44, mid, LIST_W - 82 - w - 74, 2, a * 0.65f, ink);
        if (P.list >= 0) hit(x + 20, ry, LIST_W - 40, ROW_H, list, k);
    }
    /* there's more that way */
    if (P.first > 0) put(U.bold, 24, "⌃", x + LIST_W / 2.0f, y + 12, 0, 1, a * 0.6f);
    if (P.first + shown < n) put(U.bold, 24, "⌄", x + LIST_W / 2.0f, y + h - 12, 0, 1, a * 0.6f);
}

/* Leads to the list of other screens, and says which one the film is on. */
static void draw_cast(const VideoInfo *v, float a)
{
    const char *s = v->cast[0] ? v->cast : T("На телевизор");
    int w = text_w(U.semi, 27, s), on = v->cast[0] != 0;
    const int most = TALL ? 380 : 500;
    if (w > most) w = most;
    static Tex *icon;
    if (!icon) icon = gfx_icon(video_casts() == CASTS_BY_AIRPLAY ? ICON_AIRPLAY : ICON_CAST, 40);
    P.cast_x = W - 48 - w - 104;
    r_shape(P.cast_x, 48, w + 104, 64, 32, on ? 255 : 40, on ? 255 : 40, on ? 255 : 46, (Uint8)((on ? 245 : 190) * a), 0, 1, 1);
    put_grey(U.semi, 27, s, P.cast_x + 76 + w / 2.0f, 80, most, 1, a, on ? 20 : 255);
    if (icon) r_image(icon, P.cast_x + 24, 60, 40, 40, on ? 20 : 255, on ? 20 : 255, on ? 20 : 255, (Uint8)(255 * a), 0);
}

/* What a finger has in place of keys. */
static void draw_buttons(const VideoInfo *v, float a)
{
    float x = W / 2.0f, y = PAUSE_Y;
    draw_back(a);
    if (video_casts()) draw_cast(v, a);
    if (!v->shown || v->buffering || P.list >= 0) return;
    r_shape(x - PAUSE_R, y - PAUSE_R, 2 * PAUSE_R, 2 * PAUSE_R, PAUSE_R, 20, 20, 24, (Uint8)(170 * a), 0, 1, 1);
    if (v->state == VIDEO_PAUSED) put(U.bold, 76, "▶", x + 5, y, 0, 1, a);
    else for (int i = -1; i < 2; i += 2) r_shape(x + i * 17 - 8, y - 30, 16, 60, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
}

/* How bright or how loud it is now, and how far the taps have jumped. */
static void draw_gestures(void)
{
    static Tex *icon[2];
    Uint32 now = SDL_GetTicks();
    float gone = (float)(now - P.level_at), x = W / 2.0f - 210, a = fminf(1, (1100 - gone) / 250);
    if (P.level_at && a > 0) {
        Tex **t = &icon[P.loud];
        if (!*t) *t = gfx_icon(P.loud ? ICON_SOUND : ICON_BRIGHTNESS, 40);
        r_shape(x, 60, 420, 76, 38, 30, 30, 34, (Uint8)(225 * a), 0, 1, 1);
        if (*t) r_image(*t, x + 28, 78, 40, 40, 255, 255, 255, (Uint8)(255 * a), 0);
        r_shape(x + 92, 93, 290, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
        if (P.level > 0) r_shape(x + 92, 93, fmaxf(10, 290 * P.level), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
        moving = 1;
    }
    a = fminf(1, (900 - (float)(now - P.jump_at)) / 250);
    if (P.jump_at && a > 0) {
        char s[40];
        x = W / 2.0f + (float)P.tap_side * W / 3;
        snprintf(s, sizeof s, T("%+d с"), P.tap_side * P.jumped);
        r_shape(x - 100, CENTRE - 48, 200, 96, 48, 20, 20, 24, (Uint8)(190 * a), 0, 1, 1);
        put(U.bold, 42, s, x, CENTRE, 0, 1, a);
        moving = 1;
    }
}

/* The width of the key's colour on a pill that a key of the remote opens: red the voices, green the subtitles, yellow the qualities. */
static int dot(int k) { return platform_colours && !U.touch && (k == VOICE || k == SUBS || k == QUALITY) ? 28 : 0; }

static void draw_pills(float a)
{
    float x = LEFT, list_x = LEFT;
    /* sideways a phone has five of them to show in one row */
    const int tight = DOWN < 0, px = tight ? 24 : 27, pad = tight ? 44 : 60, gap = tight ? 12 : 18;
    int most = PILL_MOST, all = 0;
    do {
        if (all) most -= tight ? 20 : 110;
        all = 0;
        for (int k = 0; k < PILLS; k++) {
            char s[180];
            if (!has_pill(k)) continue;
            pill_text(k, s, sizeof s);
            int w = text_w(U.semi, px, s);
            all += (w < most ? w : most) + pad + gap + dot(k);
        }
    } while (all > ROOM && !TALL && most > (tight ? 100 : 240)); /* what's too long gives way: on a TV once */
    float y = PILL_Y;
    for (int k = 0; k < PILLS; k++) {
        char s[180];
        if (!has_pill(k)) continue;
        pill_text(k, s, sizeof s);
        int on = P.zone && P.pill == k, w = text_w(U.semi, px, s);
        if (w > most) w = most;
        w += dot(k);
        if (TALL && x > LEFT && x + w + pad > W - LEFT) x = LEFT, y += PILL_H + 14;
        r_shape(x, y, w + pad, PILL_H, PILL_H / 2.0f, on ? 255 : 90, on ? 255 : 90, on ? 255 : 100, (Uint8)((on ? 245 : 120) * a), 0, 1, 1);
        if (dot(k)) r_shape(x + 26, y + PILL_H / 2.0f - 8, 16, 16, 8, k == SUBS ? 52 : 232, k == VOICE ? 60 : k == SUBS ? 180 : 190, k == SUBS ? 84 : k == VOICE ? 60 : 40, (Uint8)(255 * a), 0, 1, 1);
        put_grey(U.semi, px, s, x + pad / 2.0f + dot(k) + (w - dot(k)) / 2.0f, y + PILL_H / 2.0f, most, 1, a, on ? 20 : 255);
        if (P.bar > 0.5f) hit(x, y, w + pad, PILL_H, -1, k);
        if (P.pill == k) list_x = x;
        x += w + pad + gap;
    }
    draw_list(list_x, P.list_in * a);
    int lift = (int)y - PILL_Y; /* what's over them makes room for their rows, from the next frame on */
    if (lift != P.lift) moving = 1;
    P.lift = lift;
}

void player_draw(const VideoInfo *v)
{
    float a = P.bar;
    char s[200];
    P.hits = 0;
    if (!TALL || P.live) P.lift = 0;
    if (U.finger && (P.next_at || P.asked || P.back_at || P.failed)) {
        draw_back(1);
        if (video_casts()) draw_cast(v, 1);
    }
    if (P.next_at) {
        int left = (int)(P.next_at - SDL_GetTicks()) / 1000 + 1;
        put(U.bold, 48, P.title, W / 2.0f, 440 + MIDDLE, TALL ? ROOM : W - 420, 1, 1);
        snprintf(s, sizeof s, T("Следующая серия через %d"), left > 0 ? left : 1);
        put_middle(U.semi, 36, s, 520 + MIDDLE, 0, 0.9f);
        put_middle(U.medium, 28, U.touch ? T("Коснись экрана, чтобы включить её сразу.") : T("OK включит её сразу, Назад закроет плеер."), 590 + MIDDLE, 0, 0.6f);
        return;
    }
    if (P.back_at || (P.asked && P.again)) {
        char server[80] = "";
        if (P.searching) kp_finding(server, sizeof server);
        if (*server) snprintf(s, sizeof s, T("Сервер не отдаёт видео. Пробую «%s»"), server);
        else snprintf(s, sizeof s, "%s", P.searching ? T("Сервер не отдаёт видео. Ищу другой") : T("Видео прервалось. Продолжу с того же места"));
        put(U.bold, 48, P.title, W / 2.0f, 440 + MIDDLE, TALL ? ROOM : W - 420, 1, 1);
        draw_spinner(W / 2.0f, 540 + MIDDLE, 34, 1);
        if (!P.by_choice) put_middle(U.medium, 30, s, 640 + MIDDLE, W - 420, 0.8f);
        return;
    }
    if (P.live && !v->shown && SDL_GetTicks() - P.tried_at < CHANNEL_FOR) {
        if (SDL_GetTicks() - P.tried_at > 6000) put_middle(U.medium, 30, T("Канал запускается, это может занять до минуты"), 640 + MIDDLE, 0, 0.7f);
    } else if (P.failed && !P.asked) {
        put_middle(U.bold, 48, P.breaks ? T("Видео прервалось") : T("Видео не запустилось"), 440 + MIDDLE, 0, 1);
        /* the TV says the same of a file that isn't there and of one it can't play */
        if (P.look_status == 403) snprintf(s, sizeof s, "%s", P.searched ? T("Ни один сервер Кинопаба не отдал видео (403). Если включён VPN, проверь его.") : T("Сервер не отдал видео (403). Если включён VPN, проверь его."));
        else if (P.look_status == 404 || P.look_status == 410) snprintf(s, sizeof s, T("Этого файла сейчас нет на сервере (%d)"), P.look_status);
        else snprintf(s, sizeof s, "%s", v->error[0] ? v->error : T("Нет связи с сервером"));
        float more = put_middle(U.medium, 30, s, 520 + MIDDLE, W - 420, 0.8f);
        put_middle(U.medium, 28, U.touch ? T("Коснись экрана, чтобы попробовать ещё раз.") : T("OK попробует ещё раз. Жёлтая кнопка или 0 покажет журнал."), 600 + MIDDLE + more, 0, 0.6f);
        return;
    }
    if (!v->shown || v->buffering) draw_spinner(W / 2.0f, CENTRE, 34, 1);
    static Tex *scrim;
    if (!scrim) scrim = gfx_gradient(1, 0, 0.86f);
    if (a > 0) r_image(scrim, (float)-U.side, 520 + LOW, W + 2 * U.side, H - 520 - LOW, 255, 255, 255, (Uint8)(255 * a), 0);
    if (v->shown && (P.said[0] || P.list == STYLE)) { /* with a line to look at while they're being changed */
        float foot = 990 + LOW - (P.list == STYLE ? 390 : 310) * a, up = places[settings.subs_place];
        if (TALL) foot = CENTRE + W * 9 / 32.0f + 160, up = 0; /* right below the film, which has bars there */
        draw_subs(P.said[0] ? P.said : T("Так выглядят субтитры"), fmaxf(foot - up, 200));
    }
    if (offered()) {
        char from[60], at[24];
        clock_text(at, sizeof at, P.other > 0 ? P.other : 0);
        snprintf(from, sizeof from, T("Продолжить с %s"), at);
        const char *what = P.offer == SKIPS ? (P.other > 0 ? from : T("Смотреть с начала")) : P.offer == CREDITS ? T("Следующая серия") : P.offer == INTRO ? T("Пропустить заставку") : T("Пропустить пересказ");
        float w = text_w(U.semi, 30, what) + 76.0f, x = W - LEFT - w, y = 930 + LOW - (TALL ? 296 : 230) * a;
        r_shape(x, y, w, 72, 36, 255, 255, 255, 245, 0, 1, 1);
        put_grey(U.semi, 30, what, x + w / 2, y + 36, 0, 1, 1, 20);
    }
    draw_gestures();
    if (v->cast[0] && P.list < 0) {
        snprintf(s, sizeof s, T("Фильм идёт на экране «%s»"), v->cast);
        float more = put_middle(U.semi, 34, s, CENTRE - (TALL ? 260 : 190), W - 420, 1);
        if (P.subs >= 0) put_middle(U.medium, 28, T("Субтитры видны только здесь"), CENTRE - (TALL ? 206 : 136) + more, W - 420, 0.7f);
    }
    if (a <= 0) return;
    if (U.finger && !P.asked) draw_buttons(v, a);
    put(U.medium, 28, P.p.label, LEFT, 754 + LOW, TALL ? ROOM : W - 420, 0, a * 0.8f);
    put(U.bold, 46, P.title, LEFT, 806 + LOW, TALL ? ROOM : W - 420, 0, a);
    if (P.asked) return;
    if (P.live) {
        if (v->state == VIDEO_PAUSED) put(U.semi, 26, T("Пауза"), LEFT, 868 + LOW, 0, 0, a);
        return;
    }
    const int BAR = 868 + LOW, TIMES = 916 + LOW;
    int at = now_at(v);
    float part = P.length > 0 ? fminf(1, (float)at / P.length) : 0, x = LEFT, w = W - 2 * LEFT;
    r_shape(x, BAR, w, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
    if (part > 0) r_shape(x, BAR, fmaxf(10, w * part), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    if (!P.zone) r_shape(x + w * part - 13, BAR - 8, 26, 26, 13, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    clock_text(s, sizeof s, at);
    put(U.semi, 26, s, x, TIMES, 0, 0, a);
    if (P.length > 0) {
        clock_text(s, sizeof s, P.length);
        int length = put(U.semi, 26, s, x + w, TIMES, 0, 2, a * 0.8f);
        time_t end = time(NULL) + (P.length - at) / 1000;
        struct tm tm;
        if (localtime_r(&end, &tm)) {
            snprintf(s, sizeof s, T("до %d:%02d"), tm.tm_hour, tm.tm_min);
            put(U.medium, 26, s, x + w - length - 24, TIMES, 0, 2, a * 0.6f);
        }
    }
    if (v->state == VIDEO_PAUSED) put(U.semi, 26, T("Пауза"), W / 2.0f, TIMES, 0, 1, a);
    draw_pills(a);
}

void player_init(const char *data_dir) { snprintf(P.file, sizeof P.file, "%s/choices.json", data_dir); }
