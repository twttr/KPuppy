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
#include "video.h"

enum { W = 1920, H = 1080 };
enum { CARD_W = 212, CARD_H = 318, GAP = 42, PITCH = CARD_W + GAP, SEEN = 7 };
enum { PANEL_X = 48, PANEL_Y = 616, PANEL_W = W - 2 * PANEL_X, PANEL_H = CARD_H + 72, CARD_X = PANEL_X + 44, CARD_Y = PANEL_Y + 36 };
enum { ROW_PITCH = PANEL_H + 68, LEFT = 92 };
enum { TAG_ROW = 1, TAG_POSTER, TAG_DETAILS, TAG_PICTURE, TAG_PLAY, TAG_CODE, TAG_POLL, TAG_MARK };
/* LG's own keys, which arrive as numbers in keysym.sym */
enum { KEY_BACK = 482, KEY_YELLOW = 488 };

typedef struct {
    Tex *poster;
    int asked, failed;
    float s, sv, in; /* grown when focused; faded in */
} Card;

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

typedef enum { LOGIN, LOADING, HOME, PLAYER } Screen;

static struct {
    SDL_Window *win;
    Font *medium, *semi, *bold;
    Tex *scrim_left, *scrim_down, *scrim_top, *glow;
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
    int play_id, play_asked, seek_to, mark_at, address;
    Uint32 seek_at;
    float bar, spin;
    char message[220];
    Uint32 message_until;
} S;

/* ---- words ---- */

typedef struct {
    Tex *t;
    Font *f;
    int px, max, w, h;
    Uint32 used; /* when: those nobody draws any more go */
    char *s;
} Word;
static Word words[160];

/* A text's texture, made once and kept while it's in use. */
static Word *word(Font *f, int px, const char *s, int max)
{
    Word *old = &words[0];
    if (!s || !*s) return NULL;
    for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
        Word *w = &words[i];
        if (w->s && w->f == f && w->px == px && w->max == max && !strcmp(w->s, s)) {
            w->used = SDL_GetTicks();
            return w;
        }
        if (w->used < old->used) old = w;
    }
    r_tex_free(&old->t);
    free(old->s);
    *old = (Word){ .f = f, .px = px, .max = max, .used = SDL_GetTicks(), .s = strdup(s) };
    old->t = text_render(f, (float)px, s, max, &old->w, &old->h);
    return old;
}

/* Draws it from x (align 0), about x (1) or up to x (2), its middle at y. Returns its width. */
static int put(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha)
{
    Word *w = alpha > 0.004f ? word(f, px, s, max) : NULL;
    if (!w || !w->t) return 0;
    r_image(w->t, roundf(x - align * w->w / 2.0f), roundf(y - w->h / 2.0f), (float)w->w, (float)w->h, 255, 255, 255, (Uint8)(alpha * 255), 0);
    return w->w;
}

static int put_lines(Font *f, int px, const char *s, float x, float y, int max, int lines, float step, float alpha, int measure)
{
    char line[600];
    int n = 0;
    while (s && *s && n < lines) {
        s = text_wrap(f, (float)px, max, s, line, sizeof line, n == lines - 1);
        if (!measure) put(f, px, line, x, y + n * step, max, 0, alpha);
        n++;
    }
    return n;
}

/* ---- motion ---- */

static int moving;

static void spring(float *x, float *v, float to, float response, float damping, float dt)
{
    if (*x == to && *v == 0) return;
    float k = 2 * (float)M_PI / response, c = 2 * damping * k;
    k *= k;
    int n = (int)ceilf(dt * 240);
    for (int i = 0; i < n; i++) {
        *v += (-k * (*x - to) - c * *v) * dt / n;
        *x += *v * dt / n;
    }
    if (fabsf(*x - to) < 0.0005f && fabsf(*v) < 0.005f) {
        *x = to;
        *v = 0;
    } else {
        moving = 1;
    }
}

static void fade(float *x, float to, float seconds, float dt)
{
    if (*x == to) return;
    float step = dt / seconds;
    *x = *x < to ? fminf(to, *x + step) : fmaxf(to, *x - step);
    if (*x != to) moving = 1;
}

/* ---- the rows ---- */

static Item *focused(void)
{
    Row *r = &rows[S.row];
    return r->state == 1 ? &r->items[r->focus] : NULL;
}

/* Where a row is among those shown. */
static int place(int row)
{
    int n = 0;
    for (int i = 0; i < row; i++) n += rows[i].state != 2;
    return n;
}

static void message(const char *s, Uint32 ms)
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
    for (int i = ROWS - 1; i >= 0; i--) job_api(rows[i].path, TAG_ROW, i, S.gen);
    S.row = 0;
    S.y = S.yv = 0;
    S.screen = LOADING;
}

static void ask_code(void)
{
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
        int f = r->focus + dx;
        if (f < 0 || f >= r->n) return;
        r->focus = f;
        /* one more card stays in sight on the side it moves to */
        int most = r->n > SEEN ? r->n - SEEN : 0;
        if (f <= r->first) r->first = f > 0 ? f - 1 : 0;
        if (f >= r->first + SEEN - 1) r->first = f - SEEN + 2;
        if (r->first > most) r->first = most;
    }
    S.moved = SDL_GetTicks();
    keep_posters();
}

/* Once the focus rests, its picture: the wide frame, else the poster, blurred. */
static void want_picture(Uint32 now)
{
    Item *it = focused();
    if (!it || S.screen != HOME || now - S.moved < 180) return;
    int at = S.row * 1000 + rows[S.row].focus;
    if (!it->detailed && (!it->wide[0] || !it->plot)) {
        if (S.pic_asked == -it->id) return;
        S.pic_asked = -it->id;
        char path[64];
        snprintf(path, sizeof path, "/v1/items/%d?nolinks=1", it->id);
        job_api(path, TAG_DETAILS, at, S.gen);
    } else if (S.pic_id != it->id && S.pic_asked != it->id) {
        const char *url = it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster;
        S.pic_asked = it->id;
        if (*url) job_image(url, TAG_PICTURE, it->id, !it->wide[0], it->wide[0] ? 1280 : 480, it->wide[0] ? 720 : 270, 1);
    }
}

/* ---- playing ---- */

static void open_title(void)
{
    Item *it = focused();
    if (!it || S.play_asked) return;
    char path[64];
    S.play_asked = S.play_id = it->id;
    snprintf(path, sizeof path, "/v1/items/%d", it->id);
    job_api(path, TAG_PLAY, it->id, S.gen);
    S.dirty = 1;
}

static void mark(void)
{
    VideoInfo v = video_info();
    int s = v.position / 1000;
    if (s < 5 || abs(s - S.mark_at) < 3) return;
    S.mark_at = s;
    char path[160];
    int n = snprintf(path, sizeof path, "/v1/watching/marktime?id=%d&time=%d&video=%d", S.play_id, s, S.play.video);
    if (S.play.season) snprintf(path + n, sizeof path - (size_t)n, "&season=%d", S.play.season);
    job_api(path, TAG_MARK, 0, 0);
}

static void play_address(int i)
{
    S.address = i;
    say("play: %s, %d of %d", S.play.from_where[i].kind, i + 1, S.play.n);
    video_play(S.play.from_where[i].url, S.play.from * 1000);
}

static void leave_player(void)
{
    if (S.screen != PLAYER) return;
    mark();
    video_stop();
    S.screen = HOME;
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
    if (r->status == 401 && (r->tag == TAG_ROW || r->tag == TAG_DETAILS || r->tag == TAG_PLAY) && r->b == S.gen) {
        kp_sign_out();
        S.gen++;
        S.play_asked = 0;
        ask_code();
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
        Item *it = focused();
        if (!it || it->id != r->a) {
            if (S.pic_asked == r->a) S.pic_asked = 0; /* to be asked for again when the focus is back */
            return;
        }
        if (!r->rgba) {
            if (!r->b) it->wide[0] = 0, S.pic_asked = 0; /* the poster will do */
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
        if (!kp_play(r->body, &S.play)) {
            message(r->status == 200 ? "У этого названия нет видео" : "Кинопаб не отвечает", 5000);
            return;
        }
        S.screen = PLAYER;
        S.seek_to = -1;
        S.mark_at = S.play.from;
        S.key_at = SDL_GetTicks();
        S.bar = 1;
        play_address(0);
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

static void draw_behind(void)
{
    r_fill(12, 12, 15, 255);
    if (S.screen == LOGIN || S.screen == LOADING || !S.pic) {
        r_image(S.glow, -500, -700, 1700, 1500, 176, 34, 46, 120, 0);
        r_image(S.glow, 900, 300, 1500, 1300, 40, 60, 150, 110, 0);
    }
    if (S.screen == LOGIN || S.screen == LOADING) return;
    if (S.pic_old) r_cover(S.pic_old, 0, 0, W, H, 255, 0);
    if (S.pic) r_cover(S.pic, 0, 0, W, H, (Uint8)(255 * S.pic_in), 0);
    r_image(S.scrim_left, 0, 0, 1400, H, 255, 255, 255, 255, 0);
    r_image(S.scrim_down, 0, 330, W, H - 330, 255, 255, 255, 255, 0);
    r_image(S.scrim_top, 0, 0, W, 200, 255, 255, 255, 255, 0);
}

static void glass(float x, float y, float w, float h, float radius, float legible, float alpha)
{
    Glass g = { .x = x, .y = y, .w = w, .h = h, .radius = radius, .legible = legible, .lens = 1, .light_x = -0.6f, .light_y = -0.8f, .alpha = alpha };
    r_glass(&g);
}

static void draw_clock(void)
{
    char s[8];
    time_t t = time(NULL);
    struct tm tm;
    if (!localtime_r(&t, &tm)) return;
    strftime(s, sizeof s, "%H:%M", &tm);
    glass(W - 48 - 130, 52, 130, 57, 28.5f, 1, 1);
    put(S.semi, 28, s, W - 48 - 65, 80, 0, 1, 1);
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
    float a = S.hero_in;
    char meta[420] = "", part[60];
#define ADD(...) do { snprintf(part, sizeof part, __VA_ARGS__); if (*part) { size_t n = strlen(meta); snprintf(meta + n, sizeof meta - n, "%s%s", n ? "  ·  " : "", part); } } while (0)
    if (it->year) ADD("%d", it->year);
    size_t n = strlen(meta);
    if (it->genres[0]) snprintf(meta + n, sizeof meta - n, "%s%s", n ? "  ·  " : "", it->genres);
    n = strlen(meta);
    if (it->countries[0]) snprintf(meta + n, sizeof meta - n, "%s%s", n ? "  ·  " : "", it->countries);
    if (it->minutes >= 60) ADD("%d ч %02d мин", it->minutes / 60, it->minutes % 60);
    else if (it->minutes) ADD("%d мин", it->minutes);
    if (it->kinopoisk > 0) ADD("КП %.1f", it->kinopoisk);
    if (it->imdb > 0) ADD("IMDb %.1f", it->imdb);
#undef ADD
    /* from the bottom up, so its foot stays where it is */
    int plot = put_lines(S.medium, 27, it->plot, 0, 0, 1000, 4, 0, 0, 1);
    float y = 520 - (plot - 1) * 38;
    if (plot) put_lines(S.medium, 27, it->plot, LEFT, y, 1000, 4, 38, a * 0.86f, 0);
    else y += 38;
    put(S.semi, 28, meta, LEFT, y - 52, 1300, 0, a);
    int lines = put_lines(S.bold, 68, it->title, 0, 0, 1150, 2, 0, 0, 1);
    float top = y - 122 - (it->original[0] ? 48 : 0) - (lines - 1) * 78;
    if (it->original[0]) put(S.medium, 29, it->original, LEFT, y - 104, 1100, 0, a * 0.66f);
    put_lines(S.bold, 68, it->title, LEFT, top, 1150, 2, 78, a, 0);
}

static void draw_card(Row *r, int k, float x, float y, float alpha)
{
    Card *c = &r->cards[k];
    float grow = 1 + 0.12f * c->s, w = CARD_W * grow, h = CARD_H * grow, radius = 16 * grow;
    x -= (w - CARD_W) / 2;
    y -= (h - CARD_H) / 2;
    if (c->s > 0.01f) r_shadow_under(x, y, w, h, radius, 44, 20, 0.55f * c->s * alpha);
    if (!c->poster || c->in < 1) {
        r_shape(x, y, w, h, radius, 58, 58, 66, (Uint8)(150 * alpha), 0, 1, 1);
        if (c->failed || !r->items[k].poster[0]) put_lines(S.semi, 24, r->items[k].title, x + 16, y + 40, (int)w - 32, 5, 31, alpha, 0);
    }
    if (c->poster) r_cover(c->poster, x, y, w, h, (Uint8)(255 * alpha * c->in), radius);
    if (c->s > 0.01f) {
        r_sheen(x, y, w, h, radius, -0.6f, -0.8f, c->s * alpha);
        r_rim(x, y, w, h, radius, 2, (Uint8)(190 * c->s * alpha), -0.6f, -0.8f);
    }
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
        put(S.semi, 30, r->title, LEFT, PANEL_Y - 28 + y, 0, 0, alpha * (0.62f + 0.38f * fmaxf(0, 1 - fabsf(d))));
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

static void draw_spinner(float x, float y, float size, float alpha)
{
    for (int i = 0; i < 10; i++) {
        float a = i * 2 * (float)M_PI / 10, lit = fmodf(S.spin * 10 + 10 - i, 10) / 10;
        r_shape(x + cosf(a) * size - 4, y + sinf(a) * size - 4, 8, 8, 4, 255, 255, 255, (Uint8)(255 * alpha * (1 - 0.85f * lit)), 0, 1, 1);
    }
    moving = 1;
}

static void draw_login(void)
{
    put(S.bold, 60, "Вход в Кинопаб", W / 2.0f, 250, 0, 1, 1);
    if (S.code_failed) {
        put(S.medium, 32, "Кинопаб не отвечает. Пробую ещё раз.", W / 2.0f, 520, 0, 1, 0.8f);
        return;
    }
    if (!S.code_shown) {
        draw_spinner(W / 2.0f, 540, 30, 1);
        return;
    }
    put(S.medium, 32, "Открой на телефоне или компьютере", W / 2.0f, 350, 0, 1, 0.75f);
    put(S.semi, 40, kp_code.address, W / 2.0f, 410, 1600, 1, 1);
    glass(W / 2.0f - 420, 490, 840, 230, 60, 0.6f, 1);
    put(S.bold, 120, kp_code.user_code, W / 2.0f, 605, 780, 1, 1);
    put(S.medium, 32, "и введи этот код. Дальше всё произойдёт само.", W / 2.0f, 800, 0, 1, 0.75f);
}

static void clock_text(char *s, size_t cap, int ms)
{
    int t = ms / 1000;
    if (t >= 3600) snprintf(s, cap, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
    else snprintf(s, cap, "%d:%02d", t / 60, t % 60);
}

static void draw_player(const VideoInfo *v)
{
    Item *it = focused();
    float a = S.bar;
    if (v->state == VIDEO_FAILED) {
        put(S.bold, 48, "Видео не запустилось", W / 2.0f, 440, 0, 1, 1);
        put(S.medium, 30, v->error, W / 2.0f, 520, 1500, 1, 0.8f);
        put(S.medium, 28, "Жёлтая кнопка или 0 покажет журнал. Назад вернёт к фильмам.", W / 2.0f, 600, 0, 1, 0.6f);
        return;
    }
    if (!v->shown || v->buffering) draw_spinner(W / 2.0f, 540, 34, 1);
    if (a <= 0) return;
    r_image(S.scrim_down, 0, 620, W, H - 620, 255, 255, 255, (Uint8)(255 * a), 0);
    if (it) put(S.bold, 46, it->title, LEFT, 880, 1500, 0, a);
    put(S.medium, 28, S.play.label, LEFT, 826, 1500, 0, a * 0.8f);
    int at = S.seek_to >= 0 ? S.seek_to : v->position;
    float part = v->duration > 0 ? fminf(1, (float)at / v->duration) : 0, x = LEFT, w = W - 2 * LEFT;
    r_shape(x, 946, w, 10, 5, 255, 255, 255, (Uint8)(80 * a), 0, 1, 1);
    if (part > 0) r_shape(x, 946, fmaxf(10, w * part), 10, 5, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    r_shape(x + w * part - 13, 938, 26, 26, 13, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
    char s[24];
    clock_text(s, sizeof s, at);
    put(S.semi, 26, s, x, 996, 0, 0, a);
    if (v->duration > 0) {
        clock_text(s, sizeof s, v->duration);
        put(S.semi, 26, s, x + w, 996, 0, 2, a * 0.8f);
    }
    put(S.semi, 26, v->state == VIDEO_PAUSED ? "Пауза" : "", W / 2.0f, 996, 0, 1, a);
}

static struct {
    unsigned frames, late;
    float work, worst; /* ms of the app's own work per frame: an average, the most */
} P;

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
    r_shape(40, 40, W - 80, H - 80, 30, 0, 0, 0, 243, 0, 1, 1);
    snprintf(s, sizeof s, "Кадров: %u, опоздало: %u, работа на кадр: %.1f мс, худший: %.1f мс, память: %d МБ, картинки: %d МБ", P.frames, P.late,
             P.work, P.worst, resident_mb(), (int)(r_texture_bytes(NULL) >> 20));
    put(S.semi, 27, s, 80, 90, W - 160, 0, 1);
    for (int i = 0; log_line(i, s, sizeof s); i++) put(S.medium, 23, s, 80, 145 + i * 36, W - 160, 0, 0.85f);
}

static void update(float dt, const VideoInfo *v)
{
    Uint32 now = SDL_GetTicks();
    Item *it = focused();
    S.spin = fmodf(S.spin + dt, 1);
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
        draw_behind();
        if (!r_backdrop_unchanged(0)) {
            r_backdrop_begin(0);
            draw_behind();
            r_backdrop_end();
        }
        r_frame_begin(12, 12, 15);
        /* a poster in place of a wide frame is shown blurred */
        float soft = (S.pic && S.pic_soft ? S.pic_in : 0) + (S.pic_old && S.pic_old_soft ? 1 - S.pic_in : 0);
        if (S.screen == PLAYER) {
            r_backdrop_image(1, 255, 90);
            draw_player(v);
        } else if (S.screen == HOME) {
            if (soft < 1) draw_behind();
            if (soft > 0) r_backdrop_image(1, (Uint8)(255 * fminf(1, soft)), 0);
            draw_clock();
            draw_hero();
            glass(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 58, 0.25f, 1);
            draw_rows();
            if (S.play_asked) {
                glass(W / 2.0f - 70, 330, 140, 140, 40, 1, 1);
                draw_spinner(W / 2.0f, 400, 34, 1);
            }
        } else {
            draw_behind();
            if (S.screen == LOGIN) draw_login();
            else if (!S.message[0]) draw_spinner(W / 2.0f, 540, 34, 1);
        }
    }
    if (S.message[0]) {
        if ((Sint32)(S.message_until - SDL_GetTicks()) <= 0) {
            S.message[0] = 0;
        } else {
            Word *w = word(S.semi, 30, S.message, 1500);
            float half = w ? w->w / 2.0f + 40 : 0;
            r_shape(W / 2.0f - half, 505, 2 * half, 74, 37, 20, 20, 24, 235, 0, 1, 1);
            put(S.semi, 30, S.message, W / 2.0f, 542, 1500, 1, 1);
        }
    }
    if (S.diagnostics) draw_diagnostics();
    for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
        if (!words[i].s || SDL_GetTicks() - words[i].used < 3000) continue;
        r_tex_free(&words[i].t);
        free(words[i].s);
        words[i] = (Word){ 0 };
    }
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
    if (k == KEY_YELLOW || k == SDLK_0 || k == SDLK_y) {
        S.diagnostics = !S.diagnostics;
        return 1;
    }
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
    if (is_back(k)) {
        if (!S.play_asked) return 0;
        S.play_asked = 0;
        return 1;
    }
    if (S.screen == LOADING && k == SDLK_RETURN && S.message[0]) {
        S.message[0] = 0;
        ask_rows();
    }
    if (S.screen != HOME) return 1;
    if (k == SDLK_RETURN) open_title();
    else if (!S.play_asked) move((k == SDLK_RIGHT) - (k == SDLK_LEFT), (k == SDLK_DOWN) - (k == SDLK_UP));
    return 1;
}

/* The pointer: the card under it takes the focus. */
static int point(int x, int y)
{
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
    S.medium = font(base, "Medium");
    S.semi = font(base, "SemiBold");
    S.bold = font(base, "Bold");
    if (!S.medium || !S.semi || !S.bold) {
        say("fonts are missing");
        return 1;
    }
    S.scrim_left = gfx_gradient(0, 0.80f, 0);
    S.scrim_down = gfx_gradient(1, 0, 0.82f);
    S.scrim_top = gfx_gradient(1, 0.4f, 0);
    S.glow = gfx_glow(256, 256);
    snprintf(ca, sizeof ca, "%sassets/cacert.pem", base);
    kp_init(data_dir(base));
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
                if (S.screen != HOME || point(e.button.x, e.button.y)) key(SDLK_RETURN, 0);
                break;
            case SDL_MOUSEWHEEL: if (S.screen == HOME && !S.play_asked && e.wheel.y) move(0, e.wheel.y < 0 ? 1 : -1); break;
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
        P.frames++;
        P.late += gap > 0.025;
        P.work += ((float)work - P.work) / (P.frames < 200 ? P.frames : 200);
        if (P.frames > 30 && work > P.worst) P.worst = (float)work;
        if (P.frames == 1) say("first frame %.2f s after SDL's start", SDL_GetTicks() / 1000.0);
        if (P.frames % 1000 == 0) say("frames %u, late %u, work %.1f ms, worst %.1f ms, memory %d MB", P.frames, P.late, P.work, P.worst, resident_mb());
        r_present();
        if (!moving) last = 0;
    }
    video_quit();
    say("the end; frames %u, late %u, memory %d MB", P.frames, P.late, resident_mb());
    SDL_Quit();
    _exit(0); /* the workers may be in the middle of a request */
}
