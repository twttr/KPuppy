/* KPuppy, the native prototype: the home screen in the spirit of Home+, signing in, and one film playing.
 * Drawn by Home+'s renderer (homeplus/), in a space of 1920 x 1080. */
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "gfx.h"
#include "kinopub.h"
#include "log.h"
#include "net.h"
#include "title.h"
#include "ui.h"
#include "video.h"

enum { SEEN = 7 };
enum { PANEL_X = 48, PANEL_Y = 616, PANEL_W = W - 2 * PANEL_X, PANEL_H = CARD_H + 72, CARD_X = PANEL_X + 44, CARD_Y = PANEL_Y + 36 };
enum { ROW_PITCH = PANEL_H + 68 };
enum { TAG_ROW = 1, TAG_POSTER, TAG_DETAILS, TAG_PICTURE, TAG_PLAY, TAG_CODE, TAG_POLL, TAG_MARK }; /* (title.h has its own) */
/* LG's own keys, which arrive as numbers in keysym.sym */
enum { KEY_BACK = 482, KEY_YELLOW = 488 };

typedef struct {
    const char *title, *path;
    Item *items;
    Card *cards;
    int n, state, focus, first; /* state: 0 asked, 1 there, 2 empty or failed */
    float x, xv;
} Row;

static Row rows[] = {
    { "Продолжить просмотр", "/v1/watching/movies?subscribed=1" },
    { "Мои сериалы", "/v1/watching/serials?subscribed=1" },
    { "Популярные фильмы", "/v1/items?type=movie&sort=views&perpage=20" },
    { "Новые фильмы", "/v1/items?type=movie&sort=created-&perpage=20" },
    { "Популярные сериалы", "/v1/items?type=serial&sort=views&perpage=20" },
    { "Новые сериалы", "/v1/items?type=serial&sort=created-&perpage=20" },
    { "Новые документальные", "/v1/items?type=documovie&sort=created-&perpage=20" },
    { "Новые концерты", "/v1/items?type=concert&sort=created-&perpage=20" },
};
enum { ROWS = sizeof rows / sizeof *rows };

typedef enum { LOGIN, LOADING, HOME, TITLE, PLAYER } Screen;

static struct {
    SDL_Window *win;
    Tex *scrim_down, *glow;
    Screen screen;
    int gen;                  /* of the rows: an answer to an earlier sign-in's is dropped */
    int row;
    float y, yv;              /* the rows' scroll, in rows */
    Uint32 moved, key_at;     /* the focus's last move; the last key */
    Tex *pic, *pic_old;       /* the picture behind everything, and the one it covers */
    int pic_soft, pic_old_soft, pic_id, pic_asked;
    float pic_in;
    int hero_id;              /* the title whose words are shown */
    float hero_in;
    int hidden, dirty, diagnostics;
    /* signing in */
    int code_shown, code_failed;
    Uint32 poll_at;
    /* playing */
    Play play;
    char play_title[160];
    int play_id, play_asked, play_season, play_video, seek_to, mark_at, address;
    Uint32 seek_at;
    float bar;
    char message[220];
    Uint32 message_until;
} S;

/* ---- the rows ---- */

static Item *focused(void)
{
    Row *r = &rows[S.row];
    return r->state == 1 ? &r->items[r->focus] : NULL;
}

/* What the screen is about. */
static const Item *about(void)
{
    const Item *it = title_item();
    return it ? it : focused();
}

/* Where a row is among those shown. */
static int place(int row)
{
    int n = 0;
    for (int i = 0; i < row; i++) n += rows[i].state != 2;
    return n;
}

void message(const char *s, Uint32 ms)
{
    snprintf(S.message, sizeof S.message, "%s", s);
    S.message_until = SDL_GetTicks() + ms;
    S.dirty = 1;
}

static void ask_rows(void)
{
    S.gen++;
    for (int i = 0; i < ROWS; i++) {
        Row *r = &rows[i];
        for (int k = 0; k < r->n; k++) {
            kp_item_free(&r->items[k]);
            r_tex_free(&r->cards[k].poster);
        }
        free(r->items);
        free(r->cards);
        *r = (Row){ .title = r->title, .path = r->path };
    }
    /* the last asked goes first (net.c), so from the bottom up */
    for (int i = ROWS - 1; i >= 0; i--) job_api(rows[i].path, NULL, TAG_ROW, i, S.gen);
    S.row = 0;
    S.y = S.yv = 0;
    title_close();
    S.screen = LOADING;
}

static void ask_code(void)
{
    title_close();
    S.screen = LOGIN;
    S.code_shown = S.code_failed = 0;
    S.poll_at = 0;
    job_call(kp_ask_code, TAG_CODE);
}

/* Posters of the rows and cards near the focus are kept, the others let go. */
static void keep_posters(void)
{
    int here = place(S.row);
    for (int i = 0; i < ROWS; i++) {
        Row *r = &rows[i];
        int near_row = abs(place(i) - here) <= 1;
        for (int k = 0; k < r->n; k++) {
            Card *c = &r->cards[k];
            int near_card = near_row && k >= r->first - 3 && k < r->first + SEEN + 5;
            if (near_card && !c->asked && !c->failed && r->items[k].poster[0]) {
                c->asked = 1;
                job_image(r->items[k].poster, TAG_POSTER, i * 1000 + k, S.gen, CARD_W * 11 / 10, CARD_H * 11 / 10, i == S.row);
            } else if (!near_card && c->poster) {
                r_tex_free(&c->poster);
                c->asked = 0;
                c->in = 0;
            }
        }
    }
}

static void move(int dx, int dy)
{
    Row *r = &rows[S.row];
    if (dy) {
        int i = S.row + dy;
        while (i >= 0 && i < ROWS && rows[i].state != 1) i += dy;
        if (i < 0 || i >= ROWS) return;
        S.row = i;
    } else {
        if (!strip_move(r->n, &r->focus, &r->first, SEEN, dx)) return;
    }
    S.moved = SDL_GetTicks();
    keep_posters();
}

/* Once the focus rests, its picture: the wide frame, else the poster, blurred. */
static void want_picture(Uint32 now)
{
    const Item *it = about();
    if (!it || (S.screen != HOME && S.screen != TITLE) || now - S.moved < 280) return;
    int at = S.row * 1000 + rows[S.row].focus;
    if (!it->detailed && (!it->wide[0] || !it->plot)) {
        if (S.screen == TITLE) return; /* the page asks by itself */
        if (S.pic_asked == -it->id) return;
        S.pic_asked = -it->id;
        char path[64];
        snprintf(path, sizeof path, "/v1/items/%d?nolinks=1", it->id);
        job_api(path, NULL, TAG_DETAILS, at, S.gen);
    } else if (S.pic_id != it->id && S.pic_asked != it->id) {
        const char *url = it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster;
        S.pic_asked = it->id;
        if (*url) job_image(url, TAG_PICTURE, it->id, !it->wide[0], it->wide[0] ? 1280 : 480, it->wide[0] ? 720 : 270, 1);
    }
}

/* ---- playing ---- */

void play_title(const Item *it, int season, int video)
{
    if (S.play_asked) return;
    char path[64];
    S.play_asked = S.play_id = it->id;
    S.play_season = season;
    S.play_video = video;
    snprintf(S.play_title, sizeof S.play_title, "%s", it->title);
    snprintf(path, sizeof path, "/v1/items/%d", it->id);
    job_api(path, NULL, TAG_PLAY, it->id, S.gen);
    S.dirty = 1;
}

static void start_player(void);

void play_trailer(const Item *it, const char *url)
{
    S.play_id = 0;
    snprintf(S.play_title, sizeof S.play_title, "%s", it->title);
    S.play = (Play){ .n = 1, .label = "Трейлер" };
    strcpy(S.play.from_where[0].kind, "trailer");
    snprintf(S.play.from_where[0].url, sizeof S.play.from_where->url, "%s", url);
    start_player();
}

/* 0: there was nothing new to tell. */
static int mark(void)
{
    VideoInfo v = video_info();
    int s = v.position / 1000;
    if (!S.play_id || s < 5 || abs(s - S.mark_at) < 3) return 0;
    S.mark_at = s;
    char path[160];
    int n = snprintf(path, sizeof path, "/v1/watching/marktime?id=%d&time=%d&video=%d", S.play_id, s, S.play.video);
    if (S.play.season) snprintf(path + n, sizeof path - (size_t)n, "&season=%d", S.play.season);
    say("mark: %d s of video %d, season %d", s, S.play.video, S.play.season);
    job_api(path, NULL, TAG_MARK, 0, 0);
    return 1;
}

static void play_address(int i)
{
    S.address = i;
    say("play: %s, %d of %d", S.play.from_where[i].kind, i + 1, S.play.n);
    video_play(S.play.from_where[i].url, S.play.from * 1000);
}

static void start_player(void)
{
    S.screen = PLAYER;
    S.seek_to = -1;
    S.mark_at = S.play.from;
    S.key_at = SDL_GetTicks();
    S.bar = 1;
    S.dirty = 1;
    play_address(0);
}

static void leave_player(void)
{
    if (S.screen != PLAYER) return;
    int told = mark();
    video_stop();
    S.screen = title_item() ? TITLE : HOME;
    if (!told && S.play_id) title_refresh(); /* (else once the answer is there) */
    S.dirty = 1;
}

static void player_key(SDL_Keycode k)
{
    VideoInfo v = video_info();
    S.key_at = SDL_GetTicks();
    if (k == SDLK_RETURN && (v.state == VIDEO_PLAYING || v.state == VIDEO_PAUSED)) {
        video_pause(v.state == VIDEO_PLAYING);
        if (v.state == VIDEO_PLAYING) mark();
    } else if ((k == SDLK_LEFT || k == SDLK_RIGHT) && v.duration > 0) {
        int from = S.seek_to >= 0 ? S.seek_to : v.position;
        S.seek_to = from + (k == SDLK_LEFT ? -15000 : 15000);
        if (S.seek_to < 0) S.seek_to = 0;
        if (S.seek_to > v.duration - 5000) S.seek_to = v.duration - 5000 > 0 ? v.duration - 5000 : 0;
        S.seek_at = S.key_at;
    }
}

/* ---- answers ---- */

static void take(Result *r)
{
    S.dirty = 1;
    int rows_ask = (r->tag == TAG_ROW || r->tag == TAG_DETAILS || r->tag == TAG_PLAY) && r->b == S.gen;
    if (r->status == 401 && (rows_ask || title_asked(r))) {
        kp_sign_out();
        S.gen++;
        S.play_asked = 0;
        ask_code();
        return;
    }
    if (r->tag >= TAG_TITLE) {
        title_take(r);
        return;
    }
    switch (r->tag) {
    case TAG_ROW: {
        if (r->b != S.gen) return;
        Row *w = &rows[r->a];
        w->items = kp_items(r->body, &w->n);
        w->cards = calloc((size_t)(w->n ? w->n : 1), sizeof *w->cards);
        w->state = w->n ? 1 : 2;
        if (!w->n) say("row %d: nothing (status %d)", r->a, r->status);
        /* the first screen opens once the rows it starts with are known, so nothing moves under the focus */
        int known = 0, any = 0;
        for (int i = 0; i < ROWS; i++) {
            if (rows[i].state && known == i) known++;
            any |= rows[i].state == 1;
        }
        if (S.screen == LOADING && known >= 3 && any) {
            for (S.row = 0; rows[S.row].state != 1 && S.row < ROWS - 1;) S.row++;
            if (rows[S.row].state == 1) {
                S.screen = HOME;
                S.moved = SDL_GetTicks() - 1000;
            }
        } else if (S.screen == LOADING && known == ROWS) {
            message("Кинопаб не отвечает. Нажми OK, чтобы попробовать ещё раз.", 3600000);
        }
        if (S.screen == HOME) keep_posters();
        break;
    }
    case TAG_POSTER: {
        if (r->b != S.gen) return;
        Card *c = &rows[r->a / 1000].cards[r->a % 1000];
        if (r->rgba && !c->poster && c->asked) c->poster = r_tex(r->rgba, r->w, r->h);
        else if (!r->rgba) c->failed = 1;
        keep_posters(); /* (it may have come for a card the focus has left) */
        break;
    }
    case TAG_DETAILS: {
        if (r->b != S.gen) return;
        Item *it = &rows[r->a / 1000].items[r->a % 1000];
        if (!kp_details(r->body, it)) it->detailed = 1; /* what there is will do */
        break;
    }
    case TAG_PICTURE: {
        const Item *it = about();
        if (!it || it->id != r->a) {
            if (S.pic_asked == r->a) S.pic_asked = 0; /* to be asked for again when the focus is back */
            return;
        }
        if (!r->rgba) {
            if (!r->b) ((Item *)it)->wide[0] = 0, S.pic_asked = 0; /* the poster will do */
            return;
        }
        r_tex_free(&S.pic_old);
        S.pic_old = S.pic;
        S.pic_old_soft = S.pic_soft;
        S.pic = r_tex(r->rgba, r->w, r->h);
        S.pic_soft = r->b;
        S.pic_id = r->a;
        S.pic_in = 0;
        break;
    }
    case TAG_PLAY:
        if (r->a != S.play_asked) return;
        S.play_asked = 0;
        if (!kp_play(r->body, S.play_season, S.play_video, &S.play)) {
            message(r->status == 200 ? "У этого названия нет видео" : "Кинопаб не отвечает", 5000);
            return;
        }
        start_player();
        break;
    case TAG_MARK:
        say("mark: %.60s", r->body ? r->body : "no answer");
        if (S.screen == TITLE) title_refresh();
        break;
    case TAG_CODE:
        S.code_shown = r->status == 200;
        S.code_failed = !S.code_shown;
        S.poll_at = SDL_GetTicks() + (Uint32)(S.code_shown ? kp_code.interval : 10) * 1000;
        break;
    case TAG_POLL:
        if (r->status == 200) ask_rows();
        else if (r->status == 202) S.poll_at = SDL_GetTicks() + (Uint32)kp_code.interval * 1000;
        else ask_code();
        break;
    }
}

/* ---- drawing ---- */

/* 0 to 1 with no visible edge where it begins or ends. */
static float soft_step(float t)
{
    t = fmaxf(0, fminf(1, t));
    return t * t * (3 - 2 * t);
}

/* Darkens the picture behind everything where the words go: from the left, the foot and the top. Done to the picture itself, on
 * the worker, as a layer over the whole screen takes the TV's GPU 4 ms of a frame's 16. */
static void darken(Result *r)
{
    if (r->tag != TAG_PICTURE) return;
    float s = fmaxf((float)W / r->w, (float)H / r->h); /* where r_cover() puts it */
    float x0 = (r->w - W / s) / 2, y0 = (r->h - H / s) / 4;
    float *left = malloc((size_t)r->w * sizeof *left);
    if (!left) return;
    for (int x = 0; x < r->w; x++) left[x] = 1 - 0.9f * soft_step(1 - (x - x0) * s / 1750);
    for (int y = 0; y < r->h; y++) {
        float at = (y - y0) * s, keep = (1 - 0.82f * soft_step((at - 330) / (H - 330))) * (1 - 0.4f * soft_step(1 - at / 200));
        unsigned char *p = r->rgba + (size_t)y * r->w * 4;
        for (int x = 0; x < r->w; x++, p += 4)
            for (int k = 0; k < 3; k++) p[k] = (unsigned char)(p[k] * keep * left[x] + 0.5f);
    }
    free(left);
}

/* shade: 1, or less for a darker picture. */
static void draw_behind(float shade, float in)
{
    if (!S.pic || S.screen == LOGIN || S.screen == LOADING || (!S.pic_old && in < 1)) r_fill(12, 12, 15, 255);
    if (S.screen == LOGIN || S.screen == LOADING || !S.pic) {
        r_image(S.glow, -500, -700, 1700, 1500, 176, 34, 46, 120, 0);
        r_image(S.glow, 900, 300, 1500, 1300, 40, 60, 150, 110, 0);
    }
    if (S.screen == LOGIN || S.screen == LOADING) return;
    if (S.pic_old) r_cover_shaded(S.pic_old, 0, 0, W, H, (Uint8)(255 * shade), 255);
    if (S.pic) r_cover_shaded(S.pic, 0, 0, W, H, (Uint8)(255 * shade), (Uint8)(255 * in));
}

static void draw_clock(void)
{
    char s[8];
    time_t t = time(NULL);
    struct tm tm;
    if (!localtime_r(&t, &tm)) return;
    strftime(s, sizeof s, "%H:%M", &tm);
    glass(W - 48 - 130, 52, 130, 57, 28.5f, 1, 1);
    put(U.semi, 28, s, W - 48 - 65, 80, 0, 1, 1);
}

static void draw_hero(void)
{
    Item *it = NULL;
    for (int i = 0; i < ROWS && !it; i++)
        for (int k = 0; k < rows[i].n && !it; k++)
            if (rows[i].items[k].id == S.hero_id) it = &rows[i].items[k];
    /* the row it's in now may say more than the first one it's found in */
    Item *f = focused();
    if (f && f->id == S.hero_id) it = f;
    if (!it) return;
    draw_about(it, 520, S.hero_in);
}

static void draw_card(Row *r, int k, float x, float y, float alpha)
{
    Card *c = &r->cards[k];
    draw_picture(c->poster, c->failed || !r->items[k].poster[0] ? r->items[k].title : NULL, x, y, CARD_W, CARD_H, 0.12f, c->s, c->in, alpha);
}

static void draw_rows(void)
{
    for (int i = 0; i < ROWS; i++) {
        Row *r = &rows[i];
        if (r->state == 2) continue;
        float d = place(i) - S.y, y = d * ROW_PITCH;
        /* a row that has gone up clears the way for the words above */
        float alpha = d < 0 ? fmaxf(0, 1 + d * 2.2f) : 1;
        if (alpha <= 0 || PANEL_Y + y - 60 > H) continue;
        put(U.semi, 30, r->title, LEFT, PANEL_Y - 28 + y, 0, 0, alpha * (0.62f + 0.38f * fmaxf(0, 1 - fabsf(d))));
        for (int pass = 0; pass < 2; pass++) { /* the focused card over its neighbours */
            for (int k = 0; k < (r->state ? r->n : SEEN); k++) {
                float x = CARD_X + k * PITCH - r->x * PITCH;
                if (x < -CARD_W || x > W) continue;
                /* the panel's ends: a card passes out of sight there */
                float edge = fminf((x - PANEL_X + 60) / 90, (PANEL_X + PANEL_W + 60 - x - CARD_W) / 90);
                float a = alpha * fmaxf(0, fminf(1, edge));
                if (a <= 0) continue;
                if (!r->state) {
                    if (!pass) r_shape(x, CARD_Y + y, CARD_W, CARD_H, 16, 58, 58, 66, (Uint8)(110 * a), 0, 1, 1);
                } else if ((k == r->focus) == pass) {
                    draw_card(r, k, x, CARD_Y + y, a);
                }
            }
        }
    }
}

static void draw_login(void)
{
    put(U.bold, 60, "Вход в Кинопаб", W / 2.0f, 250, 0, 1, 1);
    if (S.code_failed) {
        put(U.medium, 32, "Кинопаб не отвечает. Пробую ещё раз.", W / 2.0f, 520, 0, 1, 0.8f);
        return;
    }
    if (!S.code_shown) {
        draw_spinner(W / 2.0f, 540, 30, 1);
        return;
    }
    put(U.medium, 32, "Открой на телефоне или компьютере", W / 2.0f, 350, 0, 1, 0.75f);
    put(U.semi, 40, kp_code.address, W / 2.0f, 410, 1600, 1, 1);
    glass(W / 2.0f - 420, 490, 840, 230, 60, 0.6f, 1);
    put(U.bold, 120, kp_code.user_code, W / 2.0f, 605, 780, 1, 1);
    put(U.medium, 32, "и введи этот код. Дальше всё произойдёт само.", W / 2.0f, 800, 0, 1, 0.75f);
}

static void draw_player(const VideoInfo *v)
{
    float a = S.bar;
    if (v->state == VIDEO_FAILED) {
        put(U.bold, 48, "Видео не запустилось", W / 2.0f, 440, 0, 1, 1);
        put(U.medium, 30, v->error, W / 2.0f, 520, 1500, 1, 0.8f);
        put(U.medium, 28, "Жёлтая кнопка или 0 покажет журнал. Назад закроет плеер.", W / 2.0f, 600, 0, 1, 0.6f);
        return;
    }
    if (!v->shown || v->buffering) draw_spinner(W / 2.0f, 540, 34, 1);
    if (a <= 0) return;
    r_image(S.scrim_down, 0, 620, W, H - 620, 255, 255, 255, (Uint8)(255 * a), 0);
    put(U.bold, 46, S.play_title, LEFT, 880, 1500, 0, a);
    put(U.medium, 28, S.play.label, LEFT, 826, 1500, 0, a * 0.8f);
    int at = S.seek_to >= 0 ? S.seek_to : v->position;
    float part = v->duration > 0 ? fminf(1, (float)at / v->duration) : 0, x = LEFT, w = W - 2 * LEFT;
    r_shape(x, 946, w, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
    if (part > 0) r_shape(x, 946, fmaxf(10, w * part), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    r_shape(x + w * part - 13, 938, 26, 26, 13, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    char s[24];
    clock_text(s, sizeof s, at);
    put(U.semi, 26, s, x, 996, 0, 0, a);
    if (v->duration > 0) {
        clock_text(s, sizeof s, v->duration);
        put(U.semi, 26, s, x + w, 996, 0, 2, a * 0.8f);
    }
    put(U.semi, 26, v->state == VIDEO_PAUSED ? "Пауза" : "", W / 2.0f, 996, 0, 1, a);
}

static struct Pace {
    unsigned frames, late;
    float work, worst; /* ms of the app's own work per frame: an average, the most */
} pace[PLAYER + 1]; /* by screen */

static int resident_mb(void)
{
    long pages = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) {
        if (fscanf(f, "%*d %ld", &pages) != 1) pages = 0;
        fclose(f);
    }
    return (int)(pages * (sysconf(_SC_PAGESIZE) / 1024) / 1024);
}

static void draw_diagnostics(void)
{
    char s[240];
    const struct Pace P = pace[S.screen];
    r_shape(40, 40, W - 80, H - 80, 30, 0, 0, 0, 243, 0, 1, 1);
    snprintf(s, sizeof s, "Кадров: %u, опоздало: %u, работа на кадр: %.1f мс, худший: %.1f мс, память: %d МБ, картинки: %d МБ", P.frames, P.late,
             P.work, P.worst, resident_mb(), (int)(r_texture_bytes(NULL) >> 20));
    put(U.semi, 27, s, 80, 90, W - 160, 0, 1);
    for (int i = 0; log_line(i, s, sizeof s); i++) put(U.medium, 23, s, 80, 145 + i * 36, W - 160, 0, 0.85f);
}

static void update(float dt, const VideoInfo *v)
{
    Uint32 now = SDL_GetTicks();
    Item *it = focused();
    U.spin = fmodf(U.spin + dt, 1);
    spring(&S.y, &S.yv, (float)place(S.row), 0.5f, 1, dt);
    for (int i = 0; i < ROWS; i++) {
        Row *r = &rows[i];
        spring(&r->x, &r->xv, (float)r->first, 0.45f, 1, dt);
        for (int k = 0; k < r->n; k++) {
            int on = i == S.row && k == r->focus;
            spring(&r->cards[k].s, &r->cards[k].sv, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
            if (r->cards[k].poster) fade(&r->cards[k].in, 1, 0.25f, dt);
        }
    }
    if (S.screen == TITLE) title_update(dt);
    if (S.pic) fade(&S.pic_in, 1, 0.45f, dt);
    if (S.pic_in >= 1) r_tex_free(&S.pic_old);
    /* the words leave at once, and the next come when the focus rests */
    if (it && it->id != S.hero_id) {
        fade(&S.hero_in, 0, 0.1f, dt);
        if (S.hero_in <= 0 && now - S.moved > 90) S.hero_id = it->id;
        moving = 1;
    } else {
        fade(&S.hero_in, 1, 0.22f, dt);
    }
    int bar = v->state != VIDEO_PLAYING || !v->shown || S.seek_to >= 0 || now - S.key_at < 4000;
    fade(&S.bar, (float)bar, 0.25f, dt);
}

static void render(float dt, const VideoInfo *v)
{
    moving = 0;
    update(dt, v);
    if (S.screen == PLAYER && v->shown) {
        r_frame_begin_clear();
        draw_player(v);
    } else {
        r_use_backdrop(0);
        r_backdrop_note();
        /* under glass a picture comes in in four steps: a new backdrop each time costs 5 ms. A blurred one is seen whole */
        float in = S.pic_soft || S.pic_old_soft ? S.pic_in : floorf(S.pic_in * 4) / 4;
        draw_behind(1, in);
        if (!r_backdrop_unchanged(0) || U.measure) {
            r_backdrop_begin(0);
            draw_behind(1, in);
            r_backdrop_end();
        }
        part("backdrop (only when it changes)");
        r_frame_begin(12, 12, 15);
        /* a poster in place of a wide frame is shown blurred */
        float soft = (S.pic && S.pic_soft ? S.pic_in : 0) + (S.pic_old && S.pic_old_soft ? 1 - S.pic_in : 0);
        U.blurred = S.screen == HOME || S.screen == TITLE ? fminf(1, soft) : 0;
        if (S.screen == PLAYER) {
            r_backdrop_image(1, 255, 90);
            draw_player(v);
        } else if (S.screen == HOME || S.screen == TITLE) {
            /* a title's page has more to read over the picture, and more yet further down */
            float shade = S.screen == TITLE ? 0.72f - 0.32f * title_down() : 1;
            if (soft < 1) draw_behind(shade, S.pic_in);
            if (soft > 0) r_backdrop_image(1, (Uint8)(255 * fminf(1, soft)), soft < 1 ? 0 : (Uint8)(255 * (1 - shade)));
            part("behind");
            draw_clock();
            if (S.screen == TITLE) {
                title_draw();
            } else {
                draw_hero();
                part("words");
                r_glass_edge(&(Glass){ .x = PANEL_X, .y = PANEL_Y, .w = PANEL_W, .h = PANEL_H, .radius = 58, .lens = 1, .light_x = -0.6f, .light_y = -0.8f, .alpha = 1, .blurred = U.blurred }, 60);
                part("panel");
                draw_rows();
                part("rows");
            }
            if (S.play_asked) {
                glass(W / 2.0f - 70, 330, 140, 140, 40, 1, 1);
                draw_spinner(W / 2.0f, 400, 34, 1);
            }
        } else {
            draw_behind(1, S.pic_in);
            if (S.screen == LOGIN) draw_login();
            else if (!S.message[0]) draw_spinner(W / 2.0f, 540, 34, 1);
        }
    }
    if (S.message[0]) {
        if ((Sint32)(S.message_until - SDL_GetTicks()) <= 0) {
            S.message[0] = 0;
        } else {
            float half = fminf(1500, (float)text_w(U.semi, 30, S.message)) / 2 + 40;
            r_shape(W / 2.0f - half, 505, 2 * half, 74, 37, 20, 20, 24, 235, 0, 1, 1);
            put(U.semi, 30, S.message, W / 2.0f, 542, 1500, 1, 1);
        }
    }
    if (S.diagnostics) draw_diagnostics();
    ui_words_clean();
}

/* ---- keys ---- */

static int is_back(SDL_Keycode k) { return k == SDLK_ESCAPE || k == SDLK_AC_BACK || k == SDLK_BACKSPACE || k == KEY_BACK; }

/* LG's SDL puts the scancode where the key's code should be. */
static SDL_Keycode remote_key(SDL_Keycode k)
{
    switch (k) {
    case SDL_SCANCODE_RIGHT: return SDLK_RIGHT;
    case SDL_SCANCODE_LEFT: return SDLK_LEFT;
    case SDL_SCANCODE_DOWN: return SDLK_DOWN;
    case SDL_SCANCODE_UP: return SDLK_UP;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDLK_KP_ENTER: return SDLK_RETURN;
    case SDL_SCANCODE_0: return SDLK_0;
    case SDL_SCANCODE_AC_BACK: return SDLK_AC_BACK;
    default: return k;
    }
}

/* 0: the app ends. */
static int key(SDL_Keycode sym, int scancode)
{
    SDL_Keycode k = remote_key(sym);
    S.dirty = 1;
    if (k == SDLK_0 || ((k == KEY_YELLOW || k == SDLK_y) && !(S.screen == TITLE && !S.diagnostics && title_yellow()))) {
        S.diagnostics = !S.diagnostics;
        return 1;
    }
    if (k == KEY_YELLOW || k == SDLK_y) return 1;
    if (S.diagnostics && is_back(k)) {
        S.diagnostics = 0;
        return 1;
    }
    int arrow = k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN;
    if (!arrow && k != SDLK_RETURN && !is_back(k)) {
        say("key %d (scancode %d) does nothing", (int)sym, scancode);
        return 1;
    }
    if (S.screen == PLAYER) {
        if (is_back(k)) leave_player();
        else player_key(k);
        return 1;
    }
    if (S.play_asked) {
        if (is_back(k)) S.play_asked = 0;
        return 1;
    }
    if (S.screen == TITLE) {
        title_key(is_back(k) ? SDLK_ESCAPE : k);
        if (!title_item()) S.screen = HOME;
        return 1;
    }
    if (is_back(k)) return 0;
    if (S.screen == LOADING && k == SDLK_RETURN && S.message[0]) {
        S.message[0] = 0;
        ask_rows();
    }
    if (S.screen != HOME) return 1;
    if (k == SDLK_RETURN) {
        if (!focused()) return 1;
        title_open(focused());
        S.screen = TITLE;
    } else move((k == SDLK_RIGHT) - (k == SDLK_LEFT), (k == SDLK_DOWN) - (k == SDLK_UP));
    return 1;
}

/* The pointer: the card under it takes the focus. */
static int point(int x, int y)
{
    if (S.screen == TITLE && !S.play_asked) {
        S.dirty = 1;
        return title_point(x, y);
    }
    if (S.screen != HOME || S.play_asked || y < CARD_Y || y > CARD_Y + CARD_H) return 0;
    Row *r = &rows[S.row];
    float at = (x - CARD_X) / (float)PITCH + r->first;
    int k = (int)floorf(at);
    if (r->state != 1 || k < r->first || k >= r->first + SEEN || k >= r->n || (at - k) * PITCH > CARD_W) return 0;
    if (k != r->focus) {
        r->focus = k; /* (the row stays put, or it would run away under the pointer) */
        S.moved = SDL_GetTicks();
        S.dirty = 1;
    }
    return 1;
}

static void hide(int hidden)
{
    if (S.hidden == hidden) return;
    say(hidden ? "in the background" : "back in front");
    S.hidden = hidden;
    S.dirty = 1;
    if (hidden) leave_player(); /* there's one video plane for all apps */
}

/* ---- start ---- */

/* Where the sign-in is kept: the first of these that can be written. */
static const char *data_dir(const char *base)
{
    static char dir[500];
    const char *home = getenv("HOME"), *set = getenv("KPUPPY_DATA");
    char *pref = SDL_GetPrefPath("KPuppy", "prototype");
    char list[5][500] = { "" };
    snprintf(list[0], sizeof list[0], "%s", set ? set : "");
    snprintf(list[1], sizeof list[1], "%s", pref ? pref : "");
    if (home) snprintf(list[2], sizeof list[2], "%s/.kpuppy-prototype", home);
    snprintf(list[3], sizeof list[3], "%sdata", base);
    /* on a TV none of those can be written; this one can, and outlives a restart. Every app can write beside it, so the
     * folder has to be this app's own */
    strcpy(list[4], "/media/developer/com.kpuppy.prototype");
    SDL_free(pref);
    for (int i = 0; i < 5; i++) {
        struct stat st;
        if (!list[i][0]) continue;
        mkdir(list[i], 0700);
        if (lstat(list[i], &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == geteuid() && access(list[i], W_OK) == 0) {
            strcpy(dir, list[i]);
            say("data in %s", dir);
            return dir;
        }
    }
    say("nowhere to keep the sign-in");
    return "/tmp";
}

static Font *font(const char *base, const char *name)
{
    char path[600];
    snprintf(path, sizeof path, "%sassets/fonts/Inter-%s.ttf", base, name);
    return font_load(path);
}

#include "script.h"

int main(void)
{
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_BACK", "true"); /* Back comes to the app */
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_EXIT", "true");
    SDL_SetHint("SDL_WEBOS_CURSOR_SLEEP_TIME", "5000");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        say("SDL: %s", SDL_GetError());
        return 1;
    }
    SDL_version sdl;
    SDL_GetVersion(&sdl);
    say("KPuppy, native prototype; SDL %d.%d.%d", sdl.major, sdl.minor, sdl.patch);
    r_gl_attributes();
    S.win = SDL_CreateWindow("KPuppy", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | (getenv("KPUPPY_SCRIPT") ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP));
    if (!S.win || !r_init(S.win, W, H)) {
        say("window or OpenGL ES: %s", SDL_GetError());
        return 1;
    }
    int alpha = 0;
    SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &alpha);
    say("%s, alpha %d bits", r_gl_info(0), alpha);
    char *found = SDL_GetBasePath(), base[400], ca[460];
    snprintf(base, sizeof base, "%s", found ? found : "./");
    SDL_free(found);
    U.medium = font(base, "Medium");
    U.semi = font(base, "SemiBold");
    U.bold = font(base, "Bold");
    if (!U.medium || !U.semi || !U.bold) {
        say("fonts are missing");
        return 1;
    }
    S.scrim_down = gfx_gradient(1, 0, 0.82f);
    S.glow = gfx_glow(256, 256);
    snprintf(ca, sizeof ca, "%sassets/cacert.pem", base);
    kp_init(data_dir(base));
    net_decoded = darken;
    net_start(ca);
    video_see_through(S.win);
    video_start();
    if (kp_signed_in()) ask_rows();
    else ask_code();

    Uint64 tick = SDL_GetPerformanceFrequency(), last = 0;
    Uint32 second = 0;
    int running = 1;
    while (running) {
        SDL_Event e;
        int wait = moving || S.dirty ? 0 : S.hidden ? 500 : S.screen == PLAYER ? 100 : 60;
        int got = wait ? SDL_WaitEventTimeout(&e, wait) : SDL_PollEvent(&e);
        for (; got; got = SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_KEYDOWN:
                if (!key(e.key.keysym.sym, (int)e.key.keysym.scancode)) running = 0;
                break;
            case SDL_MOUSEMOTION: point(e.motion.x, e.motion.y); break;
            case SDL_MOUSEBUTTONDOWN:
                if ((S.screen != HOME && S.screen != TITLE) || point(e.button.x, e.button.y)) key(SDLK_RETURN, 0);
                break;
            case SDL_MOUSEWHEEL: if ((S.screen == HOME || S.screen == TITLE) && e.wheel.y) key(e.wheel.y < 0 ? SDLK_DOWN : SDLK_UP, 0); break;
            case SDL_APP_DIDENTERBACKGROUND: hide(1); break;
            case SDL_APP_DIDENTERFOREGROUND: hide(0); break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_HIDDEN || e.window.event == SDL_WINDOWEVENT_MINIMIZED) hide(1);
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || e.window.event == SDL_WINDOWEVENT_SHOWN || e.window.event == SDL_WINDOWEVENT_RESTORED) hide(0);
                break;
            }
        }
        Uint32 now = SDL_GetTicks();
        /* while something moves, one answer a frame: a picture takes milliseconds to hand to the GPU */
        for (Result *r; (r = net_poll());) {
            take(r);
            result_free(r);
            if (moving) break;
        }
        if (S.poll_at && S.screen == LOGIN && (Sint32)(now - S.poll_at) >= 0) {
            S.poll_at = 0;
            if (S.code_shown) job_call(kp_poll_code, TAG_POLL);
            else ask_code();
        }
        want_picture(now);
        VideoInfo v = video_info();
        if (S.screen == PLAYER) {
            if (S.seek_to >= 0 && S.seek_at && now - S.seek_at > 500) {
                video_seek(S.seek_to);
                S.seek_at = 0;
                S.key_at = now;
            } else if (S.seek_to >= 0 && !S.seek_at && (abs(v.position - S.seek_to) < 5000 || now - S.key_at > 6000)) {
                S.seek_to = -1;
            }
            if (v.state == VIDEO_FAILED && !v.shown && S.address + 1 < S.play.n) play_address(S.address + 1);
            if (v.state == VIDEO_ENDED) leave_player();
            if (v.position / 1000 - S.mark_at > 60) mark();
        }
        if (now - second > 1000) { /* the clock, the film's time */
            second = now;
            S.dirty = 1;
        }
        running &= script(now);
        if (S.hidden || !(moving || S.dirty)) {
            last = 0;
            if (!wait) SDL_Delay(10);
            if (S.hidden) S.dirty = 0;
            continue;
        }
        Uint64 t0 = SDL_GetPerformanceCounter();
        double gap = last ? (double)(t0 - last) / tick : 1 / 60.0;
        last = t0;
        S.dirty = 0;
        /* whole refreshes, so even motion is even however late the loop woke */
        render((float)fmin(0.1, fmax(1, floor(gap * 60 + 0.5)) / 60), &v);
        double work = (double)(SDL_GetPerformanceCounter() - t0) / tick * 1000;
        static const char *const name[] = { "signing in", "loading", "home", "title", "player" };
        static int first;
        struct Pace *p = &pace[S.screen];
        p->frames++;
        p->late += gap > 0.025;
        p->work += ((float)work - p->work) / (p->frames < 200 ? p->frames : 200);
        if (p->frames > 30 && work > p->worst) p->worst = (float)work;
        if (!first++) say("first frame %.2f s after SDL's start", SDL_GetTicks() / 1000.0);
        if (p->frames % 300 == 0) say("%s: frames %u, late %u, work %.1f ms, worst %.1f ms, memory %d MB", name[S.screen], p->frames, p->late, p->work, p->worst, resident_mb());
        r_present();
        if (!moving) last = 0;
    }
    video_quit();
    say("the end; memory %d MB", resident_mb());
    SDL_Quit();
    _exit(0); /* the workers may be in the middle of a request */
}
