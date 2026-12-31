/* How the film of film.h looks, and how it's moved and pointed at. */
#include "player.h"
#include "ahead.h"
#include "film.h"
#include "grid.h"
#include "log.h"
#include "platform.h"
#include "scene.h"
#include "settings.h"
#include "title.h"
#include "ui.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { LIST_SEEN = 8, ROW_H = 66, PILL_H = 62, PILL_MOST = 350, PAUSE_R = 74 };
#define LIST_W FIT(760)
#define SUBS_W (W - (TALL ? 60 : 220))
#define LOW (DOWN - P.lift)
#define MIDDLE (TALL ? DOWN / 2 : 0)
#define PILL_Y (974 + LOW)
#define CENTRE ((float)(H - U.top) / 2 - (DOWN < 0 ? 40 : 0)) /* the film's middle; sideways on a phone there has to be room for the words under the button */
#define PAUSE_Y (TALL ? fminf(CENTRE, 540 + LOW) : CENTRE) /* over what may be offered */
static const int sizes[] = { 40, 48, 58, 70 }, places[] = { 0, 50, 100, 800 }; /* px; above the foot */

static struct {
    Uint32 small_at; /* the small window was asked for; 0: it has come */
    int starts, closes, seeks, times; /* the film's, as they were when this last followed it */
    Uint32 key_at;
    float bar;
    int up;   /* the bar is to be there */
    int zone, list, row, first; /* zone 0: the film, 1: the pills; list: of which pill, or -1 */
    int pill;
    float list_in;
    float cast_x; /* where the button for another screen begins */
    Uint32 tap_at, jump_at, level_at; /* a tap that may be the first of two; the last of those that jumped; when a level was changed */
    int tap_side, jumped;     /* by how much in all, s */
    int loud;                 /* which level: 0 the screen's light, 1 the sound */
    float level;
    int lift; /* how much higher all is for the buttons' rows, on a phone held upright */
    struct { float x, y, w, h; int list, k; } hit[PILLS + LIST_SEEN + 1];
    int hits;
} P = { .list = -1 };

/* What the film has done since. */
static void follow(void)
{
    if (P.starts != F.starts) {
        P.list = -1;
        P.zone = P.pill = 0;
        P.list_in = 0;
        P.bar = 1;
        P.key_at = SDL_GetTicks();
    }
    if (P.closes != F.closes) P.list = -1, P.zone = 0;
    if (P.seeks != F.seeks) P.key_at = SDL_GetTicks();
    if (P.times != F.times) moving = 1;
    P.starts = F.starts, P.closes = F.closes, P.seeks = F.seeks, P.times = F.times;
}

void player_take(Result *r)
{
    film_take(r);
    follow();
}

/* What plays shows or hides what's over it, and with that goes what's offered. */
static void bar_goes(int away, Uint32 now)
{
    P.key_at = away ? now - 60000 : now;
    if (away) film_offer_goes();
}

/* 0: it was closed, and the film with it. */
static int small_window(Uint32 now)
{
    int floats = video_floats();
    if (floats == 2) P.small_at = 0;
    else if (floats < 0 || (P.small_at && (Sint32)(now - P.small_at) > 3000)) film_aside(0), P.key_at = now;
    else if (!P.small_at) {
        player_leave();
        return 0;
    }
    return 1;
}

void player_tick(Uint32 now, const VideoInfo *v)
{
    if (F.aside && !small_window(now)) return;
    if (P.tap_at && now - P.tap_at > 300) { /* there was no second */
        P.tap_at = 0;
        bar_goes(P.bar > 0.5f, now);
        moving = 1;
    }
    int was = F.steady;
    film_tick(now, v);
    if (F.live && F.steady && !was) grid_channel_stays();
    follow();
    static VideoInfo was_so;
    if (v->state != was_so.state || v->shown != was_so.shown || v->buffering != was_so.buffering || strcmp(v->cast, was_so.cast)) moving = 1; /* the system's views don't draw it frame by frame */
    was_so = *v;
}

/* ---- the panel ---- */

static void open_list(int list)
{
    if (list != STYLE && !film_has(list)) {
        if (list == VOICE || list == SUBS) message(list == VOICE ? T("Здесь одна озвучка") : T("Здесь нет субтитров"), 3000);
        return;
    }
    int n = film_rows(list);
    P.list = list;
    P.zone = 1;
    if (list != STYLE) P.pill = list;
    P.row = film_row(list);
    if (P.row < 0) P.row = 0;
    P.first = P.row - LIST_SEEN / 2;
    if (P.first > n - LIST_SEEN) P.first = n - LIST_SEEN;
    if (P.first < 0) P.first = 0;
}

static void choose(void)
{
    int list = P.list;
    if (list == STYLE) film_style(P.row, 1, 1);
    else if (list == SUBS && P.row > F.p.subs) open_list(STYLE);
    else {
        P.list = -1;
        film_choose(list, P.row);
    }
}

/* The next season's first episode in the list, or this one's and the one before's. */
static void step_season(int way)
{
    int k = P.row;
    if (way > 0) while (k < F.t.n - 1 && F.t.ep[k].season == F.t.ep[P.row].season) k++;
    else if (k) for (k--; k && F.t.ep[k - 1].season == F.t.ep[k].season;) k--;
    strip_move(F.t.n, &P.row, &P.first, LIST_SEEN, k - P.row);
}

static void step_pill(int dx)
{
    int k = P.pill + dx;
    while (k >= 0 && k < PILLS && !film_has(k)) k += dx;
    if (k >= 0 && k < PILLS) P.pill = k;
}

/* A held key goes by minutes after the first ten steps. */
static void seek(const VideoInfo *v, int way)
{
    static Uint32 last;
    static int held;
    held = P.key_at - last < 300 ? held + 1 : 0;
    last = P.key_at;
    film_jump(v, way * (held < 10 ? 15000 : 60000));
}

/* Whether OK passes over the part of the episode it's in. */
static int offered(void) { return !P.zone && P.list < 0 && film_offers(); }

/* F12 is a remote's one key for a pause and for going on (KPuppyActivity.java). */
int player_media_key(SDL_Keycode k)
{
    return k == SDLK_AUDIOPLAY || k == SDLK_F12 || k == SDLK_PAUSE || k == SDLK_AUDIOSTOP || k == SDLK_AUDIONEXT || k == SDLK_AUDIOPREV || k == SDLK_PAGEUP || k == SDLK_PAGEDOWN;
}

static void media_key(SDL_Keycode k, const VideoInfo *v)
{
    if (k == SDLK_AUDIOSTOP) player_leave();
    else if (F.asked) return;
    else if ((k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) && F.live) grid_next_channel(k == SDLK_PAGEUP ? 1 : -1);
    else if (k == SDLK_PAGEUP) film_next();
    else if (k == SDLK_PAGEDOWN) film_episode(F.p.before_season, F.p.before_video);
    else if (F.next_at) {
        if (k == SDLK_AUDIOPLAY || k == SDLK_F12) film_next();
    } else if (k == SDLK_AUDIONEXT || k == SDLK_AUDIOPREV) seek(v, k == SDLK_AUDIONEXT ? 1 : -1);
    else if (k == SDLK_F12) film_pause_or_go(v);
    else if (v->state == (k == SDLK_PAUSE ? VIDEO_PLAYING : VIDEO_PAUSED)) {
        film_pause(k == SDLK_PAUSE);
    }
}

void player_key(SDL_Keycode k)
{
    VideoInfo v = video_info();
    follow();
    P.key_at = SDL_GetTicks();
    if (player_media_key(k)) {
        media_key(k, &v);
        return;
    }
    if (F.next_at) { /* between two episodes */
        if (k == SDLK_RETURN) film_next();
        else if (k == SDLK_ESCAPE) player_leave();
        return;
    }
    if (F.asked || F.back_at || F.failed || v.state == VIDEO_FAILED) {
        if (k == SDLK_ESCAPE) player_leave();
        else if (k == SDLK_RETURN) film_retry();
        return;
    }
    if (scene_native() && !F.live && (k == SDLK_UP || k == SDLK_DOWN)) return; /* no focus is seen there */
    if (F.live && (k == SDLK_UP || k == SDLK_DOWN)) {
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
            if (P.list == STYLE) film_style(P.row, k == SDLK_LEFT ? -1 : 1, 0);
            if (P.list == EPISODES) step_season(k == SDLK_LEFT ? -1 : 1);
        } else strip_move(film_rows(P.list), &P.row, &P.first, LIST_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
    } else if (P.zone) {
        if (k == SDLK_UP || k == SDLK_ESCAPE) P.zone = 0;
        else if (k == SDLK_LEFT || k == SDLK_RIGHT) step_pill(k == SDLK_LEFT ? -1 : 1);
        else if (k == SDLK_RETURN && P.pill == NEXT) film_next();
        else if (k == SDLK_RETURN) open_list(P.pill);
    } else if (k == SDLK_ESCAPE) {
        player_leave();
    } else if (k == SDLK_DOWN) {
        P.pill = -1;
        step_pill(1);
        P.zone = P.pill >= 0;
    } else if (k == SDLK_RETURN && offered()) {
        film_pass_over();
    } else if (k == SDLK_RETURN && (v.state == VIDEO_PLAYING || v.state == VIDEO_PAUSED)) {
        film_pause_or_go(&v);
    } else if (k == SDLK_LEFT || k == SDLK_RIGHT) {
        seek(&v, k == SDLK_LEFT ? -1 : 1);
    }
}

/* To where a finger is on the bar. */
static void seek_there(int x, int at_once) { film_seek((int)(fmaxf(0, fminf(1, (float)(x - LEFT) / (W - 2 * LEFT))) * (float)F.length), at_once); }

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
    film_jump(v, side * 10000);
    say("play: %d s by taps", side * P.jumped);
}

/* A finger up or down the film: the light at the left, the sound at the right. */
static void turn(int loud, float by, int end)
{
    if (loud && F.cast && video_casts() == CASTS_BY_AIRPLAY) { /* the system's level moves, but a TV needn't follow it: an LG doesn't */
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

static int in_the_way(const VideoInfo *v) { return F.next_at || F.asked || F.back_at || F.failed || v->state == VIDEO_FAILED; }

/* One on the film itself. was: the bar was there. */
static void tap_film(const VideoInfo *v, int x, int was, Uint32 key_was)
{
    Uint32 now = SDL_GetTicks();
    if (!F.live && F.length > 0 && abs(x - W / 2) > W / 6) {
        P.key_at = key_was;
        tap_side(v, x < W / 2 ? -1 : 1);
    } else {
        bar_goes(was, now);
    }
}

/* A tap shows what's over the film and hides it, the button in the middle pauses, and the bar goes where the finger is. */
void player_finger(Uint32 type, int x, int y)
{
    static int from_x, from_y, last_y, was, moved, seeking, turning;
    VideoInfo v = video_info();
    follow();
    Uint32 now = SDL_GetTicks();
    Uint32 key_was = P.key_at;
    int busy = in_the_way(&v), up = type == SDL_FINGERUP;
    if (type == SDL_FINGERDOWN) {
        from_x = x, from_y = last_y = y;
        moved = turning = 0;
        was = P.bar > 0.5f;
        seeking = !scene_native() && was && !busy && !F.live && F.length > 0 && P.list < 0 && y > 820 + LOW && y < 950 + LOW;
    }
    if (abs(x - from_x) > 24 || abs(y - from_y) > 24) moved = 1;
    if (seeking) {
        P.key_at = now;
        P.zone = 0;
        if (!up || F.seek_at || F.seek_to < 0) seek_there(x, up);
        return;
    }
    if (P.list >= 0 && moved) {
        P.key_at = now;
        roll(&P.first, &P.row, film_rows(P.list), LIST_SEEN, (float)(last_y - y) / ROW_H);
        last_y = y;
        return;
    }
    if (moved && !turning) turning = busy || P.list >= 0 || abs(y - from_y) < abs(x - from_x) || from_y < 60 || from_y > H - 60 ? -1 : 1; /* (the edges are the system's) */
    if (turning > 0) turn(from_x > W / 2, (float)(last_y - y) / 800, up);
    last_y = y;
    if (!up || moved) return;
    if (scene_native()) { /* the buttons are its own */
        if (P.list >= 0) P.list = -1;
        else if (!busy) tap_film(&v, x, was, key_was);
        return;
    }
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
        film_pause_or_go(&v);
    } else {
        tap_film(&v, x, was, key_was);
    }
}

/* ---- what the system's own buttons do ---- */

void player_do(int what)
{
    VideoInfo v = video_info();
    follow();
    P.key_at = SDL_GetTicks();
    moving = 1;
    if (what == DO_BACK) player_leave();
    else if (what == DO_CAST) video_cast();
    else if (what == DO_RETRY && in_the_way(&v)) F.next_at ? film_next() : film_retry();
    if (what == DO_BACK || in_the_way(&v)) return;
    if (what == DO_NEXT && film_has(NEXT)) film_next();
    else if (what == DO_OFFER && film_offers()) film_pass_over();
    else if (what == DO_SMALL && v.shown && video_small(1)) {
        P.list = -1;
        P.small_at = SDL_GetTicks() | 1;
        film_aside(1);
    } else if (what == DO_PAUSE && (v.state == VIDEO_PLAYING || v.state == VIDEO_PAUSED)) film_pause_or_go(&v);
    else if ((what == DO_EARLIER || what == DO_LATER) && !F.live) film_jump(&v, what == DO_EARLIER ? -10000 : 10000);
}

void player_open(int list)
{
    VideoInfo v = video_info();
    follow();
    P.key_at = SDL_GetTicks();
    moving = 1;
    if (list < 0) P.list = -1;
    else if (list < NEXT && !in_the_way(&v)) open_list(list);
}

void player_choose(int list, int k)
{
    VideoInfo v = video_info();
    follow();
    P.key_at = SDL_GetTicks();
    moving = 1;
    if (in_the_way(&v) || k < 0 || (list != STYLE && !film_has(list)) || k >= film_rows(list) || (list == SUBS && k > F.p.subs)) return;
    if (list == STYLE) film_style(k, 1, 1);
    else film_choose(list, k);
    if (list == EPISODES) P.list = -1;
}

void player_seek(int to)
{
    VideoInfo v = video_info();
    follow();
    P.key_at = SDL_GetTicks();
    moving = 1;
    if (!in_the_way(&v) && !F.live && F.length > 0) film_seek((int)fmaxf(0, fminf((float)F.length, (float)to * 1000)), 1);
}

int player_up(void) { return P.up; }
int player_list(void) { return P.list; }

int player_point(int x, int y)
{
    follow();
    P.key_at = SDL_GetTicks();
    if (F.next_at || F.asked || F.back_at) return 1;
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

void player_update(float dt, const VideoInfo *v)
{
    follow();
    Uint32 quiet = SDL_GetTicks() - P.key_at;
    if (P.zone && P.list < 0 && quiet > 8000) P.zone = 0;
    P.up = v->state != VIDEO_PLAYING || !v->shown || F.seek_to >= 0 || P.list >= 0 || v->cast[0] || quiet < (P.zone ? 8000 : 4000);
    if (offered()) moving = 1; /* till it goes */
    fade(&P.bar, (float)P.up, 0.25f, dt);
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
    char s[sizeof F.said], cut[8][300], *line[8];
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

static void draw_list(float x, float a)
{
    static int list; /* it's still seen as it goes */
    if (P.list >= 0) list = P.list;
    if (a <= 0) return;
    int n = film_rows(list), shown = n < LIST_SEEN ? n : LIST_SEEN, now = film_row(list);
    float h = shown * ROW_H + 40, y = PILL_Y - 24 - h + 16 * (1 - a);
    if (x > W - LEFT - LIST_W) x = W - LEFT - LIST_W;
    r_shape(x, y, LIST_W, h, 40, 26, 26, 31, (Uint8)(254 * a), 0, 1, 1);
    for (int k = P.first; k < n && k < P.first + shown; k++) {
        char name[200], more[200];
        film_row_says(list, k, name, more, sizeof name);
        if (list == STYLE && k == P.row) {
            char value[180];
            snprintf(value, sizeof value, "%s", more);
            snprintf(more, sizeof more, "‹  %s  ›", value);
        }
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
    float gone = (float)(now - P.level_at), x = W / 2.0f - 210, y = scene_native() ? 170 : 60, /* (its buttons are up there) */
          a = fminf(1, (1100 - gone) / 250);
    if (P.level_at && a > 0) {
        Tex **t = &icon[P.loud];
        if (!*t) *t = gfx_icon(P.loud ? ICON_SOUND : ICON_BRIGHTNESS, 40);
        r_shape(x, y, 420, 76, 38, 30, 30, 34, (Uint8)(225 * a), 0, 1, 1);
        if (*t) r_image(*t, x + 28, y + 18, 40, 40, 255, 255, 255, (Uint8)(255 * a), 0);
        r_shape(x + 92, y + 33, 290, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
        if (P.level > 0) r_shape(x + 92, y + 33, fmaxf(10, 290 * P.level), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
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
            if (!film_has(k)) continue;
            film_says(k, s, sizeof s);
            int w = text_w(U.semi, px, s);
            all += (w < most ? w : most) + pad + gap + dot(k);
        }
    } while (all > ROOM && !TALL && most > (tight ? 100 : 240)); /* what's too long gives way: on a TV once */
    float y = PILL_Y;
    for (int k = 0; k < PILLS; k++) {
        char s[180];
        if (!film_has(k)) continue;
        film_says(k, s, sizeof s);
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

int player_says(const VideoInfo *v, char *head, char *note, size_t cap)
{
    *head = *note = 0;
    if (F.next_at) {
        int left = (int)(F.next_at - SDL_GetTicks()) / 1000 + 1;
        snprintf(head, cap, "%s", F.title);
        snprintf(note, cap, T("Следующая серия через %d"), left > 0 ? left : 1);
        return SAYS_NEXT;
    }
    if (F.back_at || (F.asked && F.again)) {
        char server[80] = "";
        snprintf(head, cap, "%s", F.title);
        if (F.by_choice) return SAYS_WAITS;
        if (F.searching) kp_finding(server, sizeof server);
        if (*server) snprintf(note, cap, T("Сервер не отдаёт видео. Пробую «%s»"), server);
        else snprintf(note, cap, "%s", F.searching ? T("Сервер не отдаёт видео. Ищу другой") : T("Видео прервалось. Продолжу с того же места"));
        return SAYS_WAITS;
    }
    if (F.live && !v->shown && SDL_GetTicks() - F.tried_at < CHANNEL_FOR) {
        if (SDL_GetTicks() - F.tried_at > 6000) snprintf(note, cap, "%s", T("Канал запускается, это может занять до минуты"));
        return SAYS_NOTHING;
    }
    if (!F.failed || F.asked) return SAYS_NOTHING;
    snprintf(head, cap, "%s", F.breaks ? T("Видео прервалось") : T("Видео не запустилось"));
    /* the TV says the same of a file that isn't there and of one it can't play */
    if (F.look_status == 403) snprintf(note, cap, "%s", F.searched ? T("Ни один сервер Кинопаба не отдал видео (403). Если включён VPN, проверь его.") : T("Сервер не отдал видео (403). Если включён VPN, проверь его."));
    else if (F.look_status == 404 || F.look_status == 410) snprintf(note, cap, T("Этого файла сейчас нет на сервере (%d)"), F.look_status);
    else snprintf(note, cap, "%s", v->error[0] ? v->error : T("Нет связи с сервером"));
    return SAYS_FAILED;
}

/* Under the system's own views there are only the subtitles, and what a finger does to the film. */
static void draw_under(const VideoInfo *v)
{
    int sample = P.list == SUBS && F.subs >= 0;
    if (v->shown && !v->cast[0] && (F.said[0] || sample)) {
        float foot = 1010 + DOWN - 150 * P.bar, up = places[settings.subs_place]; /* (between the system's bar and its button in the middle) */
        if (TALL) foot = CENTRE + W * 9 / 32.0f + 60, up = 0;
        draw_subs(F.said[0] ? F.said : T("Так выглядят субтитры"), fmaxf(foot - up, 200));
    }
    draw_gestures();
}

void player_draw(const VideoInfo *v)
{
    follow();
    float a = P.bar;
    char s[300], head[300];
    P.hits = 0;
    if (!TALL || F.live) P.lift = 0;
    int says = player_says(v, head, s, sizeof s);
    if (scene_native()) {
        if (!says) draw_under(v);
        return;
    }
    if (U.finger && (F.next_at || F.asked || F.back_at || F.failed)) {
        draw_back(1);
        if (video_casts()) draw_cast(v, 1);
    }
    if (says) {
        put(U.bold, 48, head, W / 2.0f, 440 + MIDDLE, TALL ? ROOM : W - 420, 1, 1);
        if (says == SAYS_WAITS) {
            draw_spinner(W / 2.0f, 540 + MIDDLE, 34, 1);
            put_middle(U.medium, 30, s, 640 + MIDDLE, W - 420, 0.8f);
        } else if (says == SAYS_NEXT) {
            put_middle(U.semi, 36, s, 520 + MIDDLE, 0, 0.9f);
            put_middle(U.medium, 28, U.touch ? T("Коснись экрана, чтобы включить её сразу.") : T("OK включит её сразу, Назад закроет плеер."), 590 + MIDDLE, 0, 0.6f);
        } else {
            float more = put_middle(U.medium, 30, s, 520 + MIDDLE, W - 420, 0.8f);
            put_middle(U.medium, 28, U.touch ? T("Коснись экрана, чтобы попробовать ещё раз.") : T("OK попробует ещё раз. Жёлтая кнопка или 0 покажет журнал."), 600 + MIDDLE + more, 0, 0.6f);
        }
        return;
    }
    if (*s) put_middle(U.medium, 30, s, 640 + MIDDLE, 0, 0.7f);
    if (!v->shown || v->buffering) draw_spinner(W / 2.0f, CENTRE, 34, 1);
    static Tex *scrim;
    if (!scrim) scrim = gfx_gradient(1, 0, 0.86f);
    if (a > 0) r_image(scrim, (float)-U.side, 520 + LOW, W + 2 * U.side, H - 520 - LOW, 255, 255, 255, (Uint8)(255 * a), 0);
    if (v->shown && (F.said[0] || P.list == STYLE)) { /* with a line to look at while they're being changed */
        float foot = 990 + LOW - (P.list == STYLE ? 390 : 310) * a, up = places[settings.subs_place];
        if (TALL) foot = CENTRE + W * 9 / 32.0f + 160, up = 0; /* right below the film, which has bars there */
        draw_subs(F.said[0] ? F.said : T("Так выглядят субтитры"), fmaxf(foot - up, 200));
    }
    if (offered()) {
        const char *what = film_offer_says();
        float w = text_w(U.semi, 30, what) + 76.0f, x = W - LEFT - w, y = 930 + LOW - (TALL ? 296 : 230) * a;
        r_shape(x, y, w, 72, 36, 255, 255, 255, 245, 0, 1, 1);
        put_grey(U.semi, 30, what, x + w / 2, y + 36, 0, 1, 1, 20);
    }
    draw_gestures();
    if (v->cast[0] && P.list < 0) {
        snprintf(s, sizeof s, T("Фильм идёт на экране «%s»"), v->cast);
        float more = put_middle(U.semi, 34, s, CENTRE - (TALL ? 260 : 190), W - 420, 1);
        if (F.subs >= 0) put_middle(U.medium, 28, T("Субтитры видны только здесь"), CENTRE - (TALL ? 206 : 136) + more, W - 420, 0.7f);
    }
    if (a <= 0) return;
    if (U.finger && !F.asked) draw_buttons(v, a);
    put(U.medium, 28, F.p.label, LEFT, 754 + LOW, TALL ? ROOM : W - 420, 0, a * 0.8f);
    put(U.bold, 46, F.title, LEFT, 806 + LOW, TALL ? ROOM : W - 420, 0, a);
    if (F.asked) return;
    if (F.live) {
        if (v->state == VIDEO_PAUSED) put(U.semi, 26, T("Пауза"), LEFT, 868 + LOW, 0, 0, a);
        return;
    }
    const int BAR = 868 + LOW, TIMES = 916 + LOW;
    int at = film_at(v);
    float part = F.length > 0 ? fminf(1, (float)at / F.length) : 0, x = LEFT, w = W - 2 * LEFT;
    r_shape(x, BAR, w, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
    if (part > 0) r_shape(x, BAR, fmaxf(10, w * part), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    if (!P.zone) r_shape(x + w * part - 13, BAR - 8, 26, 26, 13, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    clock_text(s, sizeof s, at);
    int till = v->shown && F.seek_to < 0 ? ahead_till() : -1, now_w = put(U.semi, 26, s, x, TIMES, 0, 0, a);
    if (till >= 0) {
        snprintf(s, sizeof s, T("в запасе %d с"), till > at ? (till - at) / 1000 : 0);
        put(U.medium, 26, s, x + now_w + 24, TIMES, 0, 0, a * 0.6f);
    }
    if (F.length > 0) {
        clock_text(s, sizeof s, F.length);
        int length = put(U.semi, 26, s, x + w, TIMES, 0, 2, a * 0.8f);
        time_t end = time(NULL) + (F.length - at) / 1000;
        struct tm tm;
        if (localtime_r(&end, &tm)) {
            snprintf(s, sizeof s, T("до %d:%02d"), tm.tm_hour, tm.tm_min);
            put(U.medium, 26, s, x + w - length - 24, TIMES, 0, 2, a * 0.6f);
        }
    }
    if (v->state == VIDEO_PAUSED) put(U.semi, 26, T("Пауза"), W / 2.0f, TIMES, 0, 1, a);
    draw_pills(a);
}
