/* The home screen's rows, and those of the other parts of the menu that have some. */
#include "home.h"
#include "disk.h"
#include "grid.h"
#include "log.h"
#include "net.h"
#include "settings.h"
#include "title.h"
#include "ui.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PANEL_H = CARD_H + 72 };
#define PANEL_X 48
#define CARD_X LEFT
#define PANEL_Y (DOWN < 0 ? TABS_Y - 342 : TALL ? 540 : 616) /* sideways a phone has room for one row over its bar */
#define PANEL_W (W - 2 * PANEL_X)
#define CARD_Y (PANEL_Y + (PHONE ? 8 : 36)) /* a phone has no panel around them */
#define SEEN (PHONE ? CARDS_ACROSS : (PANEL_W - 2) / PITCH) /* 7 on a TV */
#define ROW_PITCH (PHONE ? CARD_H + 84 : PANEL_H + 68)
#define AT(r, x) strip_x(x, (r)->n, SEEN, PITCH, CARD_W)
enum { TAG_ROW = TAG_HOME, TAG_POSTER, TAG_DETAILS, TAG_CHANGED };

typedef struct {
    const char *title;
    List list;               /* what: 0: types[]. Of genres, collections, folders and types it's tiles, their ids below 0 */
    Item *items;
    Card *cards;
    int n, state, focus, first; /* state: 0 asked, 1 there, 2 empty or failed */
    int times;               /* how often its titles were changed under it */
    int old;                 /* what it had the last time, till the cinema answers */
    float x, xv;
    int part;                /* NEWS, REST: only the series with new episodes, or without: two rows of one list, one after the other */
} Row;
enum { NEWS = 1, REST };

static Row home_rows[] = {
    { "Продолжить просмотр", { KP_BEGUN } },
    { "Новые серии", { KP_FOLLOWED }, .part = NEWS },
    { "Мои сериалы", { KP_FOLLOWED }, .part = REST },
    { "Популярные фильмы", { KP_LATELY, "movie", 20 } },
    { "Новые фильмы", { KP_NEW, "movie", 20 } },
    { "Популярные сериалы", { KP_LATELY, "serial", 20 } },
    { "Новые сериалы", { KP_NEW, "serial", 20 } },
};
static Row movie_rows[] = {
    { "Новые", { KP_NEW, "movie", 40 } },
    { "Сейчас смотрят", { KP_HOT, "movie", 40 } },
    { "Каталог по жанрам", { KP_GENRES, "movie" } },
    { "Популярные", { KP_POPULAR, "movie", 40 } },
    { "Любимое у зрителей", { KP_LIKED, "movie", 40 } },
    { "С высокой оценкой", { KP_BY_KINOPOISK, "movie", 40 } },
};
static Row serial_rows[] = {
    { "Новые", { KP_NEW, "serial", 40 } },
    { "Сейчас смотрят", { KP_HOT, "serial", 40 } },
    { "Каталог по жанрам", { KP_GENRES, "serial" } },
    { "Популярные", { KP_POPULAR, "serial", 40 } },
    { "Любимое у зрителей", { KP_LIKED, "serial", 40 } },
    { "С высокой оценкой", { KP_BY_KINOPOISK, "serial", 40 } },
};
static const struct { const char *type, *name; } types[] = {
    { "multfilm", "Мультфильмы" }, { "multserial", "Мультсериалы" }, { "anime", "Аниме" },
    { "documovie", "Документальные фильмы" }, { "docuserial", "Документальные сериалы" }, { "concert", "Концерты" }, { "tvshow", "ТВ-шоу" }, { "3D", "3D" },
};
static Row more_rows[] = {
    { "Мультфильмы", { KP_POPULAR, "multfilm" } },
    { "Мультсериалы", { KP_POPULAR, "multserial" } },
    { "Аниме", { KP_POPULAR, "anime" } },
    { "Документальные фильмы", { KP_NEW, "documovie", 40 } },
    { "Подборки", { KP_COLLECTIONS } },
    { "Каталоги", { 0 } },
    { "Документальные сериалы", { KP_NEW, "docuserial", 40 } },
    { "Концерты", { KP_NEW, "concert", 40 } },
    { "ТВ-шоу", { KP_NEW, "tvshow", 40 } },
    { "3D", { KP_NEW, "3D", 40 } },
};
static Row my_rows[] = {
    { "История", { KP_HISTORY, .many = 40 } },
    { "Мои сериалы", { KP_FOLLOWED } },
    { "Закладки", { KP_FOLDERS } },
    { "Закладки", { KP_FOLDER } }, /* where there are no folders */
};
/* By their number, HOME_ROWS and so on. */
#define ROWS(r) { r, sizeof r / sizeof *r }
static const struct { Row *rows; int n; } sets[] = { { NULL, 0 }, ROWS(home_rows), ROWS(movie_rows), ROWS(serial_rows), ROWS(more_rows), ROWS(my_rows) };
static Row *rows = home_rows; /* those that are open */
static int rows_n;

static struct {
    const char *name;         /* what they're a part of, as it's called */
    int gen;                  /* an answer to what was asked before is dropped */
    int known;                /* enough of them to be shown */
    int failed;               /* a row's answer didn't come */
    int row;
    float y, yv;              /* the scroll, in rows */
    int stale;                /* what the account has watched or keeps has changed: its rows are to be asked for anew */
    int asked;                /* the title whose details are awaited */
    const Item *sure;         /* what the red key is to be pressed for once more */
    Uint32 sure_at;
    Uint32 row_at;            /* the move to a row whose posters aren't all there yet */
    int hero_id;              /* the title whose words are shown */
    float hero_in;
} P;

static Item *focused(void)
{
    if (!rows_n) return NULL;
    Row *r = &rows[P.row];
    return r->state == 1 ? &r->items[r->focus] : NULL;
}

const Item *home_item(void) { return focused(); }

Tex *home_poster(void)
{
    const Row *r = &rows[P.row];
    return rows_n && r->state == 1 ? r->cards[r->focus].poster : NULL;
}

/* Where a row is among those shown. */
static int place(int row)
{
    int n = 0;
    for (int i = 0; i < row; i++) n += rows[i].state != 2;
    return n;
}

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
    for (int i = 0; i < n; i++) if (cinema->list_address(&(List){ KP_NEW, types[i].type }, 0)) add_tile(r, i, T(types[i].name));
    r->state = 1;
}

static void genres(Row *r, const char *json)
{
    int n;
    Option *all = kp_options(json, r->list.type, &n);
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

/* What a row asks the cinema for. */
static int has_titles(const Row *r)
{
    return r->list.what && r->list.what != KP_GENRES && r->list.what != KP_COLLECTIONS && r->list.what != KP_FOLDERS;
}

/* What the cinema answered to a row's question. */
static void fill_row(Row *r, const char *json)
{
    if (r->list.what == KP_GENRES) genres(r, json);
    else if (r->list.what == KP_FOLDERS) folders(r, json);
    else r->items = kp_items(json, &r->n);
    for (int i = 0; i < r->n && r->list.what == KP_COLLECTIONS; i++) r->items[i].id = -1 - r->items[i].id;
    if (r->part) {
        int all = r->n;
        r->n = 0;
        for (int i = 0; i < all; i++) {
            if (!r->items[i].fresh == (r->part == REST)) r->items[r->n++] = r->items[i];
            else kp_item_free(&r->items[i]);
        }
    }
    /* series with new episodes come first */
    for (int i = 1, to = 0; i <= r->n && has_titles(r); i++) {
        Item it = r->items[i - 1];
        if (!it.fresh) continue;
        memmove(&r->items[to + 1], &r->items[to], (size_t)(i - 1 - to) * sizeof it);
        r->items[to++] = it;
    }
}

/* To the log: how long after a move the row in focus had all its posters. */
static void row_whole(void)
{
    Row *r = &rows[P.row];
    if (!P.row_at) return;
    for (int k = r->first; k < r->n && k < r->first + SEEN; k++) if (!r->cards[k].poster && !r->cards[k].failed && r->items[k].poster[0]) return;
    say("row %d: its posters %u ms after the move", P.row, SDL_GetTicks() - P.row_at);
    P.row_at = 0;
}

/* A card's number in the questions about it: an answer about a card that was there before says nothing of this one. */
static int card_at(int row, int k) { return rows[row].times * 100000 + row * 1000 + k; }

/* The card an answer is about, or NULL. */
static Card *card_of(const Result *r)
{
    Row *w = &rows[r->a / 1000 % 100];
    return r->b == P.gen && w->times == r->a / 100000 ? &w->cards[r->a % 1000] : NULL;
}

static void keep_posters(void)
{
    int here = place(P.row);
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        int off = abs(place(i) - here);
        for (int k = 0; k < r->n; k++)
            keep_picture(&r->cards[k], r->items[k].poster, off <= 2 && k >= r->first - 3 && k < r->first + SEEN + 5, TAG_POSTER, card_at(i, k), P.gen, CARD_W * 11 / 10, CARD_H * 11 / 10, 2 + off * 20 + abs(k - r->focus));
    }
}

/* A row's newer titles in place of those shown: the focus stays on its title, and those that were there keep their pictures. */
static void row_anew(Row *w, const char *json, int touched)
{
    int here = place(P.row), id = w->n && touched ? w->items[w->focus].id : 0, focus = w->focus;
    for (int k = 0; k < w->n; k++) if (w->cards[k].asked && !w->cards[k].poster) job_drop(TAG_POSTER, card_at((int)(w - rows), k), P.gen);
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
            if (!has_titles(w)) break;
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
    if (rows[P.row].state != 1) { /* it was the last title of the row */
        int i = P.row;
        while (i < rows_n && rows[i].state != 1) i++;
        if (i == rows_n) for (i = P.row; i > 0 && rows[i].state != 1;) i--;
        P.row = i;
    }
    P.y += (float)(place(P.row) - here); /* what's looked at stays where it is */
    P.sure = NULL;
    P.asked = 0; /* its answer is about a card that was */
    say("row %d: anew, %d", (int)(w - rows), w->n);
    keep_posters();
}

void home_open(int which, const char *name)
{
    P.gen++;
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        for (int k = 0; k < r->n; k++) {
            kp_item_free(&r->items[k]);
            r_tex_free(&r->cards[k].poster);
        }
        free(r->items);
        free(r->cards);
        *r = (Row){ .title = r->title, .list = r->list, .part = r->part };
    }
    P.name = name;
    P.sure = NULL;
    P.stale = P.known = P.asked = P.failed = 0;
    rows_n = sets[which].n;
    if (!rows_n) return;
    rows = sets[which].rows;
    int from = 0;
    if (which == HOME_ROWS && !settings.watching) while (from < 3) rows[from++].state = 2; /* as though they were empty */
    /* the last asked goes first (net.c), so from the bottom up */
    net_hold(1);
    for (int i = rows_n - 1; i >= from; i--) {
        Row *r = &rows[i];
        size_t len;
        if (!r->list.what) {
            catalogues(r);
            continue;
        }
        const char *address = cinema->list_address(&r->list, 0);
        if (!address) { /* it has none */
            r->state = 2;
            continue;
        }
        char *was = disk_get(address, &len, 30);
        if (was) {
            fill_row(r, was);
            r->cards = calloc((size_t)(r->n ? r->n : 1), sizeof *r->cards);
            r->state = r->n ? 1 : 2;
            r->old = 1;
            free(was);
        }
        if (r->part != REST) cinema->ask_list(&r->list, 0, TAG_ROW, i, P.gen);
    }
    net_hold(0);
    P.row = 0;
    P.y = P.yv = 0;
}

void home_forget(void) { P.gen++; }

/* The first row that has something. */
static void to_first(void)
{
    for (P.row = 0; rows[P.row].state != 1 && P.row < rows_n - 1;) P.row++;
}

int home_known(void)
{
    int known = 0, any = 0, waited = 0;
    for (int i = 0; i < rows_n; i++) {
        if (rows[i].state && known == i) known++;
        waited |= rows[i].old;
        any |= rows[i].state == 1 && known > i; /* (one further down may be there sooner) */
    }
    if (!P.known && known >= (rows_n < 3 ? rows_n : 3) && any) {
        to_first();
        P.known = 1;
        focus_moved = SDL_GetTicks() - 1000;
        say("rows: %s", waited ? "as they were the last time" : "as the cinema has them");
        keep_posters();
    }
    return P.known ? 1 : known == rows_n && !waited ? (P.failed ? -1 : -2) : 0;
}

void rows_stale(void) { P.stale = 1; }

/* The account's own rows; what's there stays till the answers come (row_anew). */
static void rows_again(void)
{
    P.stale = 0;
    if (rows == home_rows && !settings.watching) return;
    for (int i = rows_n - 1; i >= 0; i--)
        if (rows[i].list.what >= KP_BEGUN && rows[i].part != REST && cinema->list_address(&rows[i].list, 0)) cinema->ask_list(&rows[i].list, 0, TAG_ROW, i, P.gen);
}

void home_tick(void)
{
    if (P.stale) rows_again();
}

int home_asked(const Result *r) { return r->tag >= TAG_HOME && r->tag <= TAG_CHANGED && r->tag != TAG_POSTER && r->b == P.gen; }

/* The answer for a row; same: it's what the disk had. */
static void take_row(int i, const Result *r, int same, int touched)
{
    Row *w = &rows[i];
    int old = w->old;
    w->old = 0;
    if (w->state) {
        int id = focused() ? focused()->id : 0;
        if (r->status == 200 && !same) row_anew(w, r->body, touched);
        else if (old && r->status != 200) message(named("%s не отвечает"), 4000);
        if (!touched) { /* as though it had been there from the first */
            to_first();
            P.y = (float)place(P.row);
            if (!focused() || focused()->id != id) focus_moved = SDL_GetTicks();
        }
    } else {
        if (r->status == 200) fill_row(w, r->body);
        else P.failed = 1;
        w->cards = calloc((size_t)(w->n ? w->n : 1), sizeof *w->cards);
        w->state = w->n ? 1 : 2;
        if (!w->n) say("row %d: nothing (status %d)", i, r->status);
    }
    if (P.known) keep_posters();
}

void home_take(Result *r, int touched)
{
    if (r->b != P.gen) return;
    switch (r->tag) {
    case TAG_ROW: {
        int same = r->status == 200 && !disk_put(cinema->list_address(&rows[r->a].list, 0), r->body, strlen(r->body));
        take_row(r->a, r, same, touched);
        if (rows[r->a].part == NEWS) take_row(r->a + 1, r, same, touched);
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
        P.asked = 0; /* (the same title may be in another row, too) */
        if (!card_of(r)) return;
        Item *it = &rows[r->a / 1000 % 100].items[r->a % 1000];
        if (!kp_details(r->body, it)) it->detailed = 1; /* what there is will do */
        else disk_put(cinema->about_address(it->id), r->body, strlen(r->body));
        break;
    }
    case TAG_CHANGED:
        if (r->status == 200) P.stale = 1;
        else message(T("Не получилось удалить"), 4000);
        break;
    }
}

int home_details(void)
{
    Item *it = focused();
    if (!it || P.asked == it->id) return 0;
    size_t len;
    char *was = disk_get(cinema->about_address(it->id), &len, 7);
    if (was) kp_details(was, it), it->detailed = 1;
    else P.asked = it->id, cinema->ask_about(it->id, TAG_DETAILS, card_at(P.row, rows[P.row].focus), P.gen);
    free(was);
    return was != NULL;
}

/* ---- keys ---- */

/* A title's page, or a tile's catalogue. */
static void open_focused(void)
{
    const Item *it = focused();
    const Row *r = &rows[P.row];
    if (!it) return;
    if (it->id > 0) {
        title_open(it);
        return;
    }
    int id = -1 - it->id;
    if (r->list.what == KP_GENRES) grid_open(r->list.type, P.name, id);
    else if (r->list.what == KP_COLLECTIONS) grid_list(KP_COLLECTION, id, it->title);
    else if (r->list.what == KP_FOLDERS && !id) grid_name();
    else if (r->list.what == KP_FOLDERS) grid_list(KP_FOLDER, id, it->title);
    else grid_open(types[id].type, T(types[id].name), 0);
}

static void move(int dx, int dy)
{
    Row *r = &rows[P.row];
    if (dy) {
        int i = P.row + dy;
        while (i >= 0 && i < rows_n && rows[i].state != 1) i += dy;
        if (i < 0 || i >= rows_n) return;
        P.row = i;
        P.row_at = SDL_GetTicks();
    } else {
        if (!strip_move(r->n, &r->focus, &r->first, SEEN, dx)) return;
    }
    focus_moved = SDL_GetTicks();
    keep_posters();
    row_whole();
}

/* The red key: a folder goes, or a title from the history. Neither can be taken back, so it's pressed twice. */
void home_red(void)
{
    char s[220];
    int what = rows[P.row].list.what;
    const Item *it = focused();
    if (!it || (what == KP_HISTORY && !cinema->tell_forget) || (what == KP_FOLDERS ? it->id == -1 : what != KP_HISTORY)) return;
    if (P.sure != it || SDL_GetTicks() - P.sure_at > 5000) {
        P.sure = it;
        P.sure_at = SDL_GetTicks();
        snprintf(s, sizeof s, what == KP_FOLDERS ? T("Удалить папку «%.120s»? Нажми красную ещё раз.") : T("Убрать из истории «%.120s»? Нажми красную ещё раз."), it->title);
        message(s, 5000);
        return;
    }
    P.sure = NULL;
    message("", 0);
    if (what == KP_FOLDERS) cinema->tell_no_folder(-1 - it->id, TAG_CHANGED, 0, P.gen);
    else cinema->tell_forget(it->id, TAG_CHANGED, 0, P.gen);
}

int home_key(SDL_Keycode k)
{
    if (k == SDLK_UP && !place(P.row)) return 0;
    if (k == SDLK_RETURN) open_focused();
    else move((k == SDLK_RIGHT) - (k == SDLK_LEFT), (k == SDLK_DOWN) - (k == SDLK_UP));
    return 1;
}

/* The row that's drawn at y, or -1. */
static int row_at(int y)
{
    for (int i = 0; i < rows_n; i++) {
        float top = PANEL_Y - 56 + ((float)place(i) - P.y) * ROW_PITCH;
        if (rows[i].state == 1 && y >= top && y < top + ROW_PITCH) return i;
    }
    return -1;
}

int home_drag(const Drag *d)
{
    static int row;
    int was = P.row, first = 0;
    if (!rows_n) return 0;
    if (d->tall) {
        int all = place(rows_n), to = drag(&P.y, &P.yv, -d->by / ROW_PITCH, d->end, all ? all - 1 : 0);
        for (int i = 0; i < rows_n; i++) if (rows[i].state == 1 && place(i) == to) P.row = i;
    } else {
        if (!U.held && !d->end) row = row_at(d->y);
        if (row < 0 || row >= rows_n || rows[row].state != 1) return 1;
        Row *r = &rows[row];
        first = r->first;
        r->first = drag(&r->x, &r->xv, -d->by / PITCH, d->end, r->n > SEEN ? r->n - SEEN : 0);
        first = first != r->first;
        if (r->focus < r->first) r->focus = r->first;
        if (r->focus >= r->first + SEEN) r->focus = r->first + SEEN - 1;
    }
    if (P.row == was && !first) return 1;
    focus_moved = SDL_GetTicks();
    if (P.row != was) P.row_at = focus_moved;
    keep_posters();
    row_whole();
    return 1;
}

int home_point(int x, int y)
{
    if (U.finger) {
        int i = row_at(y);
        if (i < 0) return 0;
        y -= (int)(((float)place(i) - P.y) * ROW_PITCH);
        if (y < CARD_Y || y > CARD_Y + CARD_H) return 0;
        P.row = i;
    }
    if (y < CARD_Y || y > CARD_Y + CARD_H) return 0;
    Row *r = &rows[P.row];
    float at = (x - CARD_X) / (float)PITCH + AT(r, (float)r->first);
    int k = (int)floorf(at);
    if (r->state != 1 || k < 0 || k < r->first - PHONE || k >= r->first + SEEN + PHONE || k >= r->n || (at - k) * PITCH > CARD_W) return 0;
    if (k != r->focus) {
        r->focus = k; /* (the row stays put, or it would run away under the pointer) */
        focus_moved = SDL_GetTicks();
    }
    return 1;
}

/* ---- drawing ---- */

/* The words of the title in focus. */
static void draw_hero(void)
{
    Item *it = NULL;
    for (int i = 0; i < rows_n && !it; i++)
        for (int k = 0; k < rows[i].n && !it; k++)
            if (rows[i].items[k].id == P.hero_id) it = &rows[i].items[k];
    /* the row it's in now may say more than the first one it's found in */
    Item *f = focused();
    if (f && f->id == P.hero_id) it = f;
    if (!it) return;
    draw_about(it, PHONE ? PANEL_Y - 92 : 520, DOWN < 0, P.hero_in);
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
        put_lines(U.bold, 20, r->items[k].title, x + (PHONE ? 14 : 16), y + h - 34 - (float)(lines - 1) * 28, CARD_W - 24, 4, 28, alpha, 0);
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
        float d = place(i) - P.y, y = d * ROW_PITCH;
        /* a row that has gone up clears the way for the words above */
        float alpha = d < 0 ? fmaxf(0, 1 + d * 2.2f) : 1;
        if (alpha <= 0 || PANEL_Y + y - 60 > H) continue;
        int said = put(U.semi, 30, T(r->title), LEFT, PANEL_Y - 28 + y, 0, 0, alpha * (0.62f + 0.38f * fmaxf(0, 1 - fabsf(d))));
        if (!U.finger && i == P.row && r->state == 1 && (r->list.what == KP_FOLDERS ? r->items[r->focus].id != -1 : r->list.what == KP_HISTORY && cinema->tell_forget))
            put(U.medium, 24, r->list.what == KP_FOLDERS ? T("Красная кнопка удалит папку") : T("Красная кнопка уберёт из истории"), LEFT + (float)said + 30, PANEL_Y - 27 + y, 0, 0, alpha * 0.6f);
        for (int pass = 0; pass < 2; pass++) { /* the focused card over its neighbours */
            for (int k = 0; k < (r->state ? r->n : SEEN); k++) {
                float x = CARD_X + ((float)k - AT(r, r->x)) * PITCH;
                if (x < -CARD_W - U.side || x > W + U.side) continue;
                /* the panel's ends: a card passes out of sight there */
                float edge = fminf((x - PANEL_X + 60) / 90, (PANEL_X + PANEL_W + 60 - x - CARD_W) / 90);
                float a = PHONE ? alpha : alpha * fmaxf(0, fminf(1, edge));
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

void home_update(float dt, int focus)
{
    Item *it = focused();
    spring(&P.y, &P.yv, (float)place(P.row), 0.5f, 1, dt);
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        spring(&r->x, &r->xv, (float)r->first, 0.45f, 1, dt);
        for (int k = 0; k < r->n; k++) {
            int on = i == P.row && k == r->focus && focus && !U.finger;
            spring(&r->cards[k].s, &r->cards[k].sv, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
            if (r->cards[k].poster) fade(&r->cards[k].in, 1, 0.25f, dt);
        }
    }
    /* the words leave at once, and the next come when the focus rests */
    if (it && it->id != P.hero_id) {
        fade(&P.hero_in, 0, 0.1f, dt);
        if (P.hero_in <= 0 && SDL_GetTicks() - focus_moved > 90) P.hero_id = it->id;
        moving = 1;
    } else {
        fade(&P.hero_in, 1, 0.22f, dt);
    }
}

void home_draw(void)
{
    draw_hero();
    part("words");
    if (!PHONE) r_glass_edge(&(Glass){ .x = PANEL_X, .y = PANEL_Y, .w = PANEL_W, .h = PANEL_H, .radius = 58, .lens = 1, .light_x = -0.6f, .light_y = -0.8f, .alpha = 1, .blurred = U.blurred }, 60);
    part("panel");
    draw_rows();
    part("rows");
}
