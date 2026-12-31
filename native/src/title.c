/* How what page.h holds looks, and how it's moved and pointed at. */
#include "title.h"
#include "page.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cinema.h"
#include "log.h"
#include "offer.h"
#include "scene.h"
#include "ui.h"
#include "words.h"

enum { TAG_THUMB = PAGE_TAGS, TAG_LIKE_POSTER };
typedef enum { BUTTONS, SEASONS, EPISODES, LIKE, ZONES } Zone;
enum { EP_W = 370, EP_H = 208, EP_PITCH = EP_W + 34, CHIP_W = 152, CHIP_PITCH = CHIP_W + 14 };
#define EP_SEEN ((W - LEFT + EP_PITCH - EP_W) / EP_PITCH) /* on a TV 4, */
#define LIKE_SEEN CARDS_ACROSS
#define CHIPS_SEEN (PHONE ? (ROOM + CHIP_PITCH - CHIP_W) / CHIP_PITCH : (W - LEFT - 150) / CHIP_PITCH) /* and 10 */
#define UP (DOWN < 0 ? 130 : 0) /* a phone held sideways is low */
#define BUTTON_Y (652 - UP)
enum { BUTTON_H = 72, LINES_SEEN = 7, LINE_H = 72 };

typedef struct {
    int n, focus, first;
    float x, xv;
} Strip;

typedef struct View {
    struct View *under;
    Page *p;
    int menu; /* it's only a list of what can be done with the title, over another screen */
    int answers, episodes_times, like_times, folders_times; /* the page's, as they were when this last followed it */
    Card *ep_cards, *like_cards;
    int ep_cards_n;
    Strip season, episode, likes;
    Zone zone;
    int button;
    float lit[BUTTON_KINDS], litv[BUTTON_KINDS], chip[100], chipv[100];
    int low;               /* a finger has moved it below the buttons */
    float in, y, yv; /* y: 0 at the buttons, 1 below them */
    int touched; /* by the keys, so the page no longer chooses the focus */
    enum { NO_LIST, FOLDER_LIST, PEOPLE_LIST, MENU_LIST, EPISODE_LIST, LOAD_LIST, PLOT } list, drawn; /* over the page; drawn: goes on while it fades out */
    int line, line_first;
    float list_in;
    Uint32 sure_at;        /* the yellow key on a season is to be pressed once more */
    int sure;              /* on this one + 1 */
} View;

static View *top;
static void offered(View *v, int more);
static View *shown(void) { return top && top->menu ? top->under : top; }

/* What's drawn that the pointer can take. */
static struct { float x, y, w, h; int zone, k; } hits[80]; /* zone ZONES: a line of the list */
static int hits_n;

static void hit(float x, float y, float w, float h, int zone, int k)
{
    if (hits_n < (int)(sizeof hits / sizeof *hits)) {
        hits[hits_n].x = x, hits[hits_n].y = y, hits[hits_n].w = w, hits[hits_n].h = h;
        hits[hits_n].zone = zone, hits[hits_n++].k = k;
    }
}

static int button_rows(const View *v);
static float next_y(const View *v) { return 800 - UP + (float)(button_rows(v) - 1) * (BUTTON_H + 16); } /* what comes below the buttons */
/* Where the page stops once the focus is below the buttons. */
static float rest_y(const View *v)
{
    if (!U.finger) return page_episodic(v->p) ? 560 : 230;
    float foot = next_y(v) + (page_episodic(v->p) ? v->likes.n ? 440 : 360 : 0) + (v->likes.n ? 44 + CARD_H + 60 : 0); /* as far as there's something to see */
    return fmaxf(0, foot - H);
}
static int season_begin(const View *v) { return v->p->season_at[v->season.focus]; }
/* The episode in focus. */
static int episode_now(const View *v) { return season_begin(v) + v->episode.focus; }

static int has_zone(const View *v, int z)
{
    return z == BUTTONS || (z == SEASONS && v->season.n && v->p->t.ep[0].season) || (z == EPISODES && page_episodic(v->p)) || (z == LIKE && v->likes.n);
}

/* None on a page another covers. */
static void keep(View *v, Card *cards, int base, int begin, int from, int to, int n, int focus, int tag, int w, int h)
{
    for (int k = 0; k < n; k++)
        keep_picture(&cards[k], tag == TAG_THUMB ? v->p->t.ep[k].thumb : v->p->like[k].poster, v == shown() && k >= begin + from && k < begin + to, tag, base + k, v->p->serial, w * 11 / 10, h * 11 / 10, 2 + abs(k - focus));
}

static void keep_pictures(View *v)
{
    if (scene_native()) return; /* the views ask for their own */
    int begin = season_begin(v), end = begin + v->episode.n, last = begin + v->episode.first + EP_SEEN + 3;
    if (page_episodic(v->p)) keep(v, v->ep_cards, 0, begin, v->episode.first > 2 ? v->episode.first - 2 : 0, (last < end ? last : end) - begin, v->p->t.n, begin + v->episode.focus, TAG_THUMB, EP_W, EP_H);
    if (v->p->like) keep(v, v->like_cards, v->like_times * 1000, 0, v->likes.first - 3, v->likes.first + LIKE_SEEN + 4, v->likes.n, v->likes.focus, TAG_LIKE_POSTER, CARD_W, CARD_H);
}

static View *open_view(const Item *it, int menu)
{
    View *v = calloc(1, sizeof *v);
    if (v) v->p = page_open(it, !menu);
    if (!v || !v->p) {
        free(v);
        return NULL;
    }
    v->menu = menu;
    v->under = top;
    top = v;
    if (v->under) keep_pictures(v->under);
    say(menu ? "menu of title %d" : "page of title %d", it->id);
    return v;
}

void title_open(const Item *it) { open_view(it, 0); }

static void drop_cards(const View *v, Card **cards, int n, int tag, int base)
{
    for (int k = 0; *cards && k < n; k++) {
        if ((*cards)[k].asked && !(*cards)[k].poster) job_drop(tag, base + k, v->p->serial); /* nobody waits for it now */
        r_tex_free(&(*cards)[k].poster);
    }
    free(*cards);
    *cards = NULL;
}

static void drop_likes(View *v)
{
    drop_cards(v, &v->like_cards, v->likes.n, TAG_LIKE_POSTER, v->like_times * 1000);
    v->likes = (Strip){ 0 };
}

static void close_view(void)
{
    View *v = top;
    top = v->under;
    drop_cards(v, &v->ep_cards, v->ep_cards_n, TAG_THUMB, 0);
    drop_likes(v);
    page_close(v->p);
    free(v);
    if (top) keep_pictures(top);
}

void title_close(void) { while (top) close_view(); }
void title_back_to(int page)
{
    while (shown() && shown()->p->serial != page) close_view();
}

int title_pages(Page **to, int most)
{
    int n = 0;
    for (const View *v = shown(); v && n < most; v = v->under) to[n++] = v->p;
    return n;
}

const Item *title_item(void) { return shown() ? &shown()->p->t.it : NULL; }
/* After a film: the page chooses the focus again, so it's on what's next now. */
void title_refresh(void)
{
    View *v = shown();
    if (!v) return;
    v->touched = 0;
    page_refresh(v->p);
}
int title_menu(void) { return top && top->menu; }

void title_offer(const Result *r)
{
    offer_take(r);
    if (top && top->list == LOAD_LIST) offered(top, offer_lines());
}

int title_asked(const Result *r) { return page_asked(r) != NULL; }

/* The focus on the next episode to watch. */
static void go_to_next(View *v)
{
    int k = kp_next(&v->p->t);
    if (k < 0) return;
    v->season.focus = v->season.first = 0;
    while (v->season.focus < v->season.n - 1 && v->p->season_at[v->season.focus + 1] <= k) v->season.focus++;
    if (v->season.focus >= CHIPS_SEEN) v->season.first = v->season.focus - CHIPS_SEEN + 1;
    v->episode.n = v->p->season_at[v->season.focus + 1] - season_begin(v);
    v->episode.focus = k - season_begin(v);
    v->episode.first = v->episode.focus > 0 ? v->episode.focus - 1 : 0;
    if (v->episode.first > v->episode.n - EP_SEEN) v->episode.first = v->episode.n > EP_SEEN ? v->episode.n - EP_SEEN : 0;
    v->season.x = (float)v->season.first;
    v->episode.x = (float)v->episode.first;
}

/* The line of the menu in focus, or -1. */
static int menu_on(const View *v)
{
    int what[PAGE_ACTIONS];
    return v->list == MENU_LIST && v->line < page_menu(v->p, what) ? what[v->line] : -1;
}

/* The menu's focus stays on its line when one above it comes or goes. */
static void menu_stay(View *v, int on)
{
    int what[PAGE_ACTIONS];
    for (int k = 0, n = on < 0 ? 0 : page_menu(v->p, what); k < n; k++)
        if (what[k] == on) v->line = k;
}

static void open_list(View *v, int list)
{
    v->list = v->drawn = list;
    v->line = v->line_first = 0;
}

void title_menu_open(const Item *it)
{
    if (title_menu()) return;
    View *v = open_view(it, 1);
    if (v) open_list(v, MENU_LIST);
}

const Item *title_like(void) { return top && !top->menu && !top->list && top->zone == LIKE ? &top->p->like[top->likes.focus] : NULL; }

static void take_picture(const Result *r)
{
    View *v = top;
    while (v && v->p->serial != r->b) v = v->under;
    if (!v) return;
    int like = r->tag == TAG_LIKE_POSTER, n = like ? v->likes.n : v->ep_cards_n, k = like ? r->a - v->like_times * 1000 : r->a;
    Card *c = k >= 0 && k < n ? &(like ? v->like_cards : v->ep_cards)[k] : NULL;
    if (!c || !c->asked) return;
    if (!r->rgba) c->failed = 1;
    else if (!c->poster) c->poster = r_tex(r->rgba, r->w, r->h);
    keep_pictures(v); /* (the focus may have left it) */
}

/* The cards and the focus for what the page holds now. */
static void follow(View *v)
{
    Page *p = v->p;
    if (v->episodes_times != p->episodes_times) {
        v->episodes_times = p->episodes_times;
        drop_cards(v, &v->ep_cards, v->ep_cards_n, TAG_THUMB, 0);
        v->ep_cards = calloc((size_t)p->t.n + 1, sizeof *v->ep_cards);
        v->ep_cards_n = p->t.n;
        v->season = (Strip){ .n = p->seasons_n };
        v->episode = (Strip){ 0 };
        v->touched = 0;
    }
    if (v->answers != p->answers) {
        v->answers = p->answers;
        if (!has_zone(v, v->zone)) v->zone = BUTTONS;
        if (!page_can(p, v->button)) v->button = PLAY;
        if (!v->touched) go_to_next(v);
        keep_pictures(v);
    }
    if (v->like_times != p->like_times) {
        drop_likes(v);
        v->like_times = p->like_times;
        v->likes.n = p->like_n;
        v->like_cards = calloc((size_t)p->like_n + 1, sizeof *v->like_cards);
        if (p->like_asked) v->zone = p->like_n ? LIKE : BUTTONS;
        keep_pictures(v);
    }
    if (v->folders_times != p->folders_times) {
        v->folders_times = p->folders_times;
        if (v == top && (v->menu || !scene_native())) open_list(v, FOLDER_LIST);
    }
    if (p->removed) {
        p->removed = 0;
        if (v == top) close_view();
    }
}

void title_take(Result *r)
{
    if (r->tag >= PAGE_TAGS) {
        take_picture(r);
        return;
    }
    View *v = top;
    while (v && v->p != page_asked(r)) v = v->under;
    int on = v ? menu_on(v) : -1;
    page_take(r);
    if (!v) return;
    if (r->tag == TAG_PAGE) menu_stay(v, on);
    follow(v);
}

/* ---- keys ---- */

/* 1: it was pressed a moment ago as well. What can't be taken back easily is to be pressed twice. */
static int is_sure(View *v, int what, const char *question)
{
    if (v->sure == what && SDL_GetTicks() - v->sure_at <= 5000) {
        v->sure = 0;
        message("", 0);
        return 1;
    }
    v->sure = what;
    v->sure_at = SDL_GetTicks();
    message(question, 5000);
    return 0;
}

static void menu_press(View *v)
{
    int what = menu_on(v);
    if (what < 0) return;
    if (what == REMOVE) {
        if (v->p->busy || !is_sure(v, 1, U.touch ? T("Отметки о просмотре тоже пропадут. Нажми ещё раз.") : T("Отметки о просмотре тоже пропадут. Нажми OK ещё раз."))) return;
    }
    else v->sure = 0;
    page_do(v->p, what);
    if (what == PLAY || what == ANEW) close_view();
    else if (what == SEEN) menu_stay(v, SEEN);
}

static void press(View *v)
{
    if (v->zone == LIKE) title_open(&v->p->like[v->likes.focus]);
    else if (v->zone == EPISODES || v->zone == SEASONS) page_episode_do(v->p, episode_now(v), EPISODE_PLAY);
    else if (v->button == PEOPLE) open_list(v, PEOPLE_LIST);
    else if (v->button == LOAD) page_load(v->p, -1), open_list(v, LOAD_LIST);
    else page_do(v->p, v->button);
}

static void episode_press(View *v)
{
    int what[EPISODE_ACTIONS];
    page_episode_menu(v->p, what);
    if (what[v->line] == EPISODE_LOAD) {
        page_load(v->p, episode_now(v));
        open_list(v, LOAD_LIST);
        return;
    }
    v->list = NO_LIST;
    page_episode_do(v->p, episode_now(v), what[v->line]);
}

int title_on_episode(void) { return top && !top->list && top->zone == EPISODES; }

void title_hold(void)
{
    if (!title_on_episode()) return;
    open_list(top, EPISODE_LIST);
    say("menu of episode %d", top->p->t.ep[episode_now(top)].number);
}

int title_yellow(void)
{
    if (!top || top->list || !(top->zone == SEASONS ? cinema->tell_season != NULL : top->zone == EPISODES && cinema->tell_seen)) return 0;
    int season = top->p->seasons[top->season.focus];
    char s[160];
    snprintf(s, sizeof s, T("Изменить отметку у всего сезона %d? Нажми жёлтую ещё раз."), season);
    if (top->zone == EPISODES) page_episode_do(top->p, episode_now(top), EPISODE_SEEN);
    else if (!top->p->busy && is_sure(top, season + 1, s)) page_episode_do(top->p, season_begin(top), EPISODE_SEASON);
    return 1;
}

static int lines(const View *v)
{
    int what[PAGE_ACTIONS];
    return v->drawn == FOLDER_LIST ? v->p->folders_n : v->drawn == PEOPLE_LIST ? v->p->people : v->drawn == MENU_LIST ? page_menu(v->p, what) : v->drawn == EPISODE_LIST ? page_episode_menu(v->p, what) : v->drawn == LOAD_LIST ? offer_lines() : 0;
}

/* The page shows only the beginning of what it's about. */
static int long_plot(const View *v) { return put_lines(U.medium, 27, v->p->t.it.plot, 0, 0, FIT(1000), PLOT_LINES + 1, 0, 0, 1) > PLOT_LINES; }

/* After a key or an answer: other lines, or none. */
static void offered(View *v, int more)
{
    if (!more) {
        v->list = NO_LIST;
        return;
    }
    v->line = v->line_first = 0;
    for (int k = 0; k < offer_lines(); k++) if (offer_now(k)) v->line = k;
    if (v->line >= LINES_SEEN) v->line_first = v->line - LINES_SEEN + 1;
}

static void list_key(View *v, SDL_Keycode k)
{
    if (v->list == LOAD_LIST && (k == SDLK_ESCAPE || k == SDLK_RETURN)) {
        if (k == SDLK_ESCAPE || offer_lines()) offered(v, k == SDLK_ESCAPE ? offer_back() : offer_press(v->line));
        return;
    }
    if (k == SDLK_ESCAPE && v->menu && v->list == FOLDER_LIST) open_list(v, MENU_LIST);
    else if (k == SDLK_ESCAPE && v->menu) close_view();
    else if (k == SDLK_ESCAPE || v->list == PLOT) v->list = NO_LIST;
    else if (k == SDLK_RETURN && v->list == MENU_LIST) menu_press(v);
    else if (k == SDLK_RETURN && v->list == EPISODE_LIST) episode_press(v);
    else if (k == SDLK_RETURN && v->list == FOLDER_LIST) page_folder(v->p, v->line);
    else if (k == SDLK_RETURN) {
        v->list = NO_LIST;
        page_person(v->p, v->line);
    }
    else strip_move(lines(v), &v->line, &v->line_first, LINES_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
}

void title_key(SDL_Keycode k)
{
    View *v = top;
    if (!v) return;
    if (v->list) {
        list_key(v, k);
        return;
    }
    if (k == SDLK_ESCAPE) {
        close_view();
        return;
    }
    if (k == SDLK_RETURN) {
        press(v);
        return;
    }
    v->touched = 1;
    int dx = (k == SDLK_RIGHT) - (k == SDLK_LEFT), dy = (k == SDLK_DOWN) - (k == SDLK_UP), z = v->zone;
    if (z == BUTTONS && dy < 0 && long_plot(v)) {
        open_list(v, PLOT);
        return;
    }
    if (dy) {
        do z += dy; while (z >= 0 && z < ZONES && !has_zone(v, z));
        if (z == SEASONS && dy > 0 && v->season.n == 1) z = EPISODES; /* nothing to choose; the way up leads through it */
        if (z >= 0 && z < ZONES) v->zone = (Zone)z;
    } else if (z == BUTTONS) {
        int b = v->button;
        do b += dx; while (b >= 0 && b < BUTTON_KINDS && !page_can(v->p, b));
        if (b >= 0 && b < BUTTON_KINDS) v->button = b;
    } else if (z == SEASONS) {
        if (strip_move(v->season.n, &v->season.focus, &v->season.first, CHIPS_SEEN, dx))
            v->episode = (Strip){ .n = v->p->season_at[v->season.focus + 1] - season_begin(v) };
    } else if (z == EPISODES) {
        strip_move(v->episode.n, &v->episode.focus, &v->episode.first, EP_SEEN, dx);
    } else {
        strip_move(v->likes.n, &v->likes.focus, &v->likes.first, LIKE_SEEN, dx);
    }
    keep_pictures(v);
}

/* What a sideways drag that began at y moves. */
static Strip *strip_at(View *v, int y, int *pitch, int *seen)
{
    float next = next_y(v) - v->y * rest_y(v);
    if (page_episodic(v->p)) {
        if (y >= next - 44 && y < next + 44) return *pitch = CHIP_PITCH, *seen = CHIPS_SEEN, &v->season;
        if (y >= next + 44 && y < next + 390) return *pitch = EP_PITCH, *seen = EP_SEEN, &v->episode;
        next += 440;
    }
    return *pitch = PITCH, *seen = LIKE_SEEN, y >= next - 20 ? &v->likes : NULL;
}

int title_drag(const Drag *d)
{
    static Strip *strip;
    static int pitch, seen;
    View *v = top;
    if (!v) return 0;
    v->touched = 1;
    if (v->list) {
        if (d->tall && !d->end) roll(&v->line_first, &v->line, lines(v), LINES_SEEN, -d->by / LINE_H);
        return 1;
    }
    if (d->tall && rest_y(v) <= 0) return 1;
    if (d->tall) {
        v->low = drag(&v->y, &v->yv, -d->by / rest_y(v), d->end, 1);
        return 1;
    }
    if (!U.held && !d->end) strip = strip_at(v, d->y, &pitch, &seen);
    if (!strip || (d->end && !U.held)) return 1;
    int was = strip->first;
    strip->first = drag(&strip->x, &strip->xv, -d->by / (float)pitch, d->end, strip->n > seen ? strip->n - seen : 0);
    if (strip->first == was) return 1;
    if (strip != &v->season) { /* (that one's focus chooses the season) */
        if (strip->focus < strip->first) strip->focus = strip->first;
        if (strip->focus >= strip->first + seen) strip->focus = strip->first + seen - 1;
    }
    keep_pictures(v);
    return 1;
}

int title_point(int x, int y)
{
    View *v = top;
    if (v && v->list == PLOT) return 1;
    for (int i = hits_n - 1; v && i >= 0; i--) { /* the last drawn is over the others */
        if (x < hits[i].x || y < hits[i].y || x >= hits[i].x + hits[i].w || y >= hits[i].y + hits[i].h) continue;
        int z = hits[i].zone, k = hits[i].k;
        if ((v->list != NO_LIST) != (z == ZONES)) break;
        if (z == BUTTONS && k == BUTTON_KINDS) { /* the words */
            open_list(v, PLOT);
            return 0;
        }
        /* (the answers since may have changed what's there) */
        if (z == ZONES) {
            if (k >= lines(v)) return 0;
            v->line = k;
            return 1;
        }
        if (!has_zone(v, z)) return 0;
        if (z == BUTTONS && page_can(v->p, k)) v->button = k;
        else if (z == SEASONS && k < v->season.n) {
            if (k != v->season.focus) {
                v->season.focus = k;
                v->episode = (Strip){ .n = v->p->season_at[k + 1] - season_begin(v) };
            }
        } else if (z == EPISODES && k < v->episode.n) v->episode.focus = k;
        else if (z == LIKE && k < v->likes.n) v->likes.focus = k;
        else return 0;
        v->zone = (Zone)z;
        v->touched = 1;
        keep_pictures(v);
        return 1;
    }
    if (v && v->list && U.finger) list_key(v, SDLK_ESCAPE); /* a tap beside it */
    return 0;
}

/* ---- drawing ---- */

static void grow(float *s, float *v, int on, float dt)
{
    spring(s, v, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
}

static void update_page(View *v, float dt)
{
    if (!v) return;
    int begin = season_begin(v), rest = U.finger ? v->low : v->zone >= SEASONS, lit = !U.finger;
    if (!U.finger) v->low = rest;
    fade(&v->in, 1, 0.25f, dt);
    fade(&v->list_in, v->list != NO_LIST, 0.18f, dt);
    /* one step down shows the episodes and what's like it together; without episodes the step is shorter */
    spring(&v->y, &v->yv, (float)rest, 0.5f, 1, dt);
    spring(&v->season.x, &v->season.xv, (float)v->season.first, 0.45f, 1, dt);
    spring(&v->episode.x, &v->episode.xv, (float)v->episode.first, 0.45f, 1, dt);
    spring(&v->likes.x, &v->likes.xv, (float)v->likes.first, 0.45f, 1, dt);
    for (int b = 0; b < BUTTON_KINDS; b++) grow(&v->lit[b], &v->litv[b], lit ? v->zone == BUTTONS && v->button == b : b == PLAY, dt);
    for (int k = 0; k < v->season.n; k++) grow(&v->chip[k], &v->chipv[k], lit && v->zone == SEASONS && v->season.focus == k, dt);
    for (int k = 0; v->ep_cards && k < v->p->t.n; k++) {
        Card *c = &v->ep_cards[k];
        grow(&c->s, &c->sv, lit && v->zone == EPISODES && k == begin + v->episode.focus, dt);
        if (c->poster) fade(&c->in, 1, 0.25f, dt);
    }
    for (int k = 0; k < v->likes.n; k++) {
        Card *c = &v->like_cards[k];
        grow(&c->s, &c->sv, lit && v->zone == LIKE && k == v->likes.focus, dt);
        if (c->poster) fade(&c->in, 1, 0.25f, dt);
    }
}

void title_update(float dt)
{
    update_page(shown(), dt);
    if (title_menu()) update_page(top, dt);
}

/* Glass that turns white, its words dark, as the focus comes (s). */
static void pill(const char *s, int px, float x, float y, float w, float h, float lit, float alpha)
{
    float on = fmaxf(0, fminf(1, lit)), gw = w + 10 * lit, gh = h + 6 * lit;
    x -= (gw - w) / 2;
    y -= (gh - h) / 2;
    if (on < 1) glass(x, y, gw, gh, gh / 2, 0.8f, alpha);
    if (on > 0) r_shape(x, y, gw, gh, gh / 2, 255, 255, 255, (Uint8)(245 * on * alpha), 0, 1, 1);
    put_grey(U.semi, px, s, x + gw / 2, y + gh / 2, 0, 1, alpha, (int)(255 - 235 * on));
}

static void check(float x, float y, float size, float alpha)
{
    r_shape(x, y, size, size, size / 2, 255, 255, 255, (Uint8)(235 * alpha), 0, 1, 1);
    put_grey(U.bold, (int)(size * 0.62f), "✓", x + size / 2, y + size / 2, 0, 1, alpha, 20);
}

enum { THUMB = 34 };
#define MORE_ROWS (PHONE || U.touch)

/* What's on the buttons, how wide that is, and what's around it. */
static float button_sizes(const View *v, char s[][100], float *w)
{
    float all = 0;
    int n = 0;
    for (int b = 0; b < BUTTON_KINDS; b++) {
        if (!page_can(v->p, b)) continue;
        page_says(v->p, b, s[b], 100);
        all += w[b] = (float)text_w(U.semi, 28, s[b]) + (b >= GOOD ? THUMB + 14 : 0);
        n++;
    }
    /* all in one row: what's around the words gives way. For fingers there may be more rows */
    float pad = fminf(72, (W - 2 * LEFT - all - (float)(n - 1) * 16) / (float)n);
    return MORE_ROWS && pad < 36 ? TALL ? 44 : 56 : pad;
}

static int past_the_end(float x, float w) { return MORE_ROWS && x > LEFT && x + w > W - LEFT + 1; }

static int button_rows(const View *v)
{
    char s[BUTTON_KINDS][100];
    float w[BUTTON_KINDS], pad = button_sizes(v, s, w), x = LEFT;
    int rows = 1;
    for (int b = 0; b < BUTTON_KINDS; b++) {
        if (!page_can(v->p, b)) continue;
        if (past_the_end(x, w[b] + pad)) x = LEFT, rows++;
        x += w[b] + pad + 16;
    }
    return rows;
}

static void draw_buttons(const View *v, float y, float a)
{
    static Tex *thumb[2];
    char s[BUTTON_KINDS][100];
    float w[BUTTON_KINDS], pad = button_sizes(v, s, w), x = LEFT;
    for (int b = 0; b < BUTTON_KINDS; b++) {
        if (!page_can(v->p, b)) continue;
        if (past_the_end(x, w[b] + pad)) x = LEFT, y += BUTTON_H + 16;
        pill(b < GOOD ? s[b] : "", 28, x, y, w[b] + pad, BUTTON_H, v->lit[b], a);
        if (b >= GOOD) {
            Tex **t = &thumb[b - GOOD];
            int grey = (int)(255 - 235 * fmaxf(0, fminf(1, v->lit[b])));
            if (!*t) *t = gfx_icon(b == GOOD ? ICON_LIKE : ICON_DISLIKE, THUMB);
            if (*t) r_image(*t, roundf(x + pad / 2), y + (BUTTON_H - THUMB) / 2.0f, THUMB, THUMB, (Uint8)grey, (Uint8)grey, (Uint8)grey, (Uint8)(255 * a), 0);
            put_grey(U.semi, 28, s[b], x + pad / 2 + THUMB + 14, y + BUTTON_H / 2.0f, 0, 0, a, grey);
        }
        hit(x, y, w[b] + pad, BUTTON_H, BUTTONS, b);
        x += w[b] + pad + 16;
    }
}

static void draw_episode(const View *v, int k, float x, float y, float a)
{
    const Episode *e = &v->p->t.ep[k];
    const Card *c = &v->ep_cards[k];
    char s[220], left[60] = "";
    float g = 1 + 0.08f * c->s, w = EP_W * g, h = EP_H * g, px = x - (w - EP_W) / 2, py = y - (h - EP_H) / 2;
    draw_picture(c->poster, NULL, x, y, EP_W, EP_H, 0.08f, c->s, c->in, a);
    if (!c->poster) {
        snprintf(s, sizeof s, "%d", e->number);
        put(U.bold, 64, s, x + EP_W / 2.0f, y + EP_H / 2.0f, 0, 1, a * 0.35f);
    }
    if (e->seen) {
        r_shape(px, py, w, h, 16 * g, 0, 0, 0, (Uint8)(90 * a * (1 - 0.7f * fminf(1, fmaxf(0, c->s)))), 0, 1, 1);
        check(px + w - 50, py + 14, 36, a);
    } else if (e->time > 0 && e->seconds > 0) {
        float part = fminf(1, (float)e->time / e->seconds), bw = w - 36;
        r_shape(px + 18, py + h - 22, bw, 7, 3.5f, 0, 0, 0, (Uint8)(150 * a), 0, 1, 1);
        r_shape(px + 18, py + h - 22, fmaxf(7, bw * part), 7, 3.5f, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
        snprintf(left, sizeof left, T("  ·  осталось %d мин"), (e->seconds - e->time + 59) / 60);
    }
    float focus = 0.72f + 0.28f * fminf(1, fmaxf(0, c->s));
    page_episode_name(e, s, sizeof s);
    put(U.semi, 25, s, x, y + EP_H + 38, EP_W, 0, a * focus);
    if (e->seconds) {
        snprintf(s, sizeof s, T("%d мин%s"), (e->seconds + 30) / 60, left);
        put(U.medium, 22, s, x, y + EP_H + 72, EP_W, 0, a * 0.62f);
    }
}

/* All of what a title is about, and its people. */
static void draw_plot(const View *v, float a)
{
    enum { STEP = 44, SMALL = 35 };
    const int PLOT_W = FIT(1400), INSIDE = PLOT_W - 112;
    char who[240], cast[700];
    snprintf(who, sizeof who, v->p->t.director[0] ? T("Режиссёр: %s") : "", v->p->t.director);
    snprintf(cast, sizeof cast, v->p->t.cast[0] ? T("В ролях: %s") : "", v->p->t.cast);
    int most = DOWN < 0 ? 10 : TALL ? 16 : 14, n = put_lines(U.medium, 29, v->p->t.it.plot, 0, 0, INSIDE, most, 0, 0, 1), by = put_lines(U.medium, 24, who, 0, 0, INSIDE, 1, 0, 0, 1), in = put_lines(U.medium, 24, cast, 0, 0, INSIDE, 4, 0, 0, 1);
    float h = 132 + n * STEP + (by + in ? 30 + (by + in) * SMALL : 0) + 20, x = (W - PLOT_W) / 2.0f, y = (H - h) / 2;
    r_fill(0, 0, 0, (Uint8)(170 * a));
    glass(x, y, PLOT_W, h, 48, 1, a);
    r_shape(x, y, PLOT_W, h, 48, 24, 24, 28, (Uint8)(150 * a), 0, 1, 1);
    put(U.bold, 38, v->p->t.it.title, x + 56, y + 66, INSIDE, 0, a);
    put_lines(U.medium, 29, v->p->t.it.plot, x + 56, y + 138, INSIDE, most, STEP, a * 0.9f, 0);
    y += 138 + n * STEP + 20;
    put_lines(U.medium, 24, who, x + 56, y, INSIDE, 1, SMALL, a * 0.66f, 0);
    put_lines(U.medium, 24, cast, x + 56, y + by * SMALL, INSIDE, 4, SMALL, a * 0.66f, 0);
}

static void draw_list(const View *v, float a)
{
    if (v->drawn == PLOT) {
        draw_plot(v, a);
        return;
    }
    int n = lines(v), shown = n < LINES_SEEN ? n : LINES_SEEN, what[PAGE_ACTIONS];
    if (v->drawn == MENU_LIST) page_menu(v->p, what);
    if (v->drawn == EPISODE_LIST) page_episode_menu(v->p, what);
    int waits = !n && (v->drawn == MENU_LIST || (v->drawn == LOAD_LIST && v->list));
    if (waits) shown = 3; /* about as many as there will be */
    const Episode *e = v->drawn == EPISODE_LIST ? &v->p->t.ep[season_begin(v) + v->episode.focus] : NULL;
    char name[220];
    if (e) page_episode_name(e, name, sizeof name);
    float w = FIT(v->drawn == MENU_LIST || v->drawn == LOAD_LIST || e ? 860 : 720), h = 150 + shown * LINE_H, x = (W - w) / 2, y = (H - h) / 2;
    r_fill(0, 0, 0, (Uint8)(170 * a));
    glass(x, y, w, h, 48, 1, a);
    r_shape(x, y, w, h, 48, 24, 24, 28, (Uint8)(150 * a), 0, 1, 1);
    const char *head = e ? name : v->drawn == MENU_LIST ? v->p->t.it.title : v->drawn == LOAD_LIST ? offer_head() : v->drawn == FOLDER_LIST ? T("Закладки") : T("Другие фильмы и сериалы");
    put(U.bold, v->drawn == PEOPLE_LIST ? px_for(U.bold, 38, head, (int)w - 96) : 38, head, x + 48, y + 62, (int)w - 96, 0, a);
    if (waits || (v->menu && v->p->busy)) draw_spinner(x + w / 2, n ? y + h - 40 : y + h / 2 + 40, n ? 12 : 26, a);
    for (int k = v->line_first; k < n && k < v->line_first + shown; k++) {
        float fy = y + 112 + (k - v->line_first) * LINE_H;
        int on = k == v->line && !U.finger;
        char s[160];
        if (on) r_shape(x + 24, fy, w - 48, LINE_H - 6, 24, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
        hit(x + 24, fy, w - 48, LINE_H - 6, ZONES, k);
        if (v->drawn == LOAD_LIST && offer_now(k)) put_grey(U.bold, 28, "✓", x + w - 60, fy + 33, 0, 1, a, on ? 20 : 255);
        if (v->drawn == MENU_LIST || v->drawn == LOAD_LIST || e) {
            if (v->drawn == LOAD_LIST) offer_says(k, s, sizeof s);
            else if (e) page_episode_says(v->p, episode_now(v), what[k], s, sizeof s);
            else page_menu_says(v->p, what[k], s, sizeof s);
            put_grey(U.semi, px_for(U.semi, 28, s, (int)w - 100), s, x + 50, fy + 33, (int)w - 100, 0, a, on ? 20 : 255);
            continue;
        }
        if (v->drawn == PEOPLE_LIST) {
            put_grey(U.semi, 28, k ? v->p->person[k].name : T("Похожие"), x + 50, fy + 33, (int)w - 260, 0, a, on ? 20 : 255);
            if (v->p->person[k].directs) put_grey(U.medium, 24, T("режиссёр"), x + w - 52, fy + 33, 0, 2, a * 0.7f, on ? 20 : 255);
            continue;
        }
        const Folder *f = &v->p->folders[k];
        put_grey(U.semi, 28, f->title, x + 50, fy + 33, (int)w - 240, 0, a, on ? 20 : 255);
        snprintf(s, sizeof s, "%d", f->count);
        put_grey(U.medium, 26, s, x + w - 52, fy + 33, 0, 2, a * 0.7f, on ? 20 : 255);
        if (f->has) put_grey(U.bold, 30, "✓", x + w - 130, fy + 33, 0, 1, a, on ? 20 : 255);
    }
}

float title_down(void) { return shown() ? fmaxf(0, fminf(1, shown()->y)) : 0; }

void title_menu_draw(void)
{
    if (!shown()) hits_n = 0; /* (else title_draw() has begun them) */
    draw_list(top, top->list_in);
}

void title_draw(void)
{
    View *v = shown();
    hits_n = 0;
    if (!v) return;
    const Title *t = &v->p->t;
    float a = v->in, y = -v->y * rest_y(v), down = U.finger ? 0 : title_down(), hero = a * fmaxf(0, 1 - down * 2), small = a * fmaxf(0, down * 2 - 1);
    char s[500];
    if (hero > 0) {
        draw_about(&t->it, 500 - UP + y, 0, hero);
        if (U.finger && long_plot(v)) hit(LEFT, 330 - UP + y, FIT(1100), 290, BUTTONS, BUTTON_KINDS);
        if (!U.finger && v->zone == BUTTONS && long_plot(v)) {
            const char *hint = T("Вверх: описание целиком");
            r_shape(LEFT + 1030, 478 + y, (float)text_w(U.semi, 24, hint) + 44, 44, 22, 20, 20, 24, (Uint8)(170 * hero), 0, 1, 1); /* (the picture may be a bright one) */
            put(U.semi, 24, hint, LEFT + 1052, 500 + y, 0, 0, hero * 0.9f);
        }
        if (t->director[0]) snprintf(s, sizeof s, T("Режиссёр: %s"), t->director), put(U.medium, 24, s, LEFT, 556 - UP + y, FIT(1000), 0, hero * 0.66f);
        if (t->cast[0]) snprintf(s, sizeof s, T("В ролях: %s"), t->cast), put(U.medium, 24, s, LEFT, 594 - UP + y, FIT(1000), 0, hero * 0.66f);
        part("words");
        draw_buttons(v, BUTTON_Y + y, hero * (1 - v->list_in)); /* (a list lies over them) */
        part("buttons");
    }
    if (small > 0) {
        put(U.bold, 50, t->it.title, LEFT, 92, 1300, 0, small);
        if (!U.finger && cinema->tell_season && v->zone == SEASONS) put(U.medium, 24, T("Жёлтая кнопка меняет отметку у всего сезона"), LEFT, 146, 0, 0, small * 0.6f);
        if (!U.finger && cinema->tell_seen && v->zone == EPISODES) put(U.medium, 24, T("Жёлтая кнопка ставит отметку о просмотре"), LEFT, 146, 0, 0, small * 0.6f);
    }
    float next = next_y(v) + y;
    if (page_episodic(v->p)) {
        if (v->season.n && t->ep[0].season) {
            for (int k = 0; k < v->season.n; k++) {
                float x = LEFT + ((float)k - strip_x(v->season.x, v->season.n, CHIPS_SEEN, CHIP_PITCH, CHIP_W)) * CHIP_PITCH;
                if (x < -CHIP_W - U.side || x > W + U.side) continue;
                snprintf(s, sizeof s, T("Сезон %d"), v->p->seasons[k]);
                float chosen = k == v->season.focus ? 1 : 0.55f;
                if (k == v->season.focus && v->chip[k] < 0.99f) r_shape(x, next - 28, CHIP_W, 56, 28, 255, 255, 255, (Uint8)(60 * a), 0, 1, 1);
                pill(s, 25, x, next - 28, CHIP_W, 56, v->chip[k], a * fmaxf(chosen, fminf(1, v->chip[k])));
                hit(x, next - 28, CHIP_W, 56, SEASONS, k);
            }
        } else {
            put(U.semi, 30, T("Части"), LEFT, next, 0, 0, a);
        }
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < v->episode.n; k++) {
                float x = LEFT + ((float)k - strip_x(v->episode.x, v->episode.n, EP_SEEN, EP_PITCH, EP_W)) * EP_PITCH;
                if (x < -EP_W - 30 - U.side || x > W + U.side || (k == v->episode.focus) != pass) continue;
                draw_episode(v, season_begin(v) + k, x, next + 56, a);
                hit(x, next + 56, EP_W, EP_H, EPISODES, k);
            }
        next += 440;
        part("episodes");
    }
    if (v->likes.n) {
        int after = put(U.semi, 30, v->p->who[0] ? v->p->who : T("Похожие"), LEFT, next, 0, 0, a);
        if (v->zone == LIKE && !U.finger) {
            const Item *it = &v->p->like[v->likes.focus];
            snprintf(s, sizeof s, it->year ? "%s, %d" : "%s", it->title, it->year);
            put(U.medium, 28, s, LEFT + after + 28, next, 1300, 0, a * 0.7f);
        }
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < v->likes.n; k++) {
                float x = LEFT + ((float)k - strip_x(v->likes.x, v->likes.n, LIKE_SEEN, PITCH, CARD_W)) * PITCH;
                const Card *c = &v->like_cards[k];
                if (x < -CARD_W - 30 - U.side || x > W + U.side || (k == v->likes.focus) != pass || next > H) continue;
                draw_picture(c->poster, c->failed || !v->p->like[k].poster[0] ? v->p->like[k].title : NULL, x, next + 44, CARD_W, CARD_H, 0.12f, c->s, c->in, a);
                hit(x, next + 44, CARD_W, CARD_H, LIKE, k);
            }
    }
    part("similar");
    if (v->p->busy && !v->list && v->zone == BUTTONS && v->button == FOLDERS) draw_spinner(W / 2.0f, 400, 30, a);
    if (v->list_in > 0) draw_list(v, v->list_in * a);
}
