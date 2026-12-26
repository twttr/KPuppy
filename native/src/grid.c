/* See grid.h. */
#include "grid.h"
#include "log.h"
#include "player.h"
#include "settings.h"
#include "title.h"
#include "ui.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { TAG_PAGE = TAG_GRID, TAG_GRID_POSTER, TAG_GENRES, TAG_COUNTRIES, TAG_CHANGE };
enum { ACROSS = 7, PER_PAGE = 48, ROW_H = CARD_H + 44, CARDS_Y = 190, INFO_Y = 146 };
enum { GENRE, COUNTRY, YEAR, RATING, QUALITY, STATUS, SORT, FILTERS };
enum { CATALOGUE = 1, SEARCH, LIST, CHANNELS, NAMING }; /* open */
enum { BAR, KEYS, CARDS }; /* where the focus is */
enum { KEYS_Y = 226, KEY_W = 84, KEY_H = 60, KEYS_GAP = 56, KEYS_TALL = 330 }; /* KEYS_TALL: how much lower the posters begin under the keyboard */
enum { LOGO = 150, LIST_W = 440, LIST_Y = 124, LIST_ROW = 58, LIST_SEEN = 13 };

static const struct { const char *name, *id; } sorts[] = {
    { "Сначала новые", "created-" }, { "Популярные", "views-" }, { "Любимое у зрителей", "rating-" }, { "По оценке Кинопоиска", "kinopoisk_rating-" },
    { "По оценке IMDb", "imdb_rating-" }, { "По году", "year-" },
};
static const struct { const char *name, *condition; } ratings[] = {
    { "Любая", NULL }, { "Кинопоиск от 6", "kinopoisk_rating%3E%3D6" }, { "Кинопоиск от 7", "kinopoisk_rating%3E%3D7" }, { "Кинопоиск от 8", "kinopoisk_rating%3E%3D8" },
    { "IMDb от 6", "imdb_rating%3E%3D6" }, { "IMDb от 7", "imdb_rating%3E%3D7" }, { "IMDb от 8", "imdb_rating%3E%3D8" },
};
enum { RATINGS = sizeof ratings / sizeof *ratings };
enum { SORTS = sizeof sorts / sizeof *sorts, SINGLE_YEARS = 10, YEARS = 1 + SINGLE_YEARS + 6 };

/* KinoPub's search looks in titles alone, unless it's told where: once those end, people follow. */
static const char *const fields[] = { "", "&field=director", "&field=cast" };

static struct {
    int open, gen;             /* what it is, 0: closed; gen: an answer to what was asked before the last change is dropped */
    char type[16], name[160], path[120]; /* path: a list's */
    Item *items;
    Card *cards;
    int n, page, more, asked, failed; /* page: the last one there; more: there's a next */
    int area, focus;
    int pill, list, option, first;    /* the filter in focus; whether its list is open */
    int pick[FILTERS];                /* the genre's and the country's are their ids */
    Option *opt[2];                   /* genres, countries */
    int opts[2];
    float pill_x[FILTERS + 1], list_in;
    char q[160];
    int field;                        /* of fields[], where q is looked for now */
    int looked_for;                   /* q's answer is here or on its way */
    Uint32 typed;
    int changing;                     /* an answer to a change of the bookmarks is awaited */
    int key_row, key_i, tv, found;    /* tv: the TV's own keyboard was asked for; found: to go on to what's found */
    float y, yv, down, downv;         /* the scroll in rows; from the keyboard to the posters */
} P;

const char *grid_genres(const char *type)
{
    return !strcmp(type, "concert") ? "music" : !strncmp(type, "docu", 4) ? "docu" : !strcmp(type, "tvshow") ? "tvshow" : "movie";
}

int grid_is_open(void) { return P.open; }
int grid_is_part(void) { return P.open == SEARCH || P.open == CHANNELS; }
int grid_asked(const Result *r) { return (r->tag == TAG_PAGE || r->tag == TAG_CHANGE) && P.open && r->b == P.gen; }

/* ---- what's asked for ---- */

static void drop_items(void)
{
    for (int i = 0; i < P.n; i++) {
        if (P.cards[i].asked && !P.cards[i].poster) job_drop(TAG_GRID_POSTER, i, P.gen);
        kp_item_free(&P.items[i]);
        r_tex_free(&P.cards[i].poster);
    }
    free(P.items);
    free(P.cards);
    P.items = NULL;
    P.cards = NULL;
    P.n = P.page = P.more = P.asked = P.failed = P.focus = P.changing = P.field = 0;
    P.y = P.yv = 0;
    P.gen++;
}

int this_year(void)
{
    time_t t = time(NULL);
    struct tm tm;
    return localtime_r(&t, &tm) ? tm.tm_year + 1900 : 2026;
}

/* The k-th choice of years, as shown and as KinoPub takes it. */
static void years(int k, char *shown, char *sent, size_t cap)
{
    int now = this_year(), decade = 2010 - 10 * (k - 1 - SINGLE_YEARS);
    *sent = 0;
    if (!k) snprintf(shown, cap, T("Любой год"));
    else if (k <= SINGLE_YEARS) snprintf(shown, cap, "%d", now - k + 1), snprintf(sent, cap, "%d", now - k + 1);
    else if (k < YEARS - 1) snprintf(shown, cap, "%d–%d", decade, decade + 9), snprintf(sent, cap, "%d-%d", decade, decade + 9);
    else snprintf(shown, cap, T("До %d"), decade + 10), snprintf(sent, cap, "1900-%d", decade + 9);
}

static void ask(void)
{
    char path[900], shown[40], year[40];
    int n;
    if (P.open == LIST || P.open == CHANNELS) {
        snprintf(path, sizeof path, "%s%cperpage=%d&page=%d", P.path, strchr(P.path, '?') ? '&' : '?', PER_PAGE, P.page + 1);
        if (P.open == CHANNELS) strcpy(path, P.path);
    } else if (P.open == SEARCH) {
        n = snprintf(path, sizeof path, "/v1/items/search?perpage=%d&page=%d%s&q=", PER_PAGE, P.page + 1, fields[P.field]);
        for (const unsigned char *c = (const unsigned char *)P.q; *c && n + 4 < (int)sizeof path; c++) n += snprintf(path + n, sizeof path - (size_t)n, "%%%02X", *c);
    } else {
        n = snprintf(path, sizeof path, "/v1/items?type=%s&sort=%s&perpage=%d&page=%d", P.type, sorts[P.pick[SORT]].id, PER_PAGE, P.page + 1);
        if (P.pick[GENRE]) n += snprintf(path + n, sizeof path - (size_t)n, "&genre=%d", P.pick[GENRE]);
        if (P.pick[COUNTRY]) n += snprintf(path + n, sizeof path - (size_t)n, "&country=%d", P.pick[COUNTRY]);
        years(P.pick[YEAR], shown, year, sizeof year);
        if (*year) n += snprintf(path + n, sizeof path - (size_t)n, "&year=%s", year);
        if (P.pick[RATING]) n += snprintf(path + n, sizeof path - (size_t)n, "&conditions%%5B0%%5D=%s", ratings[P.pick[RATING]].condition);
        if (P.pick[QUALITY]) n += snprintf(path + n, sizeof path - (size_t)n, "&quality=4");
        if (P.pick[STATUS]) snprintf(path + n, sizeof path - (size_t)n, "&finished=1"); /* (KinoPub ignores 0) */
        say("asked: %s", path);
    }
    P.asked = 1;
    P.failed = 0;
    job_api(path, NULL, TAG_PAGE, P.page + 1, P.gen);
}

/* Posters of the rows near the focus are kept, the others let go. What still waits is asked for anew, the nearest first. */
static void keep_posters(void)
{
    int here = P.focus / ACROSS;
    for (int i = 0; i < P.n; i++) {
        Card *c = &P.cards[i];
        int off = i / ACROSS - here, near = off >= -2 && off <= 4;
        if (c->asked && !c->poster && job_drop(TAG_GRID_POSTER, i, P.gen)) c->asked = 0;
        if (near && !c->asked && !c->failed && P.items[i].poster[0]) {
            c->asked = 1;
            job_image(P.items[i].poster, TAG_GRID_POSTER, i, P.gen, P.open == CHANNELS ? LOGO : CARD_W * 11 / 10, P.open == CHANNELS ? LOGO : CARD_H * 11 / 10, 2 + abs(off) * 20 + abs(i - P.focus) % 20);
        } else if (!near && c->poster) {
            r_tex_free(&c->poster);
            c->asked = 0;
            c->in = 0;
        }
    }
}

static void open_as(int what)
{
    grid_close();
    P.open = what;
    P.list = P.pill = 0;
    P.list_in = 0;
}

void grid_open(const char *type, const char *name, int genre)
{
    open_as(CATALOGUE);
    snprintf(P.type, sizeof P.type, "%s", type);
    snprintf(P.name, sizeof P.name, "%s", name);
    memset(P.pick, 0, sizeof P.pick);
    P.pick[GENRE] = genre;
    P.area = CARDS;
    P.down = 1;
    say("catalogue: %s, genre %d", type, genre);
    if (!P.opts[1]) job_api("/v1/countries", NULL, TAG_COUNTRIES, 0, 0);
    free(P.opt[0]);
    P.opt[0] = NULL;
    P.opts[0] = 0;
    job_api("/v1/genres", NULL, TAG_GENRES, 0, 0);
    ask();
}

static void open_list(int what, const char *path, const char *name)
{
    open_as(what);
    snprintf(P.path, sizeof P.path, "%s", path);
    snprintf(P.name, sizeof P.name, "%s", name);
    P.area = CARDS;
    P.down = 1;
    ask();
}

void grid_list(const char *path, const char *name) { open_list(LIST, path, name); }
void grid_channels(void) { open_list(CHANNELS, "/v1/tv", ""); }

void grid_search(void)
{
    open_as(SEARCH);
    P.area = KEYS;
    P.down = 0;
    P.looked_for = 0;
    P.typed = P.q[0] ? SDL_GetTicks() - 1000 : 0;
}

void grid_name(void)
{
    open_as(NAMING);
    P.area = KEYS;
    P.key_row = P.key_i = 0;
    P.down = 0;
    P.q[0] = 0;
}

void grid_close(void)
{
    if (P.open == NAMING) P.q[0] = 0; /* (or the search would begin with it) */
    if (P.tv) SDL_StopTextInput();
    P.tv = 0;
    drop_items();
    P.open = 0;
}

/* ---- changes of the bookmarks ---- */

static int folder_shown(void)
{
    int id = 0;
    return P.open == LIST && sscanf(P.path, "/v1/bookmarks/%d", &id) == 1 ? id : 0;
}

void grid_red(void)
{
    char body[80];
    if (!folder_shown() || !P.n || P.changing) return;
    P.changing = 1;
    snprintf(body, sizeof body, "{\"item\":%d,\"folder\":%d}", P.items[P.focus].id, folder_shown());
    job_api("/v1/bookmarks/remove-item", body, TAG_CHANGE, 0, P.gen);
}

static void create_folder(void)
{
    char body[240];
    int n = snprintf(body, sizeof body, "{\"title\":\""), letters = 0;
    if (P.changing) return;
    for (const char *c = P.q; *c; c++) {
        letters += *c != ' ';
        if (*c == '"' || *c == '\\') body[n++] = '\\';
        if ((unsigned char)*c >= ' ') body[n++] = *c;
    }
    strcpy(body + n, "\"}");
    if (!letters) {
        message(T("Сначала набери название папки"), 3000);
        return;
    }
    P.changing = 1;
    job_api("/v1/bookmarks/create", body, TAG_CHANGE, 0, P.gen);
}

static void take_change(const Result *r)
{
    P.changing = 0;
    if (r->status != 200) {
        message(P.open == NAMING ? T("Не получилось создать папку") : T("Не получилось изменить закладки"), 4000);
    } else if (P.open == NAMING) {
        rows_stale();
        grid_close();
    } else {
        int focus = P.focus;
        drop_items();
        rows_stale(); /* how many titles the folder has */
        P.focus = focus;
        P.y = (float)(focus / ACROSS);
        ask();
    }
}

/* The channels watched last go first, the others stay in KinoPub's order. */
static void recent_first(Item *items, int n)
{
    for (int k = (int)(sizeof settings.channel / sizeof *settings.channel) - 1; k >= 0; k--)
        for (int i = 0; i < n; i++) {
            if (!settings.channel[k] || items[i].id != -settings.channel[k]) continue;
            Item it = items[i];
            memmove(items + 1, items, (size_t)i * sizeof *items);
            items[0] = it;
            break;
        }
}

static void take_page(Result *r)
{
    int n = 0;
    P.asked = 0;
    Item *items = P.open == CHANNELS ? kp_channels(r->body, &n) : kp_items(r->body, &n);
    if (P.open == CHANNELS) recent_first(items, n);
    if (r->status != 200) P.failed = 1;
    if (n) {
        Item *more = realloc(P.items, (size_t)(P.n + n) * sizeof *more);
        if (more) P.items = more;
        Card *cards = more ? realloc(P.cards, (size_t)(P.n + n) * sizeof *cards) : NULL;
        if (cards) {
            P.cards = cards;
            for (int i = 0; i < n; i++) {
                int there = 0;
                for (int k = 0; k < P.n && P.field; k++) there |= P.items[k].id == items[i].id;
                if (there) kp_item_free(&items[i]);
                else P.cards[P.n] = (Card){ 0 }, P.items[P.n++] = items[i];
            }
        } else for (int i = 0; i < n; i++) kp_item_free(&items[i]);
    }
    free(items);
    P.page = r->a;
    if (P.focus >= P.n) P.focus = P.n ? P.n - 1 : 0; /* the last one was taken out */
    P.more = kp_more(r->body);
    if (P.failed) P.page--, P.more = P.n > 0;
    else if (P.open == SEARCH && !P.more && P.field < 2) {
        P.field++;
        P.page = 0;
        P.more = 1;
        if (P.n < 3 * ACROSS) ask(); /* else on the way down */
    }
    if (P.found && P.n) P.area = CARDS;
    if (P.n || !P.asked) P.found = 0;
    keep_posters();
}

void grid_take(Result *r)
{
    if (r->tag == TAG_GENRES || r->tag == TAG_COUNTRIES) {
        int k = r->tag == TAG_COUNTRIES;
        if (r->status != 200) return;
        free(P.opt[k]);
        P.opt[k] = kp_options(r->body, k ? NULL : grid_genres(P.type), &P.opts[k]);
        return;
    }
    if (!P.open || r->b != P.gen) return;
    if (r->tag == TAG_CHANGE) {
        take_change(r);
    } else if (r->tag == TAG_PAGE) {
        take_page(r);
    } else if (r->a < P.n) {
        Card *c = &P.cards[r->a];
        if (r->rgba && !c->poster && c->asked) c->poster = r_tex(r->rgba, r->w, r->h);
        else if (!r->rgba) c->failed = 1;
        keep_posters();
    }
}

int grid_tick(Uint32 now)
{
    if (P.open != SEARCH || !P.typed || now - P.typed < 500) return 0;
    P.typed = 0;
    drop_items();
    int letters = 0;
    for (const char *c = P.q; *c; c++) letters += *c != ' ' && (*c & 0xc0) != 0x80;
    P.looked_for = letters >= 2;
    if (P.looked_for) ask();
    return 1;
}

/* ---- filters ---- */

/* Only what has episodes can be finished. */
static int has_filter(int f) { return f != STATUS || !strcmp(P.type, "serial") || !strcmp(P.type, "docuserial") || !strcmp(P.type, "tvshow"); }
static int options(int f) { return f == SORT ? SORTS : f == YEAR ? YEARS : f == RATING ? RATINGS : f == QUALITY || f == STATUS ? 2 : 1 + P.opts[f]; }

static const char *option_name(int f, int k)
{
    static char shown[40], sent[40];
    if (f == SORT) return T(sorts[k].name);
    if (f == RATING) return T(ratings[k].name);
    if (f == QUALITY) return k ? "4K" : T("Любое");
    if (f == STATUS) return k ? T("Завершённые") : T("Любой");
    if (f == YEAR) {
        years(k, shown, sent, sizeof shown);
        return shown;
    }
    return k ? P.opt[f][k - 1].title : f == GENRE ? T("Все жанры") : T("Все страны");
}

/* On the bar: what's chosen, or what the filter is of. */
static const char *pill_name(int f, int k)
{
    return k || f < RATING || f == SORT ? option_name(f, k) : f == RATING ? T("Оценка") : f == QUALITY ? T("Качество") : T("Статус");
}

/* Where the open list begins: under its filter, within the screen. */
static float list_x(void) { return fminf(P.pill_x[P.pill], W - 48 - LIST_W); }

static int option_now(int f)
{
    if (f >= YEAR) return P.pick[f];
    for (int i = 0; i < P.opts[f]; i++) if (P.opt[f][i].id == P.pick[f]) return i + 1;
    return 0;
}

static void choose(void)
{
    P.list = 0;
    if (P.option == option_now(P.pill)) return;
    P.pick[P.pill] = P.pill >= YEAR ? P.option : P.option ? P.opt[P.pill][P.option - 1].id : 0;
    drop_items();
    ask();
}

/* ---- the keyboard: both alphabets in three rows, so no switching, and a row of digits ---- */

enum { KEY_ROWS = 4, READY = 12 }; /* READY: in the last row, in place of the search's "clear" */
static int keys_in(int row) { return row < 3 ? 20 : 14; }

/* Its place, and what it types; NULL: it isn't a letter. */
static const char *key_at(int row, int i, float *x, float *w)
{
    static const char *const cyrillic[] = { "А", "Б", "В", "Г", "Д", "Е", "Ё", "Ж", "З", "И", "Й", "К", "Л", "М", "Н", "О", "П", "Р", "С", "Т", "У", "Ф", "Х",
                                            "Ц", "Ч", "Ш", "Щ", "Ъ", "Ы", "Ь", "Э", "Ю", "Я" };
    static const char *const others[] = { "Пробел", "Стереть", "Очистить", "Клавиатура ТВ" };
    static const int from[] = { 11, 13, 15, 17, 20 };
    static char one[2];
    int col = i, span = 1;
    const char *s = one;
    if (row < 3 && i < 11) s = cyrillic[row * 11 + i];
    else if (row < 3) one[0] = row * 9 + i - 11 < 26 ? (char)('A' + row * 9 + i - 11) : '-';
    else if (i < 10) one[0] = (char)('0' + i);
    else s = P.open == NAMING && i == READY ? T("Готово") : T(others[i - 10]), col = from[i - 10], span = from[i - 9] - col;
    *x = LEFT + (float)col * KEY_W + (col >= 11 ? KEYS_GAP : 0);
    *w = (float)span * KEY_W;
    return s;
}

/* The TV's own keyboard is shown by SDL's text input, and answers with SDL_TEXTINPUT. */
static void tv_keyboard(int on)
{
    if (P.tv == on) return;
    P.tv = on;
    say("the TV's keyboard: %s", on ? "asked for" : "let go");
    if (on) SDL_StartTextInput();
    else SDL_StopTextInput();
}

int grid_typing(void) { return P.tv; }

void grid_type(const char *s)
{
    size_t n = strlen(P.q);
    if (!s) {
        while (n && (P.q[--n] & 0xc0) == 0x80) continue;
        P.q[n] = 0;
    } else if (!*s) P.q[0] = 0;
    else if (n + strlen(s) < 90) strcat(P.q, s);
    P.typed = SDL_GetTicks() | 1;
}

/* A letter of the keyboard's, small: a name isn't shouted. */
static const char *small(const char *s)
{
    static char t[3];
    snprintf(t, sizeof t, "%s", s);
    unsigned char *c = (unsigned char *)t;
    if (*c >= 'A' && *c <= 'Z') *c += 32;
    else if (*c == 0xd0 && c[1] == 0x81) c[0] = 0xd1, c[1] = 0x91; /* Ё */
    else if (*c == 0xd0 && c[1] < 0xa0) c[1] += 0x20;
    else if (*c == 0xd0) c[0] = 0xd1, c[1] -= 0x20;
    return t;
}

static void type_key(void)
{
    float x, w;
    const char *s = key_at(P.key_row, P.key_i, &x, &w);
    if (P.key_row == 3 && P.key_i == 13) {
        tv_keyboard(1);
        return;
    }
    if (P.open == NAMING && P.key_row == 3 && P.key_i == READY) {
        create_folder();
        return;
    }
    if (P.open == NAMING && P.key_row < 3 && P.q[0]) s = small(s);
    if (P.key_row == 3 && P.key_i == 12) P.q[0] = 0;
    grid_type(P.key_row < 3 || P.key_i < 10 ? s : P.key_i == 10 ? " " : P.key_i == 11 ? NULL : "");
}

static void key_row(int to)
{
    float x, w, from, wide;
    key_at(P.key_row, P.key_i, &from, &wide);
    P.key_row = to;
    for (P.key_i = 0; P.key_i < keys_in(to) - 1; P.key_i++) {
        key_at(to, P.key_i, &x, &w);
        if (from + wide / 2 < x + w) break;
    }
}

/* ---- keys ---- */

static void to_cards(void)
{
    if (P.n) P.area = CARDS;
}

const Item *grid_item(void) { return P.open && P.open != CHANNELS && P.area == CARDS && !P.list && !P.tv && P.focus < P.n ? &P.items[P.focus] : NULL; }

void grid_channel_stays(void) { if (P.open == CHANNELS && P.focus < P.n) settings_channel(-P.items[P.focus].id); }

void grid_next_channel(int way)
{
    if (P.open != CHANNELS || !P.n) return;
    P.focus = (P.focus + way + P.n) % P.n;
    play_channel(P.items[P.focus].title, P.items[P.focus].plot);
}

static int card_key(SDL_Keycode k)
{
    int to = P.focus, row = P.focus / ACROSS, col = P.focus % ACROSS;
    if (k == SDLK_RETURN) {
        if (P.n && P.open == CHANNELS) play_channel(P.items[P.focus].title, P.items[P.focus].plot);
        else if (P.n) title_open(&P.items[P.focus]);
        else if (P.failed) ask();
        return 1;
    }
    if (k == SDLK_UP && !row) {
        if (P.open == CHANNELS) return 0;
        if (P.open != LIST) P.area = P.open == SEARCH ? KEYS : BAR;
        return 1;
    }
    if (k == SDLK_LEFT && col) to--;
    if (k == SDLK_RIGHT && col < ACROSS - 1) to++;
    if (k == SDLK_UP) to -= ACROSS;
    if (k == SDLK_DOWN && row < (P.n - 1) / ACROSS) to = to + ACROSS < P.n ? to + ACROSS : P.n - 1;
    if (to >= P.n || to == P.focus) return 1;
    P.focus = to;
    if (P.more && !P.asked && P.n - to < 4 * ACROSS) ask();
    keep_posters();
    return 1;
}

int grid_key(SDL_Keycode k)
{
    if (P.tv) { /* a key that reaches the app while it's up closes it; OK goes on to what was found */
        tv_keyboard(0);
        P.found = k == SDLK_RETURN && P.open == SEARCH;
        if (P.open == NAMING) P.key_row = 3, P.key_i = READY;
        if (P.found && !P.typed) to_cards();
        return 1;
    }
    P.found = 0;
    if (P.list) {
        if (k == SDLK_RETURN) choose();
        else if (k == SDLK_ESCAPE || k == SDLK_LEFT) P.list = 0;
        else strip_move(options(P.pill), &P.option, &P.first, LIST_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
        return 1;
    }
    if (k == SDLK_ESCAPE) {
        if (P.open != SEARCH || P.area == KEYS) return 0;
        P.area = KEYS;
        P.focus = 0;
        keep_posters();
        return 1;
    }
    if (P.area == CARDS) {
        return card_key(k);
    } else if (P.area == BAR) {
        if (k == SDLK_LEFT && P.pill) P.pill -= has_filter(P.pill - 1) ? 1 : 2;
        if (k == SDLK_RIGHT && P.pill < FILTERS - 1) P.pill += has_filter(P.pill + 1) ? 1 : 2;
        if (k == SDLK_DOWN) P.area = CARDS;
        if (k == SDLK_RETURN) {
            P.list = 1;
            P.option = option_now(P.pill);
            P.first = P.option > LIST_SEEN / 2 ? P.option - LIST_SEEN / 2 : 0;
            int most = options(P.pill) - LIST_SEEN;
            if (P.first > most) P.first = most > 0 ? most : 0;
        }
    } else {
        if (k == SDLK_RETURN) type_key();
        if (k == SDLK_LEFT) P.key_i = P.key_i ? P.key_i - 1 : keys_in(P.key_row) - 1;
        if (k == SDLK_RIGHT) P.key_i = (P.key_i + 1) % keys_in(P.key_row);
        if (k == SDLK_UP && !P.key_row) return P.open == NAMING;
        if (k == SDLK_UP) key_row(P.key_row - 1);
        else if (k == SDLK_DOWN && P.key_row < KEY_ROWS - 1) key_row(P.key_row + 1);
        else if (k == SDLK_DOWN) to_cards();
    }
    return 1;
}

int grid_point(int x, int y)
{
    if (P.list) {
        int k = P.first + (y - LIST_Y - 14) / LIST_ROW;
        if (x < list_x() || x > list_x() + LIST_W || y < LIST_Y + 14 || k >= options(P.pill) || k >= P.first + LIST_SEEN) return 0;
        P.option = k;
        return 1;
    }
    if (P.open == CATALOGUE && y >= 40 && y < 120) {
        for (int i = 0; i < FILTERS; i++) {
            if (x < P.pill_x[i] || x >= P.pill_x[i + 1]) continue;
            P.area = BAR;
            P.pill = i;
            return 1;
        }
        return 0;
    }
    int top = CARDS_Y + (P.area == KEYS ? KEYS_TALL : 0);
    if (P.area == KEYS && y >= KEYS_Y && y < KEYS_Y + KEY_ROWS * KEY_H) {
        int row = (y - KEYS_Y) / KEY_H;
        for (int i = 0; i < keys_in(row); i++) {
            float kx, w;
            key_at(row, i, &kx, &w);
            if (x < kx || x >= kx + w) continue;
            P.key_row = row;
            P.key_i = i;
            return 1;
        }
        return 0;
    }
    if (y < top || x < LEFT) return 0;
    int row = (y - top) / ROW_H, col = (x - LEFT) / PITCH, k = (P.focus / ACROSS + row) * ACROSS + col;
    if (col >= ACROSS || (x - LEFT) % PITCH > CARD_W || (y - top) % ROW_H > CARD_H || k >= P.n) return 0;
    /* only the row at the top takes the focus at once: another would come up under the pointer */
    if (row) return 0;
    P.area = CARDS;
    P.focus = k;
    return 1;
}

/* ---- drawing ---- */

void grid_update(float dt)
{
    spring(&P.y, &P.yv, (float)(P.focus / ACROSS), 0.45f, 1, dt);
    spring(&P.down, &P.downv, P.area != KEYS, 0.45f, 1, dt);
    fade(&P.list_in, (float)P.list, 0.12f, dt);
    for (int i = 0; i < P.n; i++) {
        Card *c = &P.cards[i];
        int on = i == P.focus && P.area == CARDS;
        if (!c->poster && !on && c->s == 0) continue;
        spring(&c->s, &c->sv, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
        if (c->poster) fade(&c->in, 1, 0.25f, dt);
    }
}

static void draw_bar(int focused)
{
    float x = LEFT, all = 0;
    const int px = 28;
    char s[FILTERS][120];
    int n = 0;
    for (int i = 0; i < FILTERS; i++) {
        if (!has_filter(i)) continue;
        snprintf(s[i], sizeof s[i], "%s", pill_name(i, option_now(i)));
        all += (float)text_w(U.semi, px, s[i]);
        n++;
    }
    /* up to the clock at most: what's around the words gives way */
    float pad = fminf(56, (W - 240 - LEFT - all) / (float)n);
    for (int i = 0; i < FILTERS; i++) {
        P.pill_x[i] = x;
        if (has_filter(i)) x += (float)text_w(U.semi, px, s[i]) + pad;
    }
    P.pill_x[FILTERS] = x;
    glass(LEFT, 52, x - LEFT, 57, 28.5f, 1, 1);
    for (int i = 0; i < FILTERS; i++) {
        if (!has_filter(i)) continue;
        float w = P.pill_x[i + 1] - P.pill_x[i];
        int on = focused && P.area == BAR && i == P.pill, set = option_now(i) != 0;
        if (on) r_shape(P.pill_x[i], 52, w, 57, 28.5f, 255, 255, 255, 245, 0, 1, 1);
        else if (set) r_shape(P.pill_x[i] + 4, 56, w - 8, 49, 24.5f, 255, 255, 255, 46, 0, 1, 1);
        put_grey(U.semi, px, s[i], P.pill_x[i] + w / 2, 80, 0, 1, on || set ? 1 : 0.7f, on ? 20 : 255);
    }
    if (text_w(U.bold, 32, P.name) < W - 240 - x) put(U.bold, 32, P.name, W - 48 - 130 - 32, 80, 0, 2, 0.9f);
}

static void draw_list(void)
{
    float a = P.list_in, x = list_x();
    int n = options(P.pill), shown = n < LIST_SEEN ? n : LIST_SEEN;
    if (a <= 0) return;
    r_shape(x, LIST_Y, LIST_W, (float)shown * LIST_ROW + 28, 30, 30, 30, 36, (Uint8)(250 * a), 0, 1, 1);
    for (int k = P.first; k < n && k < P.first + shown; k++) {
        float y = LIST_Y + 14 + (float)(k - P.first) * LIST_ROW, mid = y + LIST_ROW / 2.0f;
        int on = k == P.option;
        if (on) r_shape(x + 12, y + 2, LIST_W - 24, LIST_ROW - 4, 20, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
        if (k == option_now(P.pill)) put_grey(U.bold, 26, "✓", x + 40, mid, 0, 1, a, on ? 20 : 255);
        put_grey(U.semi, 27, option_name(P.pill, k), x + 66, mid, LIST_W - 96, 0, a, on ? 20 : 255);
    }
}

static void draw_keyboard(int focused, float a, float up)
{
    float x, w;
    int n = put(U.bold, 44, P.q[0] ? P.q : P.open == NAMING ? T("Название папки") : T("Название фильма или сериала"), LEFT, 172 - up, 1700, 0, a * (P.q[0] ? 1 : 0.4f));
    if (P.q[0]) r_shape(LEFT + (float)n + 6, 150 - up, 3, 44, 1.5f, 255, 255, 255, (Uint8)(200 * a), 0, 1, 1);
    r_shape(LEFT - 16, KEYS_Y - 14 - up, 11 * KEY_W + 32, KEY_ROWS * KEY_H + 28, 32, 255, 255, 255, (Uint8)(20 * a), 0, 1, 1);
    r_shape(LEFT + 11 * KEY_W + KEYS_GAP - 16, KEYS_Y - 14 - up, 9 * KEY_W + 32, KEY_ROWS * KEY_H + 28, 32, 255, 255, 255, (Uint8)(20 * a), 0, 1, 1);
    for (int r = 0; r < KEY_ROWS; r++) {
        for (int i = 0; i < keys_in(r); i++) {
            const char *s = key_at(r, i, &x, &w);
            float y = KEYS_Y + (float)r * KEY_H - up;
            int on = focused && P.area == KEYS && r == P.key_row && i == P.key_i;
            if (on) r_shape(x + 3, y + 2, w - 6, KEY_H - 4, 18, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
            put_grey(U.semi, w > KEY_W ? 27 : 32, s, x + w / 2, y + KEY_H / 2.0f, 0, 1, a, on ? 20 : 255);
        }
    }
}

/* The title in focus, as many posters don't say it in Russian. */
static void draw_info(float y)
{
    const Item *it = &P.items[P.focus];
    char s[400];
    int n = 0;
    float x = LEFT + (float)put(U.bold, 32, it->title, LEFT, y, 1000, 0, 1) + 24;
    s[0] = 0;
    if (it->year) n += snprintf(s + n, sizeof s - (size_t)n, "%d", it->year);
    if (it->genres[0]) n += snprintf(s + n, sizeof s - (size_t)n, "%s%s", n ? "  ·  " : "", it->genres);
    if (it->kinopoisk > 0) n += snprintf(s + n, sizeof s - (size_t)n, T("  ·  КП %.1f"), it->kinopoisk);
    if (it->imdb > 0) snprintf(s + n, sizeof s - (size_t)n, "  ·  IMDb %.1f", it->imdb);
    put(U.medium, 28, s, x, y + 1, (int)(W - LEFT - x), 0, 0.7f);
}

/* A channel: its logo in the middle of a plate, the name under it. */
static void draw_channel(int i, float y, float a)
{
    Card *c = &P.cards[i];
    float x = LEFT + (float)(i % ACROSS) * PITCH, grow = 1 + 0.12f * c->s, w = CARD_W * grow, h = CARD_H * grow;
    x -= (w - CARD_W) / 2;
    y -= (h - CARD_H) / 2;
    if (c->s > 0.01f) r_shadow_under(x, y, w, h, 16 * grow, 44, 20, 0.55f * c->s * a);
    r_shape(x, y, w, h, 16 * grow, 48, 48, 58, (Uint8)(255 * a), 0, 1, 1);
    if (c->poster) {
        float fit = LOGO * grow / fmaxf((float)c->poster->w, (float)c->poster->h), lw = c->poster->w * fit, lh = c->poster->h * fit;
        r_image(c->poster, x + (w - lw) / 2, y + 30 * grow + (LOGO * grow - lh) / 2, lw, lh, 255, 255, 255, (Uint8)(255 * a * c->in), 0);
    }
    put_lines(U.semi, 23, P.items[i].title, x + 16, y + 218 * grow, CARD_W - 28, 3, 30, a, 0);
    if (c->s > 0.01f) {
        r_sheen(x, y, w, h, 16 * grow, -0.6f, -0.8f, c->s * a);
        r_rim(x, y, w, h, 16 * grow, 2, (Uint8)(190 * c->s * a), -0.6f, -0.8f);
    }
}

void grid_draw(int focused)
{
    float lower = (1 - P.down) * KEYS_TALL;
    for (int pass = 0; pass < 2; pass++) { /* the focused card over its neighbours */
        for (int i = pass ? P.focus : 0; i < (pass ? P.focus + 1 : P.n) && i < P.n; i++) {
            float d = (float)(i / ACROSS) - P.y, y = CARDS_Y + lower + d * ROW_H, a = d < 0 ? 1 + d * 2.2f : 1;
            Card *c = &P.cards[i];
            if (a <= 0 || y > H || (!pass && i == P.focus)) continue;
            if (P.open == CHANNELS) {
                draw_channel(i, y, a);
                continue;
            }
            draw_picture(c->poster, c->failed || !P.items[i].poster[0] ? P.items[i].title : NULL, LEFT + (float)(i % ACROSS) * PITCH, y, CARD_W, CARD_H, 0.12f, c->s, c->in, a);
        }
    }
    part("posters");
    if (P.open == CATALOGUE) draw_bar(focused);
    else if (P.open == LIST) put(U.bold, 38, P.name, LEFT, 80, folder_shown() ? 900 : 1500, 0, 1);
    else if (P.down < 0.99f) draw_keyboard(focused, 1 - P.down, P.down * 200);
    if (P.open == NAMING) put(U.bold, 38, T("Новая папка закладок"), LEFT, 80, 1500, 0, 1);
    if (folder_shown() && P.n) put(U.medium, 26, T("Красная кнопка уберёт название из папки"), W - 240, 80, 0, 2, 0.6f);
    part("over the posters");
    float middle = (CARDS_Y + lower + H) / 2;
    if (P.n) {
        if (P.area != KEYS) draw_info(INFO_Y + lower);
    } else if (P.asked || P.changing) {
        draw_spinner(W / 2.0f, middle, 34, 1);
    } else if (P.failed) {
        put(U.medium, 32, P.open != SEARCH ? T("Кинопаб не ответил. Нажми OK, чтобы попробовать ещё раз.") : T("Кинопаб не ответил. Измени запрос, чтобы попробовать ещё раз."), W / 2.0f, middle, 0, 1, 0.8f);
    } else if (P.open == NAMING) {
        put(U.medium, 32, T("Набери название и нажми «Готово»"), W / 2.0f, middle, 0, 1, 0.5f);
    } else if (P.open != SEARCH || P.looked_for) {
        put(U.medium, 32, P.open == LIST ? T("Здесь пока пусто") : T("Ничего не нашлось"), W / 2.0f, middle, 0, 1, 0.7f);
    } else {
        put(U.medium, 32, T("Начни вводить название, хватит двух букв"), W / 2.0f, middle, 0, 1, 0.5f);
    }
    if (P.open == CATALOGUE) draw_list();
}
