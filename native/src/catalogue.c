/* See catalogue.h. */
#include "catalogue.h"
#include "log.h"
#include "player.h"
#include "settings.h"
#include "title.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PER_PAGE = 48 };

static const struct { const char *name; int what; } sorts[] = {
    { "Сначала новые", KP_NEW }, { "Популярные", KP_VIEWED }, { "Любимое у зрителей", KP_LIKED }, { "По оценке Кинопоиска", KP_BY_KINOPOISK },
    { "По оценке IMDb", KP_BY_IMDB }, { "По году", KP_BY_YEAR },
};
static const struct { const char *name; int kinopoisk, imdb; } ratings[] = {
    { "Любая", 0, 0 }, { "Кинопоиск от 6", 6, 0 }, { "Кинопоиск от 7", 7, 0 }, { "Кинопоиск от 8", 8, 0 }, { "IMDb от 6", 0, 6 }, { "IMDb от 7", 0, 7 }, { "IMDb от 8", 0, 8 },
};
enum { RATINGS = sizeof ratings / sizeof *ratings };
enum { SORTS = sizeof sorts / sizeof *sorts, SINGLE_YEARS = 10, YEARS = 1 + SINGLE_YEARS + 6 };

Catalogue G;
static struct {
    int gen;                  /* an answer to what was asked before the last change is dropped */
    Option *opt[2];           /* genres, countries */
    int opts[2];
    int where;                /* q is looked for now: IN_TITLES... */
    int part;                 /* it's one of the menu's */
    const Cinema *whose;      /* then the cinema it's of, as that may be another by the time it's left */
} P;
static struct { Catalogue g; const Cinema *whose; Uint32 at; } left[2]; /* the parts as they were left, films and series */

int catalogue_asked(const Result *r) { return (r->tag == TAG_TITLES || r->tag == TAG_CHANGE) && G.open && r->b == P.gen; }

static void drop_items(void)
{
    for (int i = 0; i < G.n; i++) kp_item_free(&G.items[i]);
    free(G.items);
    G.items = NULL;
    G.n = G.page = G.more = G.asked = G.failed = G.changing = P.where = 0;
    G.times++;
    P.gen++;
}

/* The k-th choice of years, as shown; from and to: as the cinema takes it. */
static void years(int k, char *shown, size_t cap, int *from, int *to)
{
    int now = this_year(), decade = 2010 - 10 * (k - 1 - SINGLE_YEARS);
    *from = *to = 0;
    if (!k) snprintf(shown, cap, T("Любой год"));
    else if (k <= SINGLE_YEARS) snprintf(shown, cap, "%d", *from = *to = now - k + 1);
    else if (k < YEARS - 1) snprintf(shown, cap, "%d–%d", *from = decade, *to = decade + 9);
    else snprintf(shown, cap, T("До %d"), decade + 10), *from = 1900, *to = decade + 9;
}

void catalogue_more(void)
{
    if (G.open == SEARCH) {
        cinema->ask_search(G.q, P.where, PER_PAGE, G.page + 1, TAG_TITLES, G.page + 1, P.gen);
    } else {
        int page = G.open == CHANNELS ? 0 : G.page + 1;
        if (G.open == CATALOGUE) {
            char shown[40];
            List *l = &G.wanted;
            *l = (List){ sorts[G.pick[SORT]].what, l->type, PER_PAGE, .genre = G.pick[GENRE], .country = G.pick[COUNTRY], .kinopoisk = ratings[G.pick[RATING]].kinopoisk,
                         .imdb = ratings[G.pick[RATING]].imdb, .uhd = G.pick[QUALITY], .finished = G.pick[STATUS] };
            years(G.pick[YEAR], shown, sizeof shown, &l->from, &l->to);
            say("asked: %s", cinema->list_address(l, page));
        }
        cinema->ask_list(&G.wanted, page, TAG_TITLES, G.page + 1, P.gen);
    }
    G.asked = 1;
    G.failed = 0;
}

static int part_of(const char *type) { return !strcmp(type, "serial"); }

/* Its titles go where catalogue_part() finds them. */
static void leave_part(void)
{
    int k = part_of(G.wanted.type);
    for (int i = 0; i < left[k].g.n; i++) kp_item_free(&left[k].g.items[i]);
    free(left[k].g.items);
    left[k].g = G;
    left[k].whose = P.whose;
    left[k].at = SDL_GetTicks();
    G.items = NULL;
    G.n = 0;
}

void catalogue_close(void)
{
    if (G.open == CATALOGUE && P.part && G.n && !G.failed) leave_part();
    P.part = 0;
    if (G.open == NAMING) G.q[0] = 0; /* (or the search would begin with it) */
    drop_items();
    G.open = 0;
}

static void open_as(int what)
{
    catalogue_close();
    G.open = what;
    G.serial++;
}

/* The genres are the type's own. */
static void ask_options(void)
{
    static const Cinema *whose; /* the countries are */
    if (!P.opts[1] || whose != cinema) whose = cinema, P.opts[1] = 0, cinema->ask_list(&(List){ KP_COUNTRIES }, 0, TAG_COUNTRIES, 0, 0);
    free(P.opt[0]);
    P.opt[0] = NULL;
    P.opts[0] = 0;
    cinema->ask_list(&(List){ KP_GENRES }, 0, TAG_GENRES, 0, 0);
}

void catalogue_open(const char *type, const char *name, int genre)
{
    open_as(CATALOGUE);
    G.wanted.type = type;
    snprintf(G.name, sizeof G.name, "%s", name);
    memset(G.pick, 0, sizeof G.pick);
    G.pick[GENRE] = genre;
    say("catalogue: %s, genre %d", type, genre);
    ask_options();
    catalogue_more();
}

void catalogue_part(const char *type, const char *name)
{
    int k = part_of(type);
    if (!left[k].g.n || left[k].whose != cinema || SDL_GetTicks() - left[k].at > 600000) catalogue_open(type, name, 0);
    else {
        open_as(CATALOGUE);
        const Catalogue *was = &left[k].g;
        G.items = was->items, G.n = was->n, G.page = was->page, G.more = was->more, G.wanted = was->wanted;
        memcpy(G.pick, was->pick, sizeof G.pick);
        snprintf(G.name, sizeof G.name, "%s", name);
        left[k].g = (Catalogue){ 0 };
        say("catalogue: %s, as it was left, %d", type, G.n);
        ask_options();
    }
    P.part = 1;
    P.whose = cinema;
}

void catalogue_list(int open, List list, const char *name)
{
    open_as(open);
    G.wanted = list;
    G.wanted.many = open == LIST ? PER_PAGE : 0;
    snprintf(G.name, sizeof G.name, "%s", name);
    catalogue_more();
}

void catalogue_search(void)
{
    open_as(SEARCH);
    G.looked_for = 0;
    G.typed = G.q[0] ? SDL_GetTicks() - 1000 : 0;
}

void catalogue_name(void)
{
    open_as(NAMING);
    G.q[0] = 0;
}

/* ---- the bookmarks ---- */

int catalogue_folder(void) { return G.open == LIST && G.wanted.what == KP_FOLDER ? G.wanted.id : 0; }

void catalogue_remove(int k)
{
    if (G.changing) return;
    G.changing = 1;
    cinema->tell_folder(catalogue_folder(), G.items[k].id, 0, TAG_CHANGE, 0, P.gen);
}

void catalogue_stale(void)
{
    if (!catalogue_folder()) return;
    drop_items();
    catalogue_more();
}

int catalogue_named(void) { return G.q[strspn(G.q, " ")] != 0; }

void catalogue_create(void)
{
    if (G.changing) return;
    if (!catalogue_named()) {
        message(T("Сначала набери название папки"), 3000);
        return;
    }
    G.changing = 1;
    cinema->tell_new_folder(G.q, TAG_CHANGE, 0, P.gen);
}

static void take_change(const Result *r)
{
    G.changing = 0;
    if (r->status != 200) {
        message(G.open == NAMING ? T("Не получилось создать папку") : T("Не получилось изменить закладки"), 4000);
    } else if (G.open == NAMING) {
        rows_stale();
        catalogue_close();
    } else {
        drop_items();
        rows_stale(); /* how many titles the folder has */
        catalogue_more();
    }
}

/* ---- answers ---- */

/* The channels watched last go first, the others stay in the cinema's order. */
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

static void take_page(const Result *r)
{
    int n = 0;
    G.asked = 0;
    Item *items = G.open == CHANNELS ? kp_channels(r->body, &n) : kp_items(r->body, &n);
    if (G.open == CHANNELS) recent_first(items, n);
    if (r->status != 200) G.failed = 1;
    if (n) {
        Item *more = realloc(G.items, (size_t)(G.n + n) * sizeof *more);
        if (more) {
            G.items = more;
            for (int i = 0; i < n; i++) {
                int there = 0;
                for (int k = 0; k < G.n && P.where; k++) there |= G.items[k].id == items[i].id;
                if (there) kp_item_free(&items[i]);
                else G.items[G.n++] = items[i];
            }
        } else for (int i = 0; i < n; i++) kp_item_free(&items[i]);
    }
    free(items);
    G.page = r->a;
    G.more = kp_more(r->body);
    if (G.failed) G.page--, G.more = G.n > 0;
    else if (G.open == SEARCH && !G.more && P.where < PLACES - 1) {
        P.where++;
        G.page = 0;
        G.more = 1;
    }
}

void catalogue_take(const Result *r)
{
    if (r->tag == TAG_GENRES || r->tag == TAG_COUNTRIES) {
        int k = r->tag == TAG_COUNTRIES;
        if (r->status != 200) return;
        free(P.opt[k]);
        P.opt[k] = kp_options(r->body, k ? NULL : G.wanted.type, &P.opts[k]);
        return;
    }
    if (!G.open || r->b != P.gen) return;
    if (r->tag == TAG_CHANGE) {
        take_change(r);
    } else {
        take_page(r);
    }
}

void catalogue_look_for(const char *s)
{
    size_t n = SDL_min(strlen(s), sizeof G.q - 1);
    while (n && s[n] && ((unsigned char)s[n] & 0xc0) == 0x80) n--; /* whole letters only */
    if (strlen(G.q) == n && !strncmp(G.q, s, n)) return;
    snprintf(G.q, sizeof G.q, "%.*s", (int)n, s);
    G.typed = SDL_GetTicks() | 1;
}

void catalogue_type(const char *s)
{
    size_t n = strlen(G.q);
    if (!s) {
        while (n && (G.q[--n] & 0xc0) == 0x80) continue;
        G.q[n] = 0;
    } else if (!*s) G.q[0] = 0;
    else if (n + strlen(s) < 90) strcat(G.q, s);
    G.typed = SDL_GetTicks() | 1;
}

int catalogue_tick(Uint32 now)
{
    if (G.open != SEARCH || !G.typed || now - G.typed < 500) return 0;
    G.typed = 0;
    drop_items();
    int letters = 0;
    for (const char *c = G.q; *c; c++) letters += *c != ' ' && (*c & 0xc0) != 0x80;
    G.looked_for = letters >= 2;
    if (G.looked_for) catalogue_more();
    return 1;
}

void catalogue_choose(int k)
{
    if (G.open == CHANNELS) play_channel(G.items[k].title, G.items[k].plot);
    else title_open(&G.items[k]);
}

/* ---- filters ---- */

/* The cinema can choose titles by that. */
static int can(List l)
{
    if (!l.what) l.what = KP_NEW;
    l.type = G.wanted.type;
    return cinema->list_address(&l, 0) != NULL;
}

int filter_there(int f)
{
    if (f == RATING) return can((List){ .kinopoisk = 7 });
    return f != STATUS || ((!strcmp(G.wanted.type, "serial") || !strcmp(G.wanted.type, "docuserial") || !strcmp(G.wanted.type, "tvshow")) && can((List){ .finished = 1 })); /* (only what has episodes) */
}

static int sorts_there(void)
{
    int n = 1;
    while (n < SORTS && can((List){ sorts[n].what })) n++;
    return n;
}

int filter_options(int f) { return f == SORT ? sorts_there() : f == YEAR ? can((List){ .from = 2010, .to = 2019 }) ? YEARS : 1 + SINGLE_YEARS : f == RATING ? RATINGS : f == QUALITY || f == STATUS ? 2 : 1 + P.opts[f]; }

const char *option_name(int f, int k)
{
    static char shown[40];
    int from, to;
    if (f == SORT) return T(sorts[k].name);
    if (f == RATING) return T(ratings[k].name);
    if (f == QUALITY) return k ? "4K" : T("Любое");
    if (f == STATUS) return k ? T("Завершённые") : T("Любой");
    if (f == YEAR) {
        years(k, shown, sizeof shown, &from, &to);
        return shown;
    }
    return k ? P.opt[f][k - 1].title : f == GENRE ? T("Все жанры") : T("Все страны");
}

/* On the bar: what's chosen, or what the filter is of. */
const char *filter_name(int f)
{
    int k = filter_now(f);
    return k || f < RATING || f == SORT ? option_name(f, k) : f == RATING ? T("Оценка") : f == QUALITY ? T("Качество") : T("Статус");
}

int filter_now(int f)
{
    if (f >= YEAR) return G.pick[f];
    for (int i = 0; i < P.opts[f]; i++) if (P.opt[f][i].id == G.pick[f]) return i + 1;
    return 0;
}

void filter_choose(int f, int option)
{
    if (option == filter_now(f)) return;
    G.pick[f] = f >= YEAR ? option : option ? P.opt[f][option - 1].id : 0;
    drop_items();
    catalogue_more();
}
