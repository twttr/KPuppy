/* KPuppy: the home screen in the spirit of Home+, signing in, and one film playing.
 * Drawn by Home+'s renderer (homeplus/), in a space of 1920 x 1080. */
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cJSON.h"
#include "disk.h"
#include "gfx.h"
#include "grid.h"
#include "kinopub.h"
#include "log.h"
#include "net.h"
#include "player.h"
#include "settings.h"
#include "title.h"
#include "ui.h"
#include "video.h"
#include "words.h"

enum { SEEN = 7 };
enum { PANEL_X = 48, PANEL_Y = 616, PANEL_W = W - 2 * PANEL_X, PANEL_H = CARD_H + 72, CARD_X = PANEL_X + 44, CARD_Y = PANEL_Y + 36 };
enum { ROW_PITCH = PANEL_H + 68 };
enum { TAG_ROW = 1, TAG_POSTER, TAG_DETAILS, TAG_PICTURE, TAG_CODE, TAG_POLL, TAG_NOTIFY, TAG_CHANGED }; /* (player.h and title.h have their own) */
/* LG's own keys, which arrive as numbers in keysym.sym */
enum { KEY_PLAY = 450, KEY_CHANNEL_UP = 480, KEY_CHANNEL_DOWN = 481, KEY_BACK = 482, KEY_RED = 486, KEY_GREEN = 487, KEY_YELLOW = 488 };

typedef struct {
    const char *title, *path, *type; /* path: may take two years, the last and this one */
    enum { TITLES, GENRES, CATALOGUES, COLLECTIONS, FOLDERS } kind; /* but for TITLES, tiles, their ids below 0. GENRES: of titles of the type */
    Item *items;
    Card *cards;
    int n, state, focus, first; /* state: 0 asked, 1 there, 2 empty or failed */
    int times;               /* how often its titles were changed under it */
    int old;                 /* what it had the last time, till KinoPub answers */
    float x, xv;
} Row;

static Row home_rows[] = {
    { "Продолжить просмотр", "/v1/watching/movies?subscribed=1" },
    { "Мои сериалы", "/v1/watching/serials?subscribed=1" },
    { "Популярные фильмы", "/v1/items?type=movie&sort=views-&perpage=20&year=%d-%d" },
    { "Новые фильмы", "/v1/items?type=movie&sort=created-&perpage=20" },
    { "Популярные сериалы", "/v1/items?type=serial&sort=views-&perpage=20&year=%d-%d" },
    { "Новые сериалы", "/v1/items?type=serial&sort=created-&perpage=20" },
};
static Row movie_rows[] = {
    { "Новые", "/v1/items?type=movie&sort=created-&perpage=40" },
    { "Сейчас смотрят", "/v1/items/hot?type=movie&perpage=40" },
    { "Каталог по жанрам", "/v1/genres", "movie", GENRES },
    { "Популярные", "/v1/items/popular?type=movie&perpage=40" },
    { "Любимое у зрителей", "/v1/items?type=movie&sort=rating-&perpage=40" },
    { "С высокой оценкой", "/v1/items?type=movie&sort=kinopoisk_rating-&perpage=40" },
};
static Row serial_rows[] = {
    { "Новые", "/v1/items?type=serial&sort=created-&perpage=40" },
    { "Сейчас смотрят", "/v1/items/hot?type=serial&perpage=40" },
    { "Каталог по жанрам", "/v1/genres", "serial", GENRES },
    { "Популярные", "/v1/items/popular?type=serial&perpage=40" },
    { "Любимое у зрителей", "/v1/items?type=serial&sort=rating-&perpage=40" },
    { "С высокой оценкой", "/v1/items?type=serial&sort=kinopoisk_rating-&perpage=40" },
};
static const struct { const char *type, *name; } types[] = {
    { "documovie", "Документальные фильмы" }, { "docuserial", "Документальные сериалы" }, { "concert", "Концерты" }, { "tvshow", "ТВ-шоу" }, { "3D", "3D" },
};
static Row more_rows[] = {
    { "Документальные фильмы", "/v1/items?type=documovie&sort=created-&perpage=40" },
    { "Подборки", "/v1/collections", NULL, COLLECTIONS },
    { "Каталоги", NULL, NULL, CATALOGUES },
    { "Документальные сериалы", "/v1/items?type=docuserial&sort=created-&perpage=40" },
    { "Концерты", "/v1/items?type=concert&sort=created-&perpage=40" },
    { "ТВ-шоу", "/v1/items?type=tvshow&sort=created-&perpage=40" },
    { "3D", "/v1/items?type=3D&sort=created-&perpage=40" },
};
static Row my_rows[] = {
    { "История", "/v1/history?perpage=40" },
    { "Мои сериалы", "/v1/watching/serials?subscribed=1" },
    { "Закладки", "/v1/bookmarks", NULL, FOLDERS },
};
/* The menu. */
#define PART(name, rows) { name, rows, sizeof rows / sizeof *rows }
static const struct { const char *name; Row *rows; int n; } parts[] = {
    { "Поиск", NULL, 0 }, PART("Главная", home_rows), PART("Фильмы", movie_rows), PART("Сериалы", serial_rows), PART("Ещё", more_rows),
    { "Эфир", NULL, 0 }, PART("Моё", my_rows), { "Настройки", NULL, 0 },
};
enum { PARTS = sizeof parts / sizeof *parts, SEARCH_PART = 0, HOME_PART = 1, LIVE_PART = 5 };
static Row *rows = home_rows; /* the part's that's open */
static int rows_n;

typedef enum { LOGIN, LOADING, HOME, GRID, SETTINGS, TITLE, PLAYER } Screen;

static struct {
    SDL_Window *win;
    Tex *glow;
    Screen screen;
    int gen;                  /* of the rows: an answer to an earlier sign-in's is dropped */
    int row;
    int part, menu, pill;     /* the part that's open; whether the menu has the focus, and on which of the parts */
    float pill_x[PARTS + 1];  /* where the menu's words lie */
    float y, yv;              /* the rows' scroll, in rows */
    Uint32 moved;             /* the focus's last move */
    int touched;              /* a key or the pointer has been there since the part was opened */
    Uint32 ok_at;             /* OK went down on a card, and hasn't come up; 0: it isn't down */
    Uint32 ok_seen;           /* the last sign of it from the remote, the first or a repeat */
    int ok_done;              /* it was held long enough, and what follows of it means nothing */
    int stale;                /* what the account has watched or keeps has changed: its rows are to be asked for anew */
    const Item *sure;         /* what the red key is to be pressed for once more */
    Uint32 sure_at;
    Uint32 row_at;            /* the move to a row whose posters aren't all there yet */
    Tex *pic, *pic_old;       /* the picture behind everything, and the one it covers */
    int pic_soft, pic_old_soft, pic_id, pic_asked, pic_stood_in;
    float pic_in;
    int hero_id;              /* the title whose words are shown */
    float hero_in;
    int hidden, dirty, diagnostics;
    /* signing in */
    int code_shown, code_failed;
    Uint32 poll_at;
    char message[220];
    Uint32 message_until;
} S;

/* ---- the rows ---- */

static Item *focused(void)
{
    if (!rows_n) return NULL;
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

/* A tile in place of a title: a genre, or a whole catalogue. */
static void add_tile(Row *r, int id, const char *name)
{
    r->items[r->n].id = -1 - id;
    snprintf(r->items[r->n++].title, sizeof r->items->title, "%s", name);
}

static void catalogues(Row *r)
{
    int n = sizeof types / sizeof *types;
    r->items = calloc((size_t)n, sizeof *r->items);
    r->cards = calloc((size_t)n, sizeof *r->cards);
    for (int i = 0; i < n; i++) add_tile(r, i, T(types[i].name));
    r->state = 1;
}

static void genres(Row *r, const char *json)
{
    int n;
    Option *all = kp_options(json, grid_genres(r->type), &n);
    r->items = calloc((size_t)n + 1, sizeof *r->items);
    add_tile(r, 0, T("Все жанры"));
    for (int i = 0; i < n; i++) add_tile(r, all[i].id, all[i].title);
    free(all);
}

static void folders(Row *r, const char *json)
{
    int n;
    Folder *all = kp_folders(json, "items", &n);
    r->items = calloc((size_t)n + 1, sizeof *r->items);
    for (int i = 0; i < n; i++) {
        add_tile(r, all[i].id, all[i].title);
        snprintf(r->items[i].original, sizeof r->items->original, T("Названий: %d"), all[i].count);
    }
    add_tile(r, 0, T("+ Новая папка"));
    free(all);
}

/* What a row asks KinoPub for. */
static const char *row_path(const Row *r)
{
    static char path[200];
    int year = this_year();
    snprintf(path, sizeof path, r->path, year - 1, year);
    return path;
}

/* What KinoPub answered to a row's question. */
static void fill_row(Row *r, const char *json)
{
    if (r->kind == GENRES) genres(r, json);
    else if (r->kind == FOLDERS) folders(r, json);
    else r->items = kp_items(json, &r->n);
    for (int i = 0; i < r->n && r->kind == COLLECTIONS; i++) r->items[i].id = -1 - r->items[i].id;
    /* series with new episodes come first */
    for (int i = 1, to = 0; i <= r->n && r->kind == TITLES; i++) {
        Item it = r->items[i - 1];
        if (!it.fresh) continue;
        memmove(&r->items[to + 1], &r->items[to], (size_t)(i - 1 - to) * sizeof it);
        r->items[to++] = it;
    }
}

/* A title's page, or a tile's catalogue. */
static void open_focused(void)
{
    const Item *it = focused();
    const Row *r = &rows[S.row];
    if (!it) return;
    if (it->id > 0) {
        title_open(it);
        S.screen = TITLE;
        return;
    }
    int id = -1 - it->id;
    char path[60];
    if (r->kind == GENRES) grid_open(r->type, T(parts[S.part].name), id);
    if (r->kind == CATALOGUES) grid_open(types[id].type, T(types[id].name), 0);
    if (r->kind == COLLECTIONS) snprintf(path, sizeof path, "/v1/collections/view?id=%d", id), grid_list(path, it->title);
    if (r->kind == FOLDERS && !id) grid_name();
    else if (r->kind == FOLDERS) snprintf(path, sizeof path, "/v1/bookmarks/%d", id), grid_list(path, it->title);
    S.screen = GRID;
}

static void first_screen(void);

/* Opens a part of the menu, or asks for the same one anew. */
static void open_part(int part)
{
    S.gen++;
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        for (int k = 0; k < r->n; k++) {
            kp_item_free(&r->items[k]);
            r_tex_free(&r->cards[k].poster);
        }
        free(r->items);
        free(r->cards);
        *r = (Row){ .title = r->title, .path = r->path, .type = r->type, .kind = r->kind };
    }
    S.part = S.pill = part;
    S.menu = 0;
    S.message[0] = 0;
    S.sure = NULL;
    S.stale = 0;
    title_close();
    grid_close();
    if (part == SEARCH_PART || part == LIVE_PART) {
        S.screen = GRID;
        rows_n = 0;
        if (part == SEARCH_PART) grid_search();
        else grid_channels();
        return;
    }
    if (!parts[part].rows) {
        S.screen = SETTINGS;
        rows_n = 0;
        settings_open();
        return;
    }
    rows = parts[part].rows;
    rows_n = parts[part].n;
    int from = 0;
    if (part == HOME_PART && !settings.watching) while (from < 2) rows[from++].state = 2; /* as though they were empty */
    /* the last asked goes first (net.c), so from the bottom up */
    for (int i = rows_n - 1; i >= from; i--) {
        Row *r = &rows[i];
        size_t len;
        if (!r->path) {
            catalogues(r);
            continue;
        }
        char *was = disk_get(row_path(r), &len, 30);
        if (was) {
            fill_row(r, was);
            r->cards = calloc((size_t)(r->n ? r->n : 1), sizeof *r->cards);
            r->state = r->n ? 1 : 2;
            r->old = 1;
            free(was);
        }
        job_api(row_path(r), NULL, TAG_ROW, i, S.gen);
    }
    S.row = S.touched = 0;
    S.y = S.yv = 0;
    S.screen = LOADING;
    first_screen();
}

void rows_stale(void) { S.stale = 1; }

/* The account's own rows; what's there stays till the answers come (row_anew). */
static void rows_again(void)
{
    S.stale = 0;
    if (S.part == HOME_PART && !settings.watching) return;
    for (int i = rows_n - 1; i >= 0; i--) {
        const char *p = rows[i].path;
        if (p && (!strncmp(p, "/v1/watching/", 13) || !strncmp(p, "/v1/history", 11) || !strncmp(p, "/v1/bookmarks", 13))) job_api(p, NULL, TAG_ROW, i, S.gen);
    }
}

static int is_history(const Row *r) { return r->path && !strncmp(r->path, "/v1/history", 11); }

/* The red key: a folder goes, or a title from the history. Neither can be taken back, so it's pressed twice. */
static void red(void)
{
    char s[220], path[60], body[40] = "";
    const Row *r = &rows[S.row];
    const Item *it = focused();
    if (!it || (r->kind == FOLDERS ? it->id == -1 : !is_history(r))) return;
    if (S.sure != it || SDL_GetTicks() - S.sure_at > 5000) {
        S.sure = it;
        S.sure_at = SDL_GetTicks();
        snprintf(s, sizeof s, r->kind == FOLDERS ? T("Удалить папку «%.120s»? Нажми красную ещё раз.") : T("Убрать из истории «%.120s»? Нажми красную ещё раз."), it->title);
        message(s, 5000);
        return;
    }
    S.sure = NULL;
    S.message[0] = 0;
    if (r->kind == FOLDERS) {
        snprintf(path, sizeof path, "/v1/bookmarks/remove-folder");
        snprintf(body, sizeof body, "{\"folder\":%d}", -1 - it->id);
    } else
        snprintf(path, sizeof path, "/v1/history/clear-for-item?id=%d", it->id);  /* in a body it's a 400 */
    job_api(path, body, TAG_CHANGED, 0, S.gen);
}

static void ask_code(void);

/* What this TV is called among the account's devices: "LG webOS TV", "webOS 05.30.25", "KPuppy 1.0.0". */
static void tell_name(void)
{
    char text[4096], body[200], *v;
    FILE *f = fopen("/var/run/nyx/os_info.json", "r");
    text[f ? fread(text, 1, sizeof text - 1, f) : 0] = 0;
    if (f) fclose(f);
    cJSON *o = cJSON_Parse(text);
    v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "webos_manufacturing_version"));
    if (!v || strspn(v, "0123456789.") != strlen(v)) v = "";
    snprintf(body, sizeof body, "{\"title\":\"LG webOS TV\",\"hardware\":\"webOS%s%.20s\",\"software\":\"KPuppy " KPUPPY_VERSION "\"}", *v ? " " : "", v);
    cJSON_Delete(o);
    say("the TV's name: %s", body);
    job_api("/v1/device/notify", body, TAG_NOTIFY, 0, 0);
}

void sign_out(void)
{
    kp_sign_out();
    job_call(kp_unlink, NULL, TAG_NOTIFY, 0);
    S.gen++;
    ask_code();
}

static void ask_code(void)
{
    disk_clear(); /* it's of the account that was here */
    S.menu = 0;
    title_close();
    grid_close();
    S.screen = LOGIN;
    S.code_shown = S.code_failed = 0;
    S.poll_at = 0;
    job_call(kp_ask_code, NULL, TAG_CODE, 0);
}

/* To the log: how long after a move the row in focus had all its posters. */
static void row_whole(void)
{
    Row *r = &rows[S.row];
    if (!S.row_at) return;
    for (int k = r->first; k < r->n && k < r->first + SEEN; k++) if (!r->cards[k].poster && !r->cards[k].failed && r->items[k].poster[0]) return;
    say("row %d: its posters %u ms after the move", S.row, SDL_GetTicks() - S.row_at);
    S.row_at = 0;
}

/* Posters of the rows and cards near the focus are kept, the others let go. What still waits is asked for anew, the nearest first. */
/* A card's number in the questions about it: an answer about a card that was there before says nothing of this one. */
static int card_at(int row, int k) { return rows[row].times * 100000 + row * 1000 + k; }

/* The card an answer is about, or NULL. */
static Card *card_of(const Result *r)
{
    Row *w = &rows[r->a / 1000 % 100];
    return r->b == S.gen && w->times == r->a / 100000 ? &w->cards[r->a % 1000] : NULL;
}

static void keep_posters(void)
{
    int here = place(S.row);
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        int rows_off = abs(place(i) - here), near_row = rows_off <= 3;
        for (int k = 0; k < r->n; k++) {
            Card *c = &r->cards[k];
            if (c->asked && !c->poster && job_drop(TAG_POSTER, card_at(i, k), S.gen)) c->asked = 0;
            int near_card = near_row && k >= r->first - 3 && k < r->first + SEEN + 5;
            if (near_card && !c->asked && !c->failed && r->items[k].poster[0]) {
                c->asked = 1;
                job_image(r->items[k].poster, TAG_POSTER, card_at(i, k), S.gen, CARD_W * 11 / 10, CARD_H * 11 / 10, 2 + rows_off * 20 + abs(k - r->focus));
            } else if (!near_card && c->poster) {
                r_tex_free(&c->poster);
                c->asked = 0;
                c->in = 0;
            }
        }
    }
}

/* A row's newer titles in place of those shown: the focus stays on its title, and those that were there keep their pictures. */
static void row_anew(Row *w, const char *json)
{
    int here = place(S.row), id = w->n && S.touched ? w->items[w->focus].id : 0, focus = w->focus;
    for (int k = 0; k < w->n; k++) if (w->cards[k].asked && !w->cards[k].poster) job_drop(TAG_POSTER, card_at((int)(w - rows), k), S.gen);
    Row was = *w;
    w->items = NULL;
    w->n = 0;
    fill_row(w, json);
    w->cards = calloc((size_t)(w->n ? w->n : 1), sizeof *w->cards);
    w->state = w->n ? 1 : 2;
    w->times++;
    for (int k = 0; k < w->n; k++) {
        if (w->items[k].id == id && id != -1) focus = k; /* (-1: a new folder takes the place of the tile that made it) */
        for (int i = 0; i < was.n; i++) {
            if (was.items[i].id != w->items[k].id) continue;
            if (was.cards[i].poster) {
                w->cards[k] = was.cards[i];
                was.cards[i].poster = NULL;
            }
            if (w->kind != TITLES) break;
            Item old = was.items[i]; /* (it has its details) */
            was.items[i] = w->items[k];
            w->items[k] = old;
            w->items[k].fresh = was.items[i].fresh;
            break;
        }
    }
    for (int i = 0; i < was.n; i++) {
        kp_item_free(&was.items[i]);
        r_tex_free(&was.cards[i].poster);
    }
    free(was.items);
    free(was.cards);
    w->focus = w->first = 0;
    while (w->focus < focus && strip_move(w->n, &w->focus, &w->first, SEEN, 1)) continue;
    w->x = (float)w->first;
    if (rows[S.row].state != 1) { /* it was the last title of the row */
        int i = S.row;
        while (i < rows_n && rows[i].state != 1) i++;
        if (i == rows_n) for (i = S.row; i > 0 && rows[i].state != 1;) i--;
        S.row = i;
    }
    S.y += (float)(place(S.row) - here); /* what's looked at stays where it is */
    S.sure = NULL;
    if (S.pic_asked < 0) S.pic_asked = 0; /* its answer is about a card that was */
    say("row %d: anew, %d", (int)(w - rows), w->n);
    keep_posters();
}

static void move(int dx, int dy)
{
    Row *r = &rows[S.row];
    if (dy) {
        int i = S.row + dy;
        while (i >= 0 && i < rows_n && rows[i].state != 1) i += dy;
        if (i < 0 || i >= rows_n) return;
        S.row = i;
        S.row_at = SDL_GetTicks();
    } else {
        if (!strip_move(r->n, &r->focus, &r->first, SEEN, dx)) return;
    }
    S.moved = SDL_GetTicks();
    keep_posters();
    row_whole();
}

/* A title without a picture: better none than the one before it. */
static void no_picture(int id)
{
    r_tex_free(&S.pic);
    r_tex_free(&S.pic_old);
    S.pic_soft = S.pic_old_soft = 0;
    S.pic_id = id;
    S.dirty = 1;
}

/* The next picture is late: the one of the title before goes out rather than pass for it. */
static int picture_late(Uint32 now)
{
    const Item *it = S.screen == HOME || S.screen == TITLE ? about() : NULL;
    return it && it->id != S.pic_id && now - S.moved > 400;
}

/* 0 to 1 with no visible edge where it begins or ends. */
static float soft_step(float t)
{
    t = fmaxf(0, fminf(1, t));
    return t * t * (3 - 2 * t);
}

/* How much of a picture is kept at a place on the screen: less where the words go, from the left, the foot and the top. */
static float kept(float x, float y)
{
    return (1 - 0.9f * soft_step(1 - x / 1750)) * (1 - 0.82f * soft_step((y - 330) / (H - 330))) * (1 - 0.4f * soft_step(1 - y / 200));
}

/* The same as a layer of black, for a card's poster, which is on the GPU already. */
static const Tex *veil(void)
{
    static Tex *t;
    static unsigned char px[96 * 54 * 4];
    if (t) return t;
    for (int y = 0; y < 54; y++)
        for (int x = 0; x < 96; x++) px[(y * 96 + x) * 4 + 3] = (unsigned char)(255 * (1 - kept((x + 0.5f) * 20, (y + 0.5f) * 20)) + 0.5f);
    return t = r_tex(px, 96, 54);
}

/* It comes in over the one that's there. soft: a poster, shown blurred. */
static void show_picture(Tex *t, int soft, int id)
{
    if (S.pic_in < 0.5f) { /* hardly there, or going out */
        r_tex_free(&S.pic);
    } else {
        r_tex_free(&S.pic_old);
        S.pic_old = S.pic;
        S.pic_old_soft = S.pic_soft;
    }
    S.pic = t;
    S.pic_soft = soft;
    S.pic_id = id;
    S.pic_in = 0;
    S.dirty = 1;
}

/* The rows' screen opens once those it starts with are known, so nothing moves under the focus. */
static void first_screen(void)
{
    int known = 0, any = 0, waited = 0;
    for (int i = 0; i < rows_n; i++) {
        if (rows[i].state && known == i) known++;
        waited |= rows[i].old;
        any |= rows[i].state == 1;
    }
    if (S.screen == LOADING && known >= (rows_n < 3 ? rows_n : 3) && any) {
        for (S.row = 0; rows[S.row].state != 1 && S.row < rows_n - 1;) S.row++;
        if (rows[S.row].state == 1) {
            S.screen = HOME;
            S.moved = SDL_GetTicks() - 1000;
            say("rows: %s", waited ? "as they were the last time" : "as KinoPub has them");
        }
    } else if (S.screen == LOADING && known == rows_n && !waited) {
        message(T("Кинопаб не отвечает. Нажми OK, чтобы попробовать ещё раз."), 3600000);
    }
    if (S.screen == HOME) keep_posters();
}

/* Once the focus rests, its picture: the wide frame, else the poster, blurred. */
static void want_picture(Uint32 now)
{
    const Item *it = about();
    if (!it || (S.screen != HOME && S.screen != TITLE) || now - S.moved < 280) return;
    if (S.pic_asked > 0 && S.pic_asked != it->id && job_drop(TAG_PICTURE, S.pic_asked, 0)) S.pic_asked = 0; /* passed by before its turn came */
    Tex *card = title_item() ? NULL : rows[S.row].cards[rows[S.row].focus].poster;
    if (card && it->id != S.pic_id) show_picture(r_tex_bake(card, veil(), 480, 270), 1, it->id); /* till the wide one is here */
    if (picture_late(now)) {
        if (S.pic && S.pic_in > 0) S.dirty = 1;
        if (it->poster[0] && S.pic_stood_in != it->id) { /* the poster, blurred, till the wide one is here */
            S.pic_stood_in = it->id;
            job_image(it->poster, TAG_PICTURE, it->id, 1, 480, 270, 1);
        }
    } else S.pic_stood_in = 0;
    if (it->id < 0) return;
    int at = card_at(S.row, rows[S.row].focus);
    if (!it->detailed && (!it->wide[0] || !it->plot)) {
        if (S.screen == TITLE) return; /* the page asks by itself */
        if (S.pic_asked == -it->id) return;
        S.pic_asked = -it->id;
        char path[64];
        size_t len;
        snprintf(path, sizeof path, "/v1/items/%d?nolinks=1", it->id);
        char *was = disk_get(path, &len, 7);
        if (was) kp_details(was, (Item *)it);
        else job_api(path, NULL, TAG_DETAILS, at, S.gen);
        if (was) ((Item *)it)->detailed = 1, S.dirty = 1;
        free(was);
    } else if ((S.pic_id != it->id || (S.pic_soft && it->wide[0])) && S.pic_asked != it->id) {
        const char *url = it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster;
        S.pic_asked = it->id;
        if (*url) job_image(url, TAG_PICTURE, it->id, !it->wide[0], it->wide[0] ? 1280 : 480, it->wide[0] ? 720 : 270, 1);
        else no_picture(it->id);
    }
}

/* ---- playing (player.c) ---- */

void player_screen(int on, int told)
{
    S.screen = on ? PLAYER : title_item() ? TITLE : grid_is_open() ? GRID : HOME;
    if (!on && !told) title_refresh(); /* (else once KinoPub has it) */
    S.dirty = 1;
}

/* ---- answers ---- */

static void take(Result *r)
{
    S.dirty = 1;
    int rows_ask = (r->tag == TAG_ROW || r->tag == TAG_DETAILS || r->tag == TAG_CHANGED) && r->b == S.gen;
    if (r->status == 401 && (rows_ask || player_mine(r) || title_asked(r) || grid_asked(r) || (S.screen == SETTINGS && r->tag >= TAG_SETTINGS && r->tag < TAG_TITLE))) {
        kp_sign_out();
        S.gen++;
        player_forget();
        player_leave();
        ask_code();
        return;
    }
    if (r->tag >= TAG_SETTINGS && r->tag < TAG_TITLE) {
        settings_take(r);
        return;
    }
    if (r->tag >= TAG_TITLE) {
        title_take(r);
        return;
    }
    if (r->tag >= TAG_GRID) {
        grid_take(r);
        if (S.screen == GRID && !grid_is_open()) S.screen = HOME; /* the new folder is there */
        return;
    }
    if (r->tag >= TAG_PLAYER) {
        player_take(r);
        return;
    }
    switch (r->tag) {
    case TAG_ROW: {
        if (r->b != S.gen) return;
        Row *w = &rows[r->a];
        int same = r->status == 200 && !disk_put(row_path(w), r->body, strlen(r->body)), old = w->old;
        w->old = 0;
        if (w->state) {
            int id = focused() ? focused()->id : 0;
            if (r->status == 200 && !same) row_anew(w, r->body);
            else if (old && r->status != 200) message(T("Кинопаб не отвечает"), 4000);
            if (!S.touched) { /* as though it had been there from the first */
                for (S.row = 0; rows[S.row].state != 1 && S.row < rows_n - 1;) S.row++;
                S.y = (float)place(S.row);
                if (!focused() || focused()->id != id) S.moved = SDL_GetTicks();
            }
            first_screen();
            break;
        }
        if (r->status == 200) fill_row(w, r->body);
        w->cards = calloc((size_t)(w->n ? w->n : 1), sizeof *w->cards);
        w->state = w->n ? 1 : 2;
        if (!w->n) say("row %d: nothing (status %d)", r->a, r->status);
        first_screen();
        break;
    }
    case TAG_POSTER: {
        Card *c = card_of(r);
        if (!c) return;
        if (r->rgba && !c->poster && c->asked) c->poster = r_tex(r->rgba, r->w, r->h);
        else if (!r->rgba) c->failed = 1;
        keep_posters(); /* (it may have come for a card the focus has left) */
        row_whole();
        break;
    }
    case TAG_DETAILS: {
        if (!card_of(r)) return;
        Item *it = &rows[r->a / 1000 % 100].items[r->a % 1000];
        char path[64];
        snprintf(path, sizeof path, "/v1/items/%d?nolinks=1", it->id);
        if (!kp_details(r->body, it)) it->detailed = 1; /* what there is will do */
        else disk_put(path, r->body, strlen(r->body));
        break;
    }
    case TAG_PICTURE: {
        const Item *it = about();
        if (!it || it->id != r->a) {
            if (S.pic_asked == r->a) S.pic_asked = 0; /* to be asked for again when the focus is back */
            return;
        }
        if (r->b && S.pic_id == r->a && S.pic) return; /* the wide one was faster */
        if (!r->rgba) {
            if (!r->b) ((Item *)it)->wide[0] = 0, S.pic_asked = 0; /* the poster will do */
            else no_picture(r->a);
            return;
        }
        show_picture(r_tex(r->rgba, r->w, r->h), r->b, r->a);
        break;
    }
    case TAG_CHANGED:
        if (r->b != S.gen) return;
        if (r->status == 200) S.stale = 1;
        else message(T("Не получилось удалить"), 4000);
        break;
    case TAG_CODE:
        S.code_shown = r->status == 200;
        S.code_failed = !S.code_shown;
        S.poll_at = SDL_GetTicks() + (Uint32)(S.code_shown ? kp_code.interval : 10) * 1000;
        break;
    case TAG_POLL:
        if (r->status == 200) {
            tell_name();
            open_part(HOME_PART);
        }
        else if (r->status == 202) S.poll_at = SDL_GetTicks() + (Uint32)kp_code.interval * 1000;
        else ask_code();
        break;
    }
}

/* ---- drawing ---- */

/* Darkens the picture behind everything. Done to the picture itself, on
 * the worker, as a layer over the whole screen takes the TV's GPU 4 ms of a frame's 16. */
static void darken(Result *r)
{
    if (r->tag != TAG_PICTURE) return;
    float s = fmaxf((float)W / r->w, (float)H / r->h); /* where r_cover() puts it */
    float x0 = (r->w - W / s) / 2, y0 = (r->h - H / s) / 4;
    float *left = malloc((size_t)r->w * sizeof *left);
    if (!left) return;
    for (int x = 0; x < r->w; x++) left[x] = kept((x - x0) * s, 200) / kept(W, 200);
    for (int y = 0; y < r->h; y++) {
        float keep = kept(W, (y - y0) * s);
        unsigned char *p = r->rgba + (size_t)y * r->w * 4;
        for (int x = 0; x < r->w; x++, p += 4)
            for (int k = 0; k < 3; k++) p[k] = (unsigned char)(p[k] * keep * left[x] + 0.5f);
    }
    free(left);
}

/* What glass refracts, and what's shown of a blurred picture. */
static void draw_behind(float in)
{
    int plain = S.screen == LOGIN || S.screen == SETTINGS || S.screen == GRID;
    if (!S.pic || plain || (!S.pic_old && in < 1)) r_fill(12, 12, 15, 255);
    if (plain || !S.pic) {
        r_image(S.glow, -500, -700, 1700, 1500, 176, 34, 46, 120, 0);
        r_image(S.glow, 900, 300, 1500, 1300, 40, 60, 150, 110, 0);
    }
    if (plain) return;
    if (S.pic_old) r_cover_shaded(S.pic_old, 0, 0, W, H, 255, 255);
    if (S.pic) r_cover_shaded(S.pic, 0, 0, W, H, 255, (Uint8)(255 * in));
}

/* How blurred the screen's picture is: between a blurred one and a sharp one, a third of the fade is spent on it, and the
 * rest is seen in the backdrop, as glass sees it. */
static float blurred_now(void)
{
    if (!S.pic) return 0;
    if (S.pic_soft) return S.pic_old && !S.pic_old_soft ? fminf(1, 3 * S.pic_in) : 1;
    return S.pic_old && S.pic_old_soft ? fminf(1, 3 * (1 - S.pic_in)) : 0;
}

/* The same on the screen, in two layers at most: each is 4 ms of the TV's GPU. shade: 1, or less for a darker picture. */
static void draw_behind_words(float shade)
{
    Uint8 lit = (Uint8)(255 * shade), dim = (Uint8)(255 - lit);
    float blurred = blurred_now();
    if (!S.pic || blurred >= 1) {
        r_backdrop_image(S.pic != NULL, 255, dim);
        return;
    }
    if (S.pic_old && !S.pic_old_soft) r_cover_shaded(S.pic_old, 0, 0, W, H, lit, 255);
    if (!S.pic_old) r_cover_shaded(S.pic, 0, 0, W, H, lit, (Uint8)(255 * S.pic_in)); /* over the same dark as in the backdrop */
    else if (!S.pic_soft) r_cover_shaded(S.pic, 0, 0, W, H, lit, S.pic_old_soft ? 255 : (Uint8)(255 * S.pic_in));
    r_backdrop_image(1, (Uint8)(255 * blurred), dim);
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

/* The parts in one strip of glass; the open one is marked, the one in focus is white. */
static void draw_menu(void)
{
    float x = LEFT;
    for (int i = 0; i < PARTS; i++) S.pill_x[i] = x, x += text_w(U.semi, 28, T(parts[i].name)) + 56;
    S.pill_x[PARTS] = x;
    glass(LEFT, 52, x - LEFT, 57, 28.5f, 1, 1);
    for (int i = 0; i < PARTS; i++) {
        float w = S.pill_x[i + 1] - S.pill_x[i];
        int on = S.menu && i == S.pill;
        if (on) r_shape(S.pill_x[i], 52, w, 57, 28.5f, 255, 255, 255, 245, 0, 1, 1);
        else if (i == S.part) r_shape(S.pill_x[i] + 4, 56, w - 8, 49, 24.5f, 255, 255, 255, 46, 0, 1, 1);
        put_grey(U.semi, 28, T(parts[i].name), S.pill_x[i] + w / 2, 80, 0, 1, on || i == S.part ? 1 : 0.7f, on ? 20 : 255);
    }
}

static void draw_hero(void)
{
    Item *it = NULL;
    for (int i = 0; i < rows_n && !it; i++)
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
    if (r->items[k].id < 0 && !r->items[k].poster[0]) {
        static const Uint8 colours[][3] = { { 124, 45, 58 }, { 58, 70, 140 }, { 36, 105, 100 }, { 140, 84, 38 }, { 92, 56, 128 }, { 66, 98, 52 } };
        const Uint8 *p = colours[k % 6];
        float grow = 1 + 0.12f * c->s, w = CARD_W * grow, h = CARD_H * grow;
        x -= (w - CARD_W) / 2;
        y -= (h - CARD_H) / 2;
        if (c->s > 0.01f) r_shadow_under(x, y, w, h, 16 * grow, 44, 20, 0.55f * c->s * alpha);
        r_shape(x, y, w, h, 16 * grow, p[0], p[1], p[2], (Uint8)(255 * alpha), 0, 1, 1);
        int lines = put_lines(U.bold, 20, r->items[k].title, 0, 0, CARD_W - 24, 4, 0, 0, 1);
        put_lines(U.bold, 20, r->items[k].title, x + 16, y + h - 34 - (float)(lines - 1) * 28, CARD_W - 24, 4, 28, alpha, 0);
        if (c->s > 0.01f) {
            r_sheen(x, y, w, h, 16 * grow, -0.6f, -0.8f, c->s * alpha);
            r_rim(x, y, w, h, 16 * grow, 2, (Uint8)(190 * c->s * alpha), -0.6f, -0.8f);
        }
        return;
    }
    draw_picture(c->poster, c->failed || !r->items[k].poster[0] ? r->items[k].title : NULL, x, y, CARD_W, CARD_H, 0.12f, c->s, c->in, alpha);
    if (r->items[k].fresh) {
        char s[12];
        snprintf(s, sizeof s, "+%d", r->items[k].fresh);
        float w = (float)text_w(U.bold, 24, s) + 24, up = CARD_H * 0.06f * c->s, right = CARD_W * 0.06f * c->s;
        r_shape(x + CARD_W + right - w - 10, y - up + 10, w, 38, 19, 214, 48, 62, (Uint8)(255 * alpha), 0, 1, 1);
        put(U.bold, 24, s, x + CARD_W + right - w / 2 - 10, y - up + 29, 0, 1, alpha);
    }
}

static void draw_rows(void)
{
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        if (r->state == 2) continue;
        float d = place(i) - S.y, y = d * ROW_PITCH;
        /* a row that has gone up clears the way for the words above */
        float alpha = d < 0 ? fmaxf(0, 1 + d * 2.2f) : 1;
        if (alpha <= 0 || PANEL_Y + y - 60 > H) continue;
        int said = put(U.semi, 30, T(r->title), LEFT, PANEL_Y - 28 + y, 0, 0, alpha * (0.62f + 0.38f * fmaxf(0, 1 - fabsf(d))));
        if (i == S.row && r->state == 1 && (r->kind == FOLDERS ? r->items[r->focus].id != -1 : is_history(r)))
            put(U.medium, 24, r->kind == FOLDERS ? T("Красная кнопка удалит папку") : T("Красная кнопка уберёт из истории"), LEFT + (float)said + 30, PANEL_Y - 27 + y, 0, 0, alpha * 0.6f);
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
    put(U.bold, 60, T("Вход в Кинопаб"), W / 2.0f, 250, 0, 1, 1);
    if (S.code_failed) {
        put(U.medium, 32, T("Кинопаб не отвечает. Пробую ещё раз."), W / 2.0f, 520, 0, 1, 0.8f);
        return;
    }
    if (!S.code_shown) {
        draw_spinner(W / 2.0f, 540, 30, 1);
        return;
    }
    put(U.medium, 32, T("Открой на телефоне или компьютере"), W / 2.0f, 350, 0, 1, 0.75f);
    put(U.semi, 40, kp_code.address, W / 2.0f, 410, 1600, 1, 1);
    glass(W / 2.0f - 420, 490, 840, 230, 60, 0.6f, 1);
    put(U.bold, 120, kp_code.user_code, W / 2.0f, 605, 780, 1, 1);
    put(U.medium, 32, T("и введи этот код. Дальше всё произойдёт само."), W / 2.0f, 800, 0, 1, 0.75f);
}

static struct Pace {
    unsigned frames, late;
    float work, worst; /* ms of the app's own work per frame: an average, the most */
} pace[PLAYER + 1]; /* by screen */

/* What the frames that had more to do than draw took, on the home screen: which of these makes them late. */
static struct { unsigned frames, late; double work; } costs[8];
static const char *const cost_names[] = { "none", "backdrop", "fading picture", "backdrop + fading", "new textures", "backdrop + textures", "fading + textures", "all" };

static void costs_say(void)
{
    for (int i = 0; i < 8; i++)
        if (costs[i].frames) say("  %s: %u frames, %u late, %.1f ms", cost_names[i], costs[i].frames, costs[i].late, costs[i].work / costs[i].frames);
}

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
    snprintf(s, sizeof s, T("Кадров: %u, опоздало: %u, работа на кадр: %.1f мс, худший: %.1f мс, память: %d МБ, картинки: %d МБ"), P.frames, P.late,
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
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        spring(&r->x, &r->xv, (float)r->first, 0.45f, 1, dt);
        for (int k = 0; k < r->n; k++) {
            int on = i == S.row && k == r->focus && !S.menu;
            spring(&r->cards[k].s, &r->cards[k].sv, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
            if (r->cards[k].poster) fade(&r->cards[k].in, 1, 0.25f, dt);
        }
    }
    if (S.screen == TITLE || title_menu()) title_update(dt);
    if (S.screen == SETTINGS) settings_update(dt);
    if (S.screen == GRID) grid_update(dt);
    int late = picture_late(now);
    if (late) r_tex_free(&S.pic_old);
    if (S.pic) fade(&S.pic_in, late ? 0 : 1, late ? 0.3f : 0.45f, dt);
    if (S.pic_in >= 1) r_tex_free(&S.pic_old);
    /* the words leave at once, and the next come when the focus rests */
    if (it && it->id != S.hero_id) {
        fade(&S.hero_in, 0, 0.1f, dt);
        if (S.hero_in <= 0 && now - S.moved > 90) S.hero_id = it->id;
        moving = 1;
    } else {
        fade(&S.hero_in, 1, 0.22f, dt);
    }
    if (S.screen == PLAYER) player_update(dt, v);
}

static void render(float dt, const VideoInfo *v)
{
    moving = 0;
    update(dt, v);
    if (S.screen == PLAYER && v->shown) {
        r_frame_begin_clear();
        player_draw(v);
    } else {
        r_use_backdrop(0);
        r_backdrop_note();
        /* under glass a picture comes in in four steps: a new backdrop each time costs 5 ms. A blurred one is seen whole: in more */
        float steps = S.pic_soft || S.pic_old_soft ? 14 : 4, in = floorf(S.pic_in * steps) / steps;
        draw_behind(in);
        if (!r_backdrop_unchanged(0) || U.measure) {
            r_backdrop_begin(0);
            draw_behind(in);
            r_backdrop_end();
        }
        part("backdrop (only when it changes)");
        r_frame_begin(12, 12, 15);
        /* a poster in place of a wide frame is shown blurred */
        U.blurred = S.screen == HOME || S.screen == TITLE ? blurred_now() : 0;
        if (S.screen == PLAYER) {
            r_backdrop_image(1, 255, 90);
            player_draw(v);
        } else if (S.screen == HOME || S.screen == TITLE) {
            /* a title's page has more to read over the picture, and more yet further down */
            float shade = S.screen == TITLE ? 0.72f - 0.32f * title_down() : 1;
            draw_behind_words(shade);
            part("behind");
            draw_clock();
            if (S.screen == TITLE) {
                title_draw();
            } else {
                draw_menu();
                part("menu");
                draw_hero();
                part("words");
                r_glass_edge(&(Glass){ .x = PANEL_X, .y = PANEL_Y, .w = PANEL_W, .h = PANEL_H, .radius = 58, .lens = 1, .light_x = -0.6f, .light_y = -0.8f, .alpha = 1, .blurred = U.blurred }, 60);
                part("panel");
                draw_rows();
                part("rows");
            }
            if (player_asked()) {
                glass(W / 2.0f - 70, 330, 140, 140, 40, 1, 1);
                draw_spinner(W / 2.0f, 400, 34, 1);
            }
        } else {
            r_backdrop_image(0, 255, 0); /* the glows, in one layer */
            part("behind");
            if (S.screen == GRID) grid_draw(!S.menu);
            if (S.screen != LOGIN) draw_clock();
            if (S.screen != LOGIN && (!grid_is_open() || grid_is_part())) draw_menu();
            if (S.screen == LOGIN) draw_login();
            else if (S.screen == GRID) part("the rest of the catalogue");
            else if (S.screen == SETTINGS) settings_draw(!S.menu);
            else if (!S.message[0]) draw_spinner(W / 2.0f, 540, 34, 1);
        }
    }
    if (title_menu()) title_menu_draw();
    if (S.message[0]) {
        if ((Sint32)(S.message_until - SDL_GetTicks()) <= 0) {
            S.message[0] = 0;
        } else {
            float half = fminf(1500, (float)text_w(U.semi, 30, S.message)) / 2 + 40;
            float y = title_menu() ? 960 : 505; /* (the menu is in the middle) */
            r_shape(W / 2.0f - half, y, 2 * half, 74, 37, 20, 20, 24, 235, 0, 1, 1);
            put(U.semi, 30, S.message, W / 2.0f, y + 37, 1500, 1, 1);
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
    case KEY_PLAY: case SDL_SCANCODE_AUDIOPLAY: return SDLK_AUDIOPLAY;
    case SDL_SCANCODE_PAUSE: return SDLK_PAUSE;
    case SDL_SCANCODE_STOP: case SDL_SCANCODE_AUDIOSTOP: return SDLK_AUDIOSTOP;
    case 285: return SDLK_AUDIOPREV; /* rewind */
    case 286: return SDLK_AUDIONEXT; /* fast forward */
    case KEY_CHANNEL_UP: return SDLK_PAGEUP;
    case KEY_CHANNEL_DOWN: return SDLK_PAGEDOWN;
    default: return k;
    }
}

/* The letters of an SDL_TEXTINPUT. LG's SDL has one more number before them (the input's serial, which read as
 * text gave a byte of 1), as it has in a key's event, which is why remote_key() finds a scancode. */
static char *typed(SDL_Event *e)
{
#ifdef __arm__
    return e->text.text + 4;
#else
    return e->text.text;
#endif
}

/* While the TV's keyboard is up: 1, if the key is about the text. A letter comes as SDL_TEXTINPUT too. */
static int typing_key(SDL_Keycode k)
{
    int erase = k == SDLK_BACKSPACE || k == SDL_SCANCODE_BACKSPACE, to = remote_key(k);
    if (k == SDL_SCANCODE_CLEAR || k == SDLK_CLEAR) { /* its "Clear all" */
        say("the TV's keyboard: cleared");
        grid_type("");
        return 1;
    }
    say("the TV's keyboard: a key%s", erase ? ", backspace" : is_back(to) ? ", back" : to == SDLK_RETURN ? ", return" : "");
    if (erase) grid_type(NULL);
    return erase || !(is_back(to) || to == SDLK_RETURN || to == SDLK_LEFT || to == SDLK_RIGHT || to == SDLK_UP || to == SDLK_DOWN);
}

/* The title in focus, when OK held on it opens its menu. */
static const Item *to_hold(void)
{
    if (S.menu || S.diagnostics || player_asked() || title_menu()) return NULL;
    const Item *it = S.screen == HOME ? focused() : S.screen == GRID ? grid_item() : S.screen == TITLE ? title_like() : NULL;
    return it && it->id > 0 ? it : NULL;
}

static void hold(void)
{
    const Item *it = to_hold();
    S.ok_at = 0;
    S.dirty = S.touched = 1;
    if (it) title_menu_open(it), S.message[0] = 0;
}

/* 0: the app ends. */
static int key(SDL_Keycode sym, int scancode)
{
    SDL_Keycode k = remote_key(sym);
    S.dirty = S.touched = 1;
    if (S.screen == GRID && grid_typing() && typing_key(sym)) return 1;
    if (k == SDLK_0 || ((k == KEY_YELLOW || k == SDLK_y) && !(S.screen == TITLE && !S.diagnostics && title_yellow()))) {
        S.diagnostics = !S.diagnostics;
        return 1;
    }
    if (k == KEY_YELLOW || k == SDLK_y) return 1;
    if (S.diagnostics && is_back(k)) {
        S.diagnostics = 0;
        return 1;
    }
    if (S.screen == PLAYER && (k == KEY_RED || k == KEY_GREEN)) k = k == KEY_RED ? SDLK_v : SDLK_s;
    if (S.screen == PLAYER && (k == SDLK_v || k == SDLK_s || player_media_key(k))) {
        player_key(k);
        return 1;
    }
    if (k == KEY_RED || k == SDLK_v) {
        if (S.menu || S.diagnostics || player_asked() || title_menu()) return 1;
        if (S.screen == HOME) red();
        if (S.screen == GRID) grid_red();
        return 1;
    }
    int arrow = k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN;
    if (!arrow && k != SDLK_RETURN && !is_back(k)) {
        say("key %d (scancode %d) does nothing", (int)sym, scancode);
        return 1;
    }
    if (title_menu()) {
        title_key(is_back(k) ? SDLK_ESCAPE : k);
        return 1;
    }
    if (S.screen == PLAYER) {
        player_key(is_back(k) ? SDLK_ESCAPE : k);
        return 1;
    }
    if (player_asked()) {
        if (is_back(k)) player_forget();
        return 1;
    }
    if (S.screen == TITLE) {
        title_key(is_back(k) ? SDLK_ESCAPE : k);
        if (!title_item()) S.screen = grid_is_open() ? GRID : HOME;
        return 1;
    }
    if (S.screen == LOGIN) return !is_back(k);
    if (S.menu) {
        if (k == SDLK_LEFT && S.pill > 0) S.pill--;
        else if (k == SDLK_RIGHT && S.pill < PARTS - 1) S.pill++;
        else if (k == SDLK_DOWN || (k == SDLK_RETURN && S.pill == S.part)) S.menu = 0, S.pill = S.part;
        else if (k == SDLK_RETURN) open_part(S.pill);
        else if (is_back(k) && S.part == HOME_PART) return 0;
        else if (is_back(k)) open_part(HOME_PART);
        return 1;
    }
    if (S.screen == SETTINGS) {
        if (settings_key(is_back(k) ? SDLK_ESCAPE : k)) return 1;
        if (k == SDLK_UP) S.menu = 1;
        else open_part(HOME_PART);
        return 1;
    }
    if (S.screen == GRID) {
        S.moved = SDL_GetTicks();
        if (grid_key(is_back(k) ? SDLK_ESCAPE : k)) {
            if (title_item()) S.screen = TITLE;
        } else if (k == SDLK_UP) {
            S.menu = 1;
        } else if (grid_is_part()) {
            open_part(HOME_PART);
        } else {
            grid_close();
            S.screen = HOME;
        }
        return 1;
    }
    if (is_back(k)) {
        if (S.part == HOME_PART) return 0;
        open_part(HOME_PART);
        return 1;
    }
    if (k == SDLK_UP && (S.screen == LOADING || !place(S.row))) {
        S.menu = 1;
        return 1;
    }
    if (S.screen == LOADING && k == SDLK_RETURN && S.message[0]) open_part(S.part);
    if (S.screen != HOME) return 1;
    if (k == SDLK_RETURN) {
        open_focused();
    } else move((k == SDLK_RIGHT) - (k == SDLK_LEFT), (k == SDLK_DOWN) - (k == SDLK_UP));
    return 1;
}

/* The pointer: the card under it takes the focus. */
static int point(int x, int y)
{
    S.touched = 1;
    if (title_menu()) {
        S.dirty = 1;
        return title_point(x, y);
    }
    if (S.screen == PLAYER) {
        S.dirty = 1;
        return player_point(x, y);
    }
    if (S.screen == TITLE && !player_asked()) {
        S.dirty = 1;
        return title_point(x, y);
    }
    if ((S.screen == HOME || S.screen == SETTINGS || S.screen == LOADING || grid_is_part()) && !player_asked() && y >= 40 && y < 120) {
        for (int i = 0; i < PARTS; i++) {
            if (x < S.pill_x[i] || x >= S.pill_x[i + 1]) continue;
            S.menu = S.dirty = 1;
            S.pill = i;
            return 1;
        }
        return 0;
    }
    if (S.screen == SETTINGS || S.screen == GRID) {
        if (S.screen == GRID ? !grid_point(x, y) : !settings_point(x, y)) return 0;
        S.menu = 0;
        S.dirty = 1;
        return 1;
    }
    if (S.screen != HOME || player_asked() || y < CARD_Y || y > CARD_Y + CARD_H) return 0;
    Row *r = &rows[S.row];
    float at = (x - CARD_X) / (float)PITCH + r->first;
    int k = (int)floorf(at);
    if (r->state != 1 || k < r->first || k >= r->first + SEEN || k >= r->n || (at - k) * PITCH > CARD_W) return 0;
    if (S.menu) S.menu = 0, S.dirty = 1;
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
    S.ok_at = 0;
    if (hidden) player_forget(), player_leave(); /* there's one video plane for all apps */
}

/* ---- start ---- */

/* Where the sign-in is kept: the first of these that can be written. */
static const char *data_dir(const char *base)
{
    static char dir[500];
    const char *home = getenv("HOME"), *set = getenv("KPUPPY_DATA");
    char *pref = SDL_GetPrefPath("KPuppy", KPUPPY_ID);
    char list[5][500] = { "" };
    snprintf(list[0], sizeof list[0], "%s", set ? set : "");
    snprintf(list[1], sizeof list[1], "%s", pref ? pref : "");
    if (home) snprintf(list[2], sizeof list[2], "%s/." KPUPPY_ID, home);
    snprintf(list[3], sizeof list[3], "%sdata", base);
    /* on a TV none of those can be written; this one can, and outlives a restart. Every app can write beside it, so the
     * folder has to be this app's own */
    strcpy(list[4], "/media/developer/" KPUPPY_ID);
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
    say("KPuppy " KPUPPY_VERSION "; SDL %d.%d.%d", sdl.major, sdl.minor, sdl.patch);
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
    S.glow = gfx_glow(256, 256);
    snprintf(ca, sizeof ca, "%sassets/cacert.pem", base);
    const char *data = data_dir(base);
    kp_init(data);
    disk_init(data);
    player_init(data);
    settings_init(data);
    net_decoded = darken;
    net_start(ca);
    video_see_through(S.win);
    video_start();
    if (kp_signed_in()) {
        tell_name(); /* each time, as the version may be a new one */
        settings_remind();
        open_part(HOME_PART);
    } else ask_code();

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
            case SDL_TEXTINPUT:
                if (S.screen != GRID || !grid_typing()) break; /* a computer's SDL sends it with every key */
                say("the TV's keyboard: %d bytes", (int)strlen(typed(&e)));
                if (*typed(&e)) grid_type(typed(&e)); /* (an empty one comes too, for its own bookkeeping) */
                S.dirty = 1;
                break;
            case SDL_KEYDOWN:
                if (remote_key(e.key.keysym.sym) == SDLK_RETURN) {
                    say("OK: down, repeat %d", e.key.repeat);
                    int held = (S.ok_at || S.ok_done) && SDL_GetTicks() - S.ok_seen < 1000; /* (the TV may not mark repeats as such) */
                    S.ok_seen = SDL_GetTicks();
                    if (held) break;
                    S.ok_done = 0;
                    if (to_hold()) { /* its own work is done once it comes up */
                        S.ok_at = SDL_GetTicks() | 1;
                        break;
                    }
                }
                if (!key(e.key.keysym.sym, (int)e.key.keysym.scancode)) running = 0;
                break;
            case SDL_KEYUP:
                if (remote_key(e.key.keysym.sym) != SDLK_RETURN) break;
                say("OK: up");
                if (S.ok_at) key(SDLK_RETURN, 0);
                S.ok_at = S.ok_done = 0;
                break;
            case SDL_MOUSEMOTION: point(e.motion.x, e.motion.y); break;
            case SDL_MOUSEBUTTONDOWN:
                say("pointer: down");
                if (S.screen == LOGIN || (S.screen == LOADING && S.message[0]) || point(e.button.x, e.button.y)) {
                    if (to_hold()) S.ok_at = SDL_GetTicks() | 1;
                    else key(SDLK_RETURN, 0);
                }
                break;
            case SDL_MOUSEBUTTONUP:
                say("pointer: up");
                if (S.ok_at) key(SDLK_RETURN, 0);
                S.ok_at = 0;
                break;
            case SDL_MOUSEWHEEL: if ((S.screen == HOME || S.screen == TITLE || S.screen == SETTINGS || S.screen == GRID || S.screen == PLAYER) && e.wheel.y) key(e.wheel.y < 0 ? SDLK_DOWN : SDLK_UP, 0); break;
            case SDL_APP_DIDENTERBACKGROUND: hide(1); break;
            case SDL_APP_DIDENTERFOREGROUND: hide(0); break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_HIDDEN || e.window.event == SDL_WINDOWEVENT_MINIMIZED) hide(1);
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || e.window.event == SDL_WINDOWEVENT_SHOWN || e.window.event == SDL_WINDOWEVENT_RESTORED) hide(0);
                break;
            }
        }
        Uint32 now = SDL_GetTicks();
        if (S.ok_at && (Sint32)(now - S.ok_at) > 500) hold(), S.ok_done = 1;
        /* while something moves, one answer a frame: a picture takes milliseconds to hand to the GPU */
        for (Result *r; (r = net_poll());) {
            take(r);
            result_free(r);
            if (moving) break;
        }
        if (S.poll_at && S.screen == LOGIN && (Sint32)(now - S.poll_at) >= 0) {
            S.poll_at = 0;
            if (S.code_shown) job_call(kp_poll_code, NULL, TAG_POLL, 0);
            else ask_code();
        }
        if (S.stale && S.screen == HOME) rows_again();
        want_picture(now);
        if (S.screen == GRID && grid_tick(now)) S.dirty = 1;
        VideoInfo v = video_info();
        if (S.screen == PLAYER) {
            player_tick(now, &v);
            v = video_info();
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
        unsigned backdrops = r_backdrops_drawn(0);
        static unsigned textures_before; /* (a poster's is made before the frame) */
        int fading = S.pic_in > 0 && S.pic_in < 1;
        Uint64 t0 = SDL_GetPerformanceCounter();
        double gap = last ? (double)(t0 - last) / tick : 1 / 60.0;
        last = t0;
        S.dirty = 0;
        /* whole refreshes, so even motion is even however late the loop woke */
        render((float)fmin(0.1, fmax(1, floor(gap * 60 + 0.5)) / 60), &v);
        double work = (double)(SDL_GetPerformanceCounter() - t0) / tick * 1000;
        static const char *const name[] = { "signing in", "loading", "home", "catalogue", "settings", "title", "player" };
        static int first;
        struct Pace *p = &pace[S.screen];
        p->frames++;
        p->late += gap > 0.025;
        p->work += ((float)work - p->work) / (p->frames < 200 ? p->frames : 200);
        if (p->frames > 30 && work > p->worst) p->worst = (float)work;
        if (!first++) say("first frame %.2f s after SDL's start", SDL_GetTicks() / 1000.0);
        if (p->frames % 300 == 0) say("%s: frames %u, late %u, work %.1f ms, worst %.1f ms, memory %d MB", name[S.screen], p->frames, p->late, p->work, p->worst, resident_mb());
        if (S.screen == HOME && p->frames % 300 == 0) costs_say();
        r_present();
        static int cost; /* of the frame before: it's what makes this one late */
        if (S.screen == HOME) {
            if (gap > 0.025) costs[cost].late++;
            cost = (r_backdrops_drawn(0) != backdrops) + 2 * fading + 4 * (r_textures_made() != textures_before);
            costs[cost].frames++;
            costs[cost].work += work;
        }
        textures_before = r_textures_made();
        if (!moving) last = 0;
    }
    player_leave();
    for (Uint32 since = SDL_GetTicks(); player_saving() && SDL_GetTicks() - since < 2000; SDL_Delay(10)) {
        Result *r = net_poll();
        if (r) take(r), result_free(r);
    }
    video_quit();
    say("the end; memory %d MB", resident_mb());
    SDL_Quit();
    _exit(0); /* the workers may be in the middle of a request */
}
