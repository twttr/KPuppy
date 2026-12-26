/* See player.h. */
#include "player.h"
#include "cJSON.h"
#include "grid.h"
#include "log.h"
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

enum { TAG_PLAY = TAG_PLAYER, TAG_MARK, TAG_SUBS, TAG_LOOK };
enum { VOICE, SUBS, QUALITY, NEXT, PILLS };
enum { LIST_SEEN = 8, ROW_H = 66, LIST_W = 760, PILL_H = 62, PILL_Y = 974, PILL_MOST = 440 };
enum { TRY_FOR = 20000, CHANNEL_FOR = 70000 }; /* ms: no other address is tried after that; a channel, which KinoPub may start only when asked, is waited for that long */
enum { NEXT_AFTER = 8000 }; /* ms between the end of an episode and the next */
static const char *const qualities[] = { "2160p", "1080p", "720p", "480p" };

/* What was chosen for a title, kept for its next episodes and evenings. */
typedef struct { char voice[250], subs[250], quality[8]; } Choice;

static struct {
    char title[160], file[600];
    int id, asked, season, video; /* the title; asked: its id while KinoPub is waited for */
    int on, live; /* live: a TV channel, which has no length and no seeking */
    Play p;
    Choice c;
    int voice, subs, address; /* subs -1: off */
    int seek_to, mark_at, length;
    Uint32 seek_at, key_at, next_at, tried_at, again_at; /* tried_at: when the first address was; again_at: when a channel is */
    int marks; /* on their way to KinoPub */
    int looked, look_serial, look_status; /* looked: at why it doesn't play */
    float bar;
    int zone, list, row, first; /* zone 0: the film, 1: the pills; list: of which pill, or -1 */
    int pill;
    float list_in;
    Cue *cue;
    int cues, subs_serial;
    char said[600];
    struct { float x, y, w, h; int list, k; } hit[PILLS + LIST_SEEN];
    int hits;
} P = { .list = -1, .subs = -1 };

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
    char id[16];
    P.c = (Choice){ 0 };
    snprintf(id, sizeof id, "%d", P.id);
    cJSON *o = choices();
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(o, id), *v;
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "voice"))) snprintf(P.c.voice, sizeof P.c.voice, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "subs"))) snprintf(P.c.subs, sizeof P.c.subs, "%s", v->valuestring);
    if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(c, "quality"))) snprintf(P.c.quality, sizeof P.c.quality, "%s", v->valuestring);
    cJSON_Delete(o);
}

static void remember(void)
{
    char id[16], fresh[620];
    if (!P.id) return;
    snprintf(id, sizeof id, "%d", P.id);
    cJSON *o = choices(), *c = cJSON_CreateObject();
    cJSON_AddStringToObject(c, "voice", P.c.voice);
    cJSON_AddStringToObject(c, "subs", P.c.subs);
    cJSON_AddStringToObject(c, "quality", P.c.quality);
    cJSON_DeleteItemFromObjectCaseSensitive(o, id);
    cJSON_AddItemToObject(o, id, c);
    while (cJSON_GetArraySize(o) > 200) cJSON_DeleteItemFromArray(o, 0); /* the oldest */
    char *text = cJSON_PrintUnformatted(o);
    snprintf(fresh, sizeof fresh, "%s.new", P.file);
    FILE *f = text ? fopen(fresh, "w") : NULL;
    if (f) {
        int whole = fputs(text, f) >= 0;
        if (fclose(f) == 0 && whole) rename(fresh, P.file);
    }
    free(text);
    cJSON_Delete(o);
}

/* The track that was chosen, else one of its name, else of its language, else other. */
static int chosen(const Track *t, int n, const char *key, int other)
{
    int by_name = -1, by_lang = -1;
    const char *lang = strrchr(key, '|');
    size_t name = strcspn(key, "|");
    for (int i = n - 1; i >= 0 && *key; i--) {
        char k[250];
        key_name(&t[i], k, sizeof k);
        if (!strcmp(k, key)) return i;
        if (strlen(t[i].name) == name && !strncmp(t[i].name, key, name)) by_name = i;
        if (lang && lang[1] && !strcmp(t[i].lang, lang + 1)) by_lang = i;
    }
    return by_name >= 0 ? by_name : by_lang >= 0 ? by_lang : other;
}

static int is_quality(int address, const char *q) { return !strncmp(P.p.from_where[address].kind, q, strlen(q)) && P.p.from_where[address].kind[strlen(q)] == ' '; }

/* The first address of that quality; -1: there's none. */
static int of_quality(const char *q)
{
    for (int i = 0; *q && i < P.p.n; i++) if (is_quality(i, q)) return i;
    return -1;
}

/* ---- the stream ---- */

/* 0: there was nothing new to tell. */
static int mark(void)
{
    VideoInfo v = video_info();
    int s = v.position / 1000;
    if (!P.id || s < 5 || abs(s - P.mark_at) < 3) return 0;
    P.mark_at = s;
    char path[160];
    int n = snprintf(path, sizeof path, "/v1/watching/marktime?id=%d&time=%d&video=%d", P.id, s, P.p.video);
    if (P.p.season) snprintf(path + n, sizeof path - (size_t)n, "&season=%d", P.p.season);
    say("mark: %d s of video %d, season %d", s, P.p.video, P.p.season);
    job_api(path, NULL, TAG_MARK, 0, 0);
    P.marks++;
    return 1;
}

static void play_address(int i)
{
    char url[2100];
    int by_address = kp_voice_address(P.p.from_where[i].url, P.voice, url, sizeof url);
    P.address = i;
    say("play: %s %s, %d of %d, voice %d of %d%s", P.p.from_where[i].kind, P.p.from_where[i].codec, i + 1, P.p.n, P.voice + 1, P.p.voices, by_address ? "" : ", by the stream's tracks");
    video_play(url, P.p.from * 1000, P.voice > 0 && !by_address ? P.voice : -1);
}

static int now_at(const VideoInfo *v) { return P.seek_to >= 0 ? P.seek_to : v->shown && v->position > 0 ? v->position : P.p.from * 1000; }

/* The same film from where it is: another voice or quality. */
static void play_again(int address)
{
    VideoInfo v = video_info();
    P.p.from = now_at(&v) / 1000;
    P.seek_to = -1;
    P.seek_at = 0;
    P.tried_at = SDL_GetTicks();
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

static void start(void)
{
    if (!P.on) player_screen(1, 0);
    P.on = 1;
    P.seek_to = P.list = -1;
    P.seek_at = P.next_at = P.again_at = 0;
    P.zone = P.pill = P.length = 0;
    P.list_in = 0;
    P.mark_at = P.p.from;
    P.key_at = P.tried_at = SDL_GetTicks();
    P.looked = P.look_status = 0;
    P.look_serial++;
    P.bar = 1;
    P.voice = chosen(P.p.voice, P.p.voices, P.c.voice, 0);
    take_subs(chosen(P.p.sub, P.p.subs, P.c.subs, -1));
    int i = of_quality(P.c.quality);
    for (int q = 0, on = 0; i < 0 && q < 4; q++) { /* the one set for all, or the next lower */
        on |= !strcmp(qualities[q], settings.quality);
        if (on) i = of_quality(qualities[q]);
    }
    play_address(i < 0 ? 0 : i);
}

static void ask(int season, int video)
{
    char path[64];
    P.asked = P.id;
    P.season = season;
    P.video = video;
    snprintf(path, sizeof path, "/v1/items/%d", P.id);
    job_api(path, NULL, TAG_PLAY, P.id, 0);
}

void play_title(const Item *it, int season, int video)
{
    if (P.asked) return;
    P.live = 0;
    P.id = it->id;
    snprintf(P.title, sizeof P.title, "%s", it->title);
    recall();
    ask(season, video);
}

/* A stream that isn't of a title. */
static void play_other(const char *title, const char *label, const char *kind, const char *url)
{
    P.id = P.asked = 0;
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

static void play_next(void) { play_episode(P.p.next_season, P.p.next_video); }

int player_saving(void) { return P.marks > 0; }
int player_asked(void) { return P.asked; }
void player_forget(void) { P.asked = 0; }

void player_leave(void)
{
    if (!P.on) return;
    int told = mark();
    video_stop();
    drop_subs();
    P.on = P.asked = 0;
    P.next_at = 0;
    player_screen(0, told || !P.id);
}

int player_mine(const Result *r) { return r->tag == TAG_PLAY && r->a == P.asked; }

void player_take(Result *r)
{
    switch (r->tag) {
    case TAG_PLAY:
        if (!player_mine(r)) return;
        P.asked = 0;
        if (!kp_play(r->body, P.season, P.video, &P.p)) {
            message(r->status == 200 ? T("У этого названия нет видео") : T("Кинопаб не отвечает"), 5000);
            player_leave();
            return;
        }
        start();
        break;
    case TAG_MARK:
        P.marks--;
        say("mark: %.60s", r->body ? r->body : "no answer");
        rows_stale();
        if (!P.on) title_refresh();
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
    default: return P.p.next_video > 0;
    }
}

static int rows_n(int list)
{
    if (list == VOICE) return P.p.voices;
    if (list == SUBS) return P.p.subs + 1; /* the first turns them off */
    int n = 0;
    for (int q = 0; q < 4; q++) n += of_quality(qualities[q]) >= 0;
    return n;
}

static const char *quality_row(int k)
{
    for (int q = 0; q < 4; q++) if (of_quality(qualities[q]) >= 0 && !k--) return qualities[q];
    return "";
}

static int current_row(int list)
{
    if (list == VOICE) return P.voice;
    if (list == SUBS) return P.subs + 1;
    for (int k = 0; k < rows_n(QUALITY); k++) if (is_quality(P.address, quality_row(k))) return k;
    return 0;
}

static void open_list(int list)
{
    if (!has_pill(list)) {
        message(list == VOICE ? T("Здесь одна озвучка") : T("Здесь нет субтитров"), 3000);
        return;
    }
    int n = rows_n(list);
    P.list = list;
    P.zone = 1;
    P.pill = list;
    P.row = current_row(list);
    P.first = P.row - LIST_SEEN / 2;
    if (P.first > n - LIST_SEEN) P.first = n - LIST_SEEN;
    if (P.first < 0) P.first = 0;
}

static void choose(void)
{
    int list = P.list, was = current_row(list);
    P.list = -1;
    if (P.row == was && !(list == SUBS && P.subs >= 0 && !P.cues)) return; /* (subtitles that didn't come: again) */
    if (list == VOICE) {
        P.voice = P.row;
        key_name(&P.p.voice[P.voice], P.c.voice, sizeof P.c.voice);
        play_again(P.address);
    } else if (list == SUBS) {
        take_subs(P.row - 1);
        P.c.subs[0] = 0;
        if (P.subs >= 0) key_name(&P.p.sub[P.subs], P.c.subs, sizeof P.c.subs);
    } else {
        snprintf(P.c.quality, sizeof P.c.quality, "%s", quality_row(P.row));
        play_again(of_quality(P.c.quality));
    }
    remember();
}

static void step_pill(int dx)
{
    int k = P.pill + dx;
    while (k >= 0 && k < PILLS && !has_pill(k)) k += dx;
    if (k >= 0 && k < PILLS) P.pill = k;
}

/* A held key goes by minutes after the first ten steps. */
static void seek(const VideoInfo *v, int way)
{
    static Uint32 last;
    static int held;
    held = P.key_at - last < 300 ? held + 1 : 0;
    last = P.key_at;
    int by = way * (held < 10 ? 15000 : 60000);
    if (P.live || v->duration <= 0) return;
    int most = v->duration > 5000 ? v->duration - 5000 : 0;
    P.seek_to = (P.seek_to >= 0 ? P.seek_to : v->position) + by;
    if (P.seek_to > most) P.seek_to = most;
    if (P.seek_to < 0) P.seek_to = 0;
    P.seek_at = P.key_at;
}

int player_media_key(SDL_Keycode k)
{
    return k == SDLK_AUDIOPLAY || k == SDLK_PAUSE || k == SDLK_AUDIOSTOP || k == SDLK_AUDIONEXT || k == SDLK_AUDIOPREV || k == SDLK_PAGEUP || k == SDLK_PAGEDOWN;
}

static void media_key(SDL_Keycode k, const VideoInfo *v)
{
    if (k == SDLK_AUDIOSTOP) player_leave();
    else if (P.asked) return;
    else if ((k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) && P.live) grid_next_channel(k == SDLK_PAGEUP ? 1 : -1);
    else if (k == SDLK_PAGEUP) play_next();
    else if (k == SDLK_PAGEDOWN) play_episode(P.p.before_season, P.p.before_video);
    else if (P.next_at) {
        if (k == SDLK_AUDIOPLAY) play_next();
    } else if (k == SDLK_AUDIONEXT || k == SDLK_AUDIOPREV) seek(v, k == SDLK_AUDIONEXT ? 1 : -1);
    else if (v->state == (k == SDLK_PAUSE ? VIDEO_PLAYING : VIDEO_PAUSED)) {
        video_pause(k == SDLK_PAUSE);
        if (k == SDLK_PAUSE) mark();
    }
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
    if (P.asked || v.state == VIDEO_FAILED) {
        if (k == SDLK_ESCAPE) player_leave();
        return;
    }
    if (k == SDLK_v || k == SDLK_s) {
        int list = k == SDLK_v ? VOICE : SUBS;
        if (P.list == list) P.list = -1;
        else open_list(list);
    } else if (P.list >= 0) {
        if (k == SDLK_ESCAPE) P.list = -1;
        else if (k == SDLK_RETURN) choose();
        else strip_move(rows_n(P.list), &P.row, &P.first, LIST_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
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
    } else if (k == SDLK_RETURN && (v.state == VIDEO_PLAYING || v.state == VIDEO_PAUSED)) {
        video_pause(v.state == VIDEO_PLAYING);
        if (v.state == VIDEO_PLAYING) mark();
    } else if (k == SDLK_LEFT || k == SDLK_RIGHT) {
        seek(&v, k == SDLK_LEFT ? -1 : 1);
    }
}

int player_point(int x, int y)
{
    P.key_at = SDL_GetTicks();
    if (P.next_at || P.asked) return 1;
    for (int i = P.hits - 1; i >= 0; i--) {
        if (x < P.hit[i].x || x >= P.hit[i].x + P.hit[i].w || y < P.hit[i].y || y >= P.hit[i].y + P.hit[i].h) continue;
        if (P.hit[i].list >= 0) P.row = P.hit[i].k;
        else P.zone = 1, P.pill = P.hit[i].k;
        return 1;
    }
    if (P.list >= 0) return 0;
    P.zone = 0;
    return 1; /* the film itself: a pause */
}

/* ---- time ---- */

void player_tick(Uint32 now, const VideoInfo *v)
{
    if (P.asked) return;
    if (P.next_at) {
        if ((Sint32)(now - P.next_at) >= 0) play_next();
        return;
    }
    if (P.seek_to >= 0 && P.seek_at && now - P.seek_at > 500) {
        video_seek(P.seek_to);
        P.seek_at = 0;
        P.key_at = now;
    } else if (P.seek_to >= 0 && !P.seek_at && (abs(v->position - P.seek_to) < 5000 || now - P.key_at > 6000)) {
        P.seek_to = -1;
    }
    if (v->duration > 0) P.length = v->duration;
    if (v->position / 1000 - P.mark_at > 60) mark();
    if (P.cues) {
        /* the TV tells the position now and then, the words change in between */
        int ms = v->position, since = (int)(now - v->at);
        char say_now[sizeof P.said];
        if (v->state == VIDEO_PLAYING && !v->buffering && since > 0) ms += since < 1500 ? since : 1500;
        subs_at(P.cue, P.cues, ms - P.p.sub[P.subs].shift, say_now, sizeof say_now);
        if (strcmp(say_now, P.said)) {
            strcpy(P.said, say_now);
            moving = 1;
        }
    }
    if (v->state == VIDEO_FAILED && !v->shown) {
        if (!P.looked) job_call(stream_look, P.p.from_where[P.address].url, TAG_LOOK, P.look_serial);
        P.looked = 1;
        if (P.address + 1 < P.p.n && now - P.tried_at < TRY_FOR) play_address(P.address + 1);
        if (P.live && now - P.tried_at < CHANNEL_FOR) {
            if (!P.again_at) P.again_at = now + 2000;
            else if ((Sint32)(now - P.again_at) >= 0) P.again_at = 0, play_address(0);
        }
    } else if (v->state == VIDEO_ENDED) {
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
    int bar = v->state != VIDEO_PLAYING || !v->shown || P.seek_to >= 0 || P.list >= 0 || quiet < (P.zone ? 8000 : 4000);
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

/* White with a dark rim, from the foot up. */
static void draw_subs(float foot)
{
    char s[sizeof P.said], *line[8];
    int n = 0;
    snprintf(s, sizeof s, "%s", P.said);
    for (char *at = s, *next; at && n < 8; at = next) {
        if ((next = strchr(at, '\n'))) *next++ = 0;
        line[n++] = at;
    }
    for (int i = 0; i < n; i++) {
        float y = foot - (n - 1 - i) * 62;
        for (int k = 0; k < 8; k++) put_grey(U.semi, 48, line[i], W / 2.0f + 3 * cosf(k * 0.7854f), y + 3 * sinf(k * 0.7854f), 1700, 1, 0.8f, 0);
        put(U.semi, 48, line[i], W / 2.0f, y, 1700, 1, 1);
    }
}

static void pill_text(int k, char *s, size_t cap)
{
    const char *kind = P.p.from_where[P.address].kind;
    if (k == VOICE) snprintf(s, cap, T("Озвучка: %s"), P.p.voice[P.voice].name);
    else if (k == SUBS) snprintf(s, cap, T("Субтитры: %s"), P.subs < 0 ? T("выключены") : P.p.sub[P.subs].name);
    else if (k == QUALITY) snprintf(s, cap, T("Качество: %.*s"), (int)strcspn(kind, " "), kind);
    else snprintf(s, cap, T("Следующая серия"));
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
        const Track *t = list == VOICE ? &P.p.voice[k] : list == SUBS && k ? &P.p.sub[k - 1] : NULL;
        const char *name = t ? t->name : list == SUBS ? T("Выключить") : quality_row(k);
        float ry = y + 20 + (k - P.first) * ROW_H, mid = ry + ROW_H / 2.0f;
        int on = k == P.row, ink = on ? 20 : 255;
        if (on) r_shape(x + 20, ry + 2, LIST_W - 40, ROW_H - 4, 22, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
        if (k == now) put_grey(U.bold, 28, "✓", x + 54, mid, 0, 1, a, ink);
        int w = put_grey(U.semi, 28, name, x + 82, mid, t && t->more[0] ? 330 : 600, 0, a, ink);
        if (t && t->more[0]) put_grey(U.medium, 24, t->more, x + LIST_W - 44, mid, LIST_W - 82 - w - 74, 2, a * 0.65f, ink);
        if (P.list >= 0) hit(x + 20, ry, LIST_W - 40, ROW_H, list, k);
    }
    /* there's more that way */
    if (P.first > 0) put(U.bold, 24, "⌃", x + LIST_W / 2.0f, y + 12, 0, 1, a * 0.6f);
    if (P.first + shown < n) put(U.bold, 24, "⌄", x + LIST_W / 2.0f, y + h - 12, 0, 1, a * 0.6f);
}

static void draw_pills(float a)
{
    float x = LEFT, list_x = LEFT;
    for (int k = 0; k < PILLS; k++) {
        char s[180];
        if (!has_pill(k)) continue;
        pill_text(k, s, sizeof s);
        int on = P.zone && P.pill == k, w = text_w(U.semi, 27, s);
        if (w > PILL_MOST) w = PILL_MOST;
        r_shape(x, PILL_Y, w + 60, PILL_H, PILL_H / 2.0f, on ? 255 : 90, on ? 255 : 90, on ? 255 : 100, (Uint8)((on ? 245 : 120) * a), 0, 1, 1);
        put_grey(U.semi, 27, s, x + 30 + w / 2.0f, PILL_Y + PILL_H / 2.0f, PILL_MOST, 1, a, on ? 20 : 255);
        if (P.bar > 0.5f) hit(x, PILL_Y, w + 60, PILL_H, -1, k);
        if (P.pill == k) list_x = x;
        x += w + 60 + 18;
    }
    draw_list(list_x, P.list_in * a);
}

void player_draw(const VideoInfo *v)
{
    float a = P.bar;
    char s[200];
    P.hits = 0;
    if (P.next_at) {
        int left = (int)(P.next_at - SDL_GetTicks()) / 1000 + 1;
        put(U.bold, 48, P.title, W / 2.0f, 440, 1500, 1, 1);
        snprintf(s, sizeof s, T("Следующая серия через %d"), left > 0 ? left : 1);
        put(U.semi, 36, s, W / 2.0f, 520, 0, 1, 0.9f);
        put(U.medium, 28, T("OK включит её сразу, Назад закроет плеер."), W / 2.0f, 590, 0, 1, 0.6f);
        return;
    }
    if (P.live && !v->shown && SDL_GetTicks() - P.tried_at < CHANNEL_FOR) {
        if (SDL_GetTicks() - P.tried_at > 6000) put(U.medium, 30, T("Канал запускается, это может занять до минуты"), W / 2.0f, 640, 0, 1, 0.7f);
    } else if (v->state == VIDEO_FAILED && !P.asked) {
        put(U.bold, 48, T("Видео не запустилось"), W / 2.0f, 440, 0, 1, 1);
        /* the TV says the same of a file that isn't there and of one it can't play */
        if (P.look_status == 403) snprintf(s, sizeof s, T("Сервер не отдал видео (403). Попробуй другой в настройках. Если включён VPN, проверь его."));
        else if (P.look_status == 404 || P.look_status == 410) snprintf(s, sizeof s, T("У Кинопаба сейчас нет этого файла (%d)"), P.look_status);
        else snprintf(s, sizeof s, "%s", v->error);
        put(U.medium, 30, s, W / 2.0f, 520, 1500, 1, 0.8f);
        put(U.medium, 28, T("Жёлтая кнопка или 0 покажет журнал. Назад закроет плеер."), W / 2.0f, 600, 0, 1, 0.6f);
        return;
    }
    if (!v->shown || v->buffering) draw_spinner(W / 2.0f, 540, 34, 1);
    static Tex *scrim;
    if (!scrim) scrim = gfx_gradient(1, 0, 0.86f);
    if (a > 0) r_image(scrim, 0, 520, W, H - 520, 255, 255, 255, (Uint8)(255 * a), 0);
    if (P.said[0] && v->shown) draw_subs(990 - 310 * a);
    if (a <= 0) return;
    put(U.medium, 28, P.p.label, LEFT, 754, 1500, 0, a * 0.8f);
    put(U.bold, 46, P.title, LEFT, 806, 1500, 0, a);
    if (P.asked) return;
    if (P.live) {
        if (v->state == VIDEO_PAUSED) put(U.semi, 26, T("Пауза"), LEFT, 868, 0, 0, a);
        return;
    }
    int at = now_at(v);
    float part = P.length > 0 ? fminf(1, (float)at / P.length) : 0, x = LEFT, w = W - 2 * LEFT;
    r_shape(x, 868, w, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
    if (part > 0) r_shape(x, 868, fmaxf(10, w * part), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    if (!P.zone) r_shape(x + w * part - 13, 860, 26, 26, 13, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    clock_text(s, sizeof s, at);
    put(U.semi, 26, s, x, 916, 0, 0, a);
    if (P.length > 0) {
        clock_text(s, sizeof s, P.length);
        int length = put(U.semi, 26, s, x + w, 916, 0, 2, a * 0.8f);
        time_t end = time(NULL) + (P.length - at) / 1000;
        struct tm tm;
        if (localtime_r(&end, &tm)) {
            snprintf(s, sizeof s, T("до %d:%02d"), tm.tm_hour, tm.tm_min);
            put(U.medium, 26, s, x + w - length - 24, 916, 0, 2, a * 0.6f);
        }
    }
    if (v->state == VIDEO_PAUSED) put(U.semi, 26, T("Пауза"), W / 2.0f, 916, 0, 1, a);
    draw_pills(a);
}

void player_init(const char *data_dir) { snprintf(P.file, sizeof P.file, "%s/choices.json", data_dir); }
