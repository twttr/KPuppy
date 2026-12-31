/* See rows.h. */
#include "rows.h"
#include "disk.h"
#include "grid.h"
#include "log.h"
#include "settings.h"
#include "title.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NEWS = 1, REST };
enum { PLACES_KEPT = 3 * PLACES_MOST };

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
static Row search_rows[] = { { "Каталог по жанрам", { KP_GENRES, "movie" } } }; /* under an empty search of a system's own views */
/* By their number, HOME_ROWS and so on. */
#define ROWS(r) { r, sizeof r / sizeof *r }
static const struct { Row *rows; int n; } sets[] = { { NULL, 0 }, ROWS(home_rows), ROWS(movie_rows), ROWS(serial_rows), ROWS(more_rows), ROWS(my_rows), ROWS(search_rows) };
_Static_assert(sizeof more_rows / sizeof *more_rows <= ROWS_MOST, "ROWS_MOST");
Row *rows = home_rows;
int rows_n;
int rows_places_too;

static struct {
    const char *name;         /* what they're a part of, as it's called */
    int gen;                  /* an answer to what was asked before is dropped */
    int known;                /* enough of them to be shown */
    int failed;               /* a row's answer didn't come */
    int stale;                /* the account's rows are to be asked for anew */
    int asked;                /* the title whose details are awaited */
    struct { int id, state; Uint32 at; } place[PLACES_KEPT]; /* the titles whose places were asked for: 1 awaited, 2 answered, 3 answered lately, for rows that are no more. id 0: a free one */
    int fresh;                /* the first one's place is to be asked for anew */
} P;

static void add_tile(Row *r, int id, const char *name)
{
    r->items[r->n].id = -1 - id;
    snprintf(r->items[r->n++].title, sizeof r->items->title, "%s", name);
}

static void catalogues(Row *r)
{
    int n = sizeof types / sizeof *types;
    r->items = calloc((size_t)n, sizeof *r->items);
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
    for (int i = 1, to = 0; i <= r->n && has_titles(r) && !r->places; i++) {
        Item it = r->items[i - 1];
        if (!it.fresh) continue;
        memmove(&r->items[to + 1], &r->items[to], (size_t)(i - 1 - to) * sizeof it);
        r->items[to++] = it;
    }
}

/* A row's newer titles in place of those there, which leave them what was asked about each. */
static void row_anew(Row *w, const char *json)
{
    Row was = *w;
    w->items = NULL;
    w->n = 0;
    fill_row(w, json);
    w->state = w->n ? 1 : 2;
    w->times++;
    for (int k = 0; k < w->n && has_titles(w); k++) {
        for (int i = 0; i < was.n; i++) {
            if (was.items[i].id != w->items[k].id) continue;
            Item old = was.items[i];
            was.items[i] = w->items[k];
            w->items[k] = old;
            w->items[k].fresh = was.items[i].fresh;
            break;
        }
    }
    for (int i = 0; i < was.n; i++) kp_item_free(&was.items[i]);
    free(was.items);
    P.asked = 0; /* its answer is about a title that was */
    if (w->places) P.fresh = 1;
    say("row %d: anew, %d", (int)(w - rows), w->n);
}

/* What was asked of the rows that go is asked no more. The places told lately needn't be asked for again (they're on the disk). */
static void drop_asked(void)
{
    int n = 0;
    for (int i = 0; i < rows_n; i++) job_drop(TAG_ROW, i, P.gen);
    for (int i = 0; i < PLACES_KEPT && P.place[i].id; i++) {
        if (P.place[i].state == 1) job_drop(TAG_LEFT, P.place[i].id, P.gen);
        else if (SDL_GetTicks() - P.place[i].at < 600000) P.place[n] = P.place[i], P.place[n++].state = 3;
    }
    memset(P.place + n, 0, sizeof *P.place * (size_t)(PLACES_KEPT - n));
    P.gen++;
}

void rows_open(int which, const char *name)
{
    drop_asked();
    for (int i = 0; i < rows_n; i++) {
        Row *r = &rows[i];
        for (int k = 0; k < r->n; k++) kp_item_free(&r->items[k]);
        free(r->items);
        *r = (Row){ .title = r->title, .list = r->list, .part = r->part };
        if (rows == home_rows && !i) r->list = (List){ KP_BEGUN };
    }
    P.name = name;
    P.stale = P.known = P.asked = P.failed = 0;
    P.fresh = 1;
    rows_n = sets[which].n;
    if (!rows_n) return;
    rows = sets[which].rows;
    if (which == HOME_ROWS && rows_places_too) {
        rows[0].places = 1;
        if (cinema == &kinopub) rows[0].list = (List){ KP_HISTORY, .many = 50 }; /* (its list of what's begun has only films) */
    }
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
            r->state = r->n ? 1 : 2;
            r->old = 1;
            free(was);
        }
        if (r->part != REST) cinema->ask_list(&r->list, 0, TAG_ROW, i, P.gen);
    }
    net_hold(0);
}

void rows_forget(void)
{
    drop_asked();
    memset(P.place, 0, sizeof P.place);
}

int rows_known(void)
{
    int known = 0, any = 0, waited = 0;
    for (int i = 0; i < rows_n; i++) {
        if (rows[i].state && known == i) known++;
        waited |= rows[i].old;
        any |= rows[i].state == 1 && known > i; /* (one further down may be there sooner) */
    }
    if (!P.known && known >= (rows_n < 3 ? rows_n : 3) && any) {
        P.known = 1;
        say("rows: %s", waited ? "as they were the last time" : "as the cinema has them");
    }
    return P.known ? 1 : known == rows_n && !waited ? (P.failed ? -1 : -2) : 0;
}

void rows_stale(void) { P.stale = 1; }

/* The account's own rows; what's there stays till the answers come (row_anew). */
void rows_tick(void)
{
    if (!P.stale) return;
    P.stale = 0;
    P.fresh = 1;
    if (rows == home_rows && !settings.watching) return;
    for (int i = rows_n - 1; i >= 0; i--)
        if (rows[i].list.what >= KP_BEGUN && rows[i].part != REST && cinema->list_address(&rows[i].list, 0)) cinema->ask_list(&rows[i].list, 0, TAG_ROW, i, P.gen);
}

int rows_asked(const Result *r) { return r->tag >= TAG_ROW && r->tag < ROWS_TAGS && r->b == P.gen; }

/* The answer for a row; same: it's what the disk had. 1: it has other titles now. */
static int take_row(int i, const Result *r, int same)
{
    Row *w = &rows[i];
    int old = w->old;
    w->old = 0;
    if (w->state) {
        if (r->status == 200 && !same) row_anew(w, r->body);
        else if (old && r->status != 200) message(named("%s не отвечает"), 4000);
        return r->status == 200 && !same;
    }
    if (r->status == 200) fill_row(w, r->body);
    else P.failed = 1;
    w->state = w->n ? 1 : 2;
    if (!w->n) say("row %d: nothing (status %d)", i, r->status);
    return 1;
}

unsigned rows_take(const Result *r)
{
    if (r->b != P.gen) return 0;
    if (r->tag == TAG_ROW) {
        int i = r->a, same = r->status == 200 && !disk_put(cinema->list_address(&rows[i].list, 0), r->body, strlen(r->body));
        unsigned changed = (unsigned)take_row(i, r, same) << i;
        if (rows[i].part == NEWS) changed |= (unsigned)take_row(i + 1, r, same) << (i + 1);
        return changed;
    }
    if (r->tag == TAG_LEFT) {
        for (int i = 0; i < PLACES_KEPT; i++) if (P.place[i].id == r->a) P.place[i].state = 2, P.place[i].at = SDL_GetTicks();
        for (int i = 0; i < rows_n; i++)
            for (int k = 0; k < rows[i].n && rows[i].places; k++)
                if (rows[i].items[k].id == r->a && r->status == 200 && kp_place(r->body, &rows[i].items[k])) disk_put(cinema->about_address(r->a), r->body, strlen(r->body));
        return 0;
    }
    if (r->tag == TAG_CHANGED || r->tag == TAG_NEW_FOLDER) {
        if (r->status == 200) P.stale = 1;
        else message(r->tag == TAG_CHANGED ? T("Не получилось удалить") : T("Не получилось создать папку"), 4000);
    } else {
        P.asked = 0; /* (the same title may be in another row, too) */
        Row *w = &rows[r->a / 1000 % 100];
        if (w->times != r->a / 100000) return 0; /* it's of one that was there before */
        Item *it = &w->items[r->a % 1000];
        if (!kp_details(r->body, it)) it->detailed = 1; /* what there is will do */
        else disk_put(cinema->about_address(it->id), r->body, strlen(r->body));
    }
    return 0;
}

/* ---- where what's begun was left ---- */

/* shortcut: of the titles that left the row the places stay taken, so after 60 others in one visit the newest are shown without theirs */
static int asked_place(int id)
{
    for (int i = 0; i < PLACES_KEPT; i++) {
        if (P.place[i].id == id) return i;
        if (!P.place[i].id) return P.place[i].id = id, i;
    }
    return -1;
}

void rows_places(int row)
{
    Row *w = &rows[row];
    int ask[PLACES_MOST], n = 0, most = PLACES_MOST;
    if (!w->places) return;
    for (int i = 0; i < rows_n && cinema->at_once; i++) if (!rows[i].state) most = 3; /* the other rows come before what's out of sight */
    for (int k = 0; k < w->n && k < most; k++) {
        Item *it = &w->items[k];
        int i = asked_place(it->id);
        if (i < 0 || P.place[i].state == 1 || (P.place[i].state == 2 && (k || !P.fresh))) continue;
        size_t len;
        char *was = it->placed ? NULL : disk_get(cinema->about_address(it->id), &len, 7);
        if (was) kp_place(was, it);
        free(was);
        if (P.place[i].state == 3 && k) {
            P.place[i].state = 2;
            continue;
        }
        P.place[i].state = 1;
        ask[n++] = it->id;
    }
    if (w->n) P.fresh = 0;
    if (!n) return;
    net_hold(1); /* the last asked goes first */
    while (n--) cinema->ask_about(ask[n], TAG_LEFT, ask[n], P.gen);
    net_hold(0);
}

int rows_placed(int row, int k)
{
    const Item *it = &rows[row].items[k];
    if (!rows[row].places) return 1;
    if (k >= PLACES_MOST) return -1;
    if (it->placed) return it->placed;
    int i = asked_place(it->id);
    return i < 0 || P.place[i].state == 2; /* (the cinema didn't tell) */
}

int rows_details(int row, int k)
{
    Item *it = &rows[row].items[k];
    if (P.asked == it->id) return 0;
    size_t len;
    char *was = disk_get(cinema->about_address(it->id), &len, 7);
    if (was) kp_details(was, it), it->detailed = 1;
    else P.asked = it->id, cinema->ask_about(it->id, TAG_DETAILS, rows[row].times * 100000 + row * 1000 + k, P.gen);
    free(was);
    return was != NULL;
}

void rows_choose(int row, int k)
{
    const Row *r = &rows[row];
    const Item *it = &r->items[k];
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

int rows_can_remove(int row, int k)
{
    const Row *r = &rows[row];
    return r->list.what == KP_FOLDERS ? r->items[k].id != -1 : r->list.what == KP_HISTORY && cinema->tell_forget;
}

void rows_remove(int row, int k)
{
    int id = rows[row].items[k].id;
    if (rows[row].list.what == KP_FOLDERS) cinema->tell_no_folder(-1 - id, TAG_CHANGED, 0, P.gen);
    else cinema->tell_forget(id, TAG_CHANGED, 0, P.gen);
}

void rows_new_folder(const char *name) { cinema->tell_new_folder(name, TAG_NEW_FOLDER, 0, P.gen); }
