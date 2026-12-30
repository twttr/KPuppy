/* How rows.h's rows look, and how they're moved and pointed at. */
#include "home.h"
#include "log.h"
#include "net.h"
#include "scene.h"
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
#define AT(s, x) strip_x(x, (s)->n, SEEN, PITCH, CARD_W)
enum { TAG_POSTER = ROWS_TAGS };

/* A row's cards, one for each of its items. */
typedef struct {
    Card *cards;
    int *ids;                /* whose they are */
    int n, focus, first;
    int times;               /* how often they were made anew */
    float x, xv;
} Strip;
static Strip strips[ROWS_MOST]; /* of rows[] */

static struct {
    int gen;                  /* a poster asked for before is dropped */
    int shown;                /* enough of them were there */
    int row;
    float y, yv;              /* the scroll, in rows */
    const Item *sure;         /* what the red key is to be pressed for once more */
    Uint32 sure_at;
    Uint32 row_at;            /* the move to a row whose posters aren't all there yet */
    int hero_id;              /* the title whose words are shown */
    float hero_in;
} P;

static Item *focused(void) { return rows_n && rows[P.row].state == 1 ? &rows[P.row].items[strips[P.row].focus] : NULL; }

const Item *home_item(void) { return focused(); }

Tex *home_poster(void) { return focused() ? strips[P.row].cards[strips[P.row].focus].poster : NULL; }

/* Where a row is among those shown. */
static int place(int row)
{
    int n = 0;
    for (int i = 0; i < row; i++) n += rows[i].state != 2;
    return n;
}

/* To the log: how long after a move the row in focus had all its posters. */
static void row_whole(void)
{
    const Strip *s = &strips[P.row];
    if (!P.row_at) return;
    for (int k = s->first; k < s->n && k < s->first + SEEN; k++) if (!s->cards[k].poster && !s->cards[k].failed && rows[P.row].items[k].poster[0]) return;
    say("row %d: its posters %u ms after the move", P.row, SDL_GetTicks() - P.row_at);
    P.row_at = 0;
}

/* A card's number in the questions for its poster: an answer for a card that was there before says nothing of this one. */
static int card_at(int row, int k) { return strips[row].times * 100000 + row * 1000 + k; }

static void keep_posters(void)
{
    if (scene_native()) return; /* the views have their own */
    int here = place(P.row);
    for (int i = 0; i < rows_n; i++) {
        Strip *s = &strips[i];
        int off = abs(place(i) - here);
        for (int k = 0; k < s->n; k++)
            keep_picture(&s->cards[k], rows[i].items[k].poster, off <= 2 && k >= s->first - 3 && k < s->first + SEEN + 5, TAG_POSTER, card_at(i, k), P.gen, CARD_W * 11 / 10, CARD_H * 11 / 10, 2 + off * 20 + abs(k - s->focus));
    }
}

static void strip_free(Strip *s)
{
    for (int k = 0; k < s->n; k++) r_tex_free(&s->cards[k].poster);
    free(s->cards);
    free(s->ids);
}

/* The cards of a row that has other titles now: those that were there keep their pictures, and once touched the focus stays on its title. */
static void strip_anew(int row, int touched)
{
    const Row *r = &rows[row];
    Strip *s = &strips[row], was = *s;
    int id = was.n && touched ? was.ids[was.focus] : 0, focus = was.focus;
    for (int k = 0; k < was.n; k++) if (was.cards[k].asked && !was.cards[k].poster) job_drop(TAG_POSTER, card_at(row, k), P.gen);
    size_t n = (size_t)(r->n ? r->n : 1);
    *s = (Strip){ calloc(n, sizeof *s->cards), calloc(n, sizeof *s->ids), r->n, .times = was.times + 1 };
    for (int k = 0; k < s->n; k++) {
        s->ids[k] = r->items[k].id;
        if (s->ids[k] == id && id != -1) focus = k; /* (-1: a new folder takes the place of the tile that made it) */
        for (int i = 0; i < was.n; i++) {
            if (was.ids[i] != s->ids[k]) continue;
            if (was.cards[i].poster) s->cards[k] = was.cards[i], was.cards[i].poster = NULL;
            break;
        }
    }
    strip_free(&was);
    while (s->focus < focus && strip_move(s->n, &s->focus, &s->first, SEEN, 1)) continue;
    s->x = (float)s->first;
}

void home_open(int which, const char *name)
{
    P.gen++;
    for (int i = 0; i < rows_n; i++) {
        strip_free(&strips[i]);
        strips[i] = (Strip){ 0 };
    }
    rows_open(which, name);
    P.sure = NULL;
    P.shown = P.row = 0;
    P.y = P.yv = 0;
    for (int i = 0; i < rows_n; i++) if (rows[i].state == 1) strip_anew(i, 0);
}

void home_forget(void)
{
    P.gen++;
    rows_forget();
}

/* The first row that has something. */
static void to_first(void)
{
    for (P.row = 0; rows[P.row].state != 1 && P.row < rows_n - 1;) P.row++;
}

int home_known(void)
{
    int known = rows_known();
    if (known == 1 && !P.shown) {
        to_first();
        P.shown = 1;
        focus_moved = SDL_GetTicks() - 1000;
        keep_posters();
    }
    return known;
}

static void take_poster(Result *r)
{
    int row = r->a / 1000 % 100;
    if (r->b != P.gen || strips[row].times != r->a / 100000) return;
    Card *c = &strips[row].cards[r->a % 1000];
    if (r->rgba && !c->poster && c->asked) c->poster = r_tex(r->rgba, r->w, r->h);
    else if (!r->rgba) c->failed = 1;
    keep_posters(); /* (it may have come for a card the focus has left) */
    row_whole();
}

void home_take(Result *r, int touched)
{
    if (r->tag == TAG_POSTER) {
        take_poster(r);
        return;
    }
    if (!rows_asked(r) || r->tag != TAG_ROW) {
        rows_take(r);
        return;
    }
    int was = rows[r->a].state, here = place(P.row), id = focused() ? focused()->id : 0;
    unsigned changed = rows_take(r);
    for (int i = 0; i < rows_n; i++) if (changed >> i & 1) strip_anew(i, touched);
    if (was && changed) {
        if (rows[P.row].state != 1) { /* it was the last title of the row */
            int i = P.row;
            while (i < rows_n && rows[i].state != 1) i++;
            if (i == rows_n) for (i = P.row; i > 0 && rows[i].state != 1;) i--;
            P.row = i;
        }
        P.y += (float)(place(P.row) - here); /* what's looked at stays where it is */
        P.sure = NULL;
    }
    if (was && !touched) { /* as though it had been there from the first */
        to_first();
        P.y = (float)place(P.row);
        if (!focused() || focused()->id != id) focus_moved = SDL_GetTicks();
    }
    if (P.shown) keep_posters();
}

int home_details(void) { return focused() ? rows_details(P.row, strips[P.row].focus) : 0; }

/* ---- keys ---- */

static void move(int dx, int dy)
{
    Strip *s = &strips[P.row];
    if (dy) {
        int i = P.row + dy;
        while (i >= 0 && i < rows_n && rows[i].state != 1) i += dy;
        if (i < 0 || i >= rows_n) return;
        P.row = i;
        P.row_at = SDL_GetTicks();
    } else {
        if (!strip_move(s->n, &s->focus, &s->first, SEEN, dx)) return;
    }
    focus_moved = SDL_GetTicks();
    keep_posters();
    row_whole();
}

/* The red key: a folder goes, or a title from the history. Neither can be taken back, so it's pressed twice. */
void home_red(void)
{
    char s[220];
    const Item *it = focused();
    if (!it || !rows_can_remove(P.row, strips[P.row].focus)) return;
    if (P.sure != it || SDL_GetTicks() - P.sure_at > 5000) {
        P.sure = it;
        P.sure_at = SDL_GetTicks();
        snprintf(s, sizeof s, rows[P.row].list.what == KP_FOLDERS ? T("Удалить папку «%.120s»? Нажми красную ещё раз.") : T("Убрать из истории «%.120s»? Нажми красную ещё раз."), it->title);
        message(s, 5000);
        return;
    }
    P.sure = NULL;
    message("", 0);
    rows_remove(P.row, strips[P.row].focus);
}

int home_key(SDL_Keycode k)
{
    if (k == SDLK_UP && !place(P.row)) return 0;
    if (k == SDLK_RETURN) {
        if (focused()) rows_choose(P.row, strips[P.row].focus);
    }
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
        Strip *s = &strips[row];
        first = s->first;
        s->first = drag(&s->x, &s->xv, -d->by / PITCH, d->end, s->n > SEEN ? s->n - SEEN : 0);
        first = first != s->first;
        if (s->focus < s->first) s->focus = s->first;
        if (s->focus >= s->first + SEEN) s->focus = s->first + SEEN - 1;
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
    Strip *s = &strips[P.row];
    float at = (x - CARD_X) / (float)PITCH + AT(s, (float)s->first);
    int k = (int)floorf(at);
    if (rows[P.row].state != 1 || k < 0 || k < s->first - PHONE || k >= s->first + SEEN + PHONE || k >= s->n || (at - k) * PITCH > CARD_W) return 0;
    if (k != s->focus) {
        s->focus = k; /* (the row stays put, or it would run away under the pointer) */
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

static void draw_card(const Row *r, Card *c, int k, float x, float y, float alpha)
{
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
        const Row *r = &rows[i];
        Strip *s = &strips[i];
        if (r->state == 2) continue;
        float d = place(i) - P.y, y = d * ROW_PITCH;
        /* a row that has gone up clears the way for the words above */
        float alpha = d < 0 ? fmaxf(0, 1 + d * 2.2f) : 1;
        if (alpha <= 0 || PANEL_Y + y - 60 > H) continue;
        int said = put(U.semi, 30, T(r->title), LEFT, PANEL_Y - 28 + y, 0, 0, alpha * (0.62f + 0.38f * fmaxf(0, 1 - fabsf(d))));
        if (!U.finger && i == P.row && r->state == 1 && rows_can_remove(i, s->focus))
            put(U.medium, 24, r->list.what == KP_FOLDERS ? T("Красная кнопка удалит папку") : T("Красная кнопка уберёт из истории"), LEFT + (float)said + 30, PANEL_Y - 27 + y, 0, 0, alpha * 0.6f);
        for (int pass = 0; pass < 2; pass++) { /* the focused card over its neighbours */
            for (int k = 0; k < (r->state ? r->n : SEEN); k++) {
                float x = CARD_X + ((float)k - AT(s, s->x)) * PITCH;
                if (x < -CARD_W - U.side || x > W + U.side) continue;
                /* the panel's ends: a card passes out of sight there */
                float edge = fminf((x - PANEL_X + 60) / 90, (PANEL_X + PANEL_W + 60 - x - CARD_W) / 90);
                float a = PHONE ? alpha : alpha * fmaxf(0, fminf(1, edge));
                if (a <= 0) continue;
                if (!r->state) {
                    if (!pass) r_shape(x, CARD_Y + y, CARD_W, CARD_H, 16, 58, 58, 66, (Uint8)(110 * a), 0, 1, 1);
                } else if ((k == s->focus) == pass) {
                    draw_card(r, &s->cards[k], k, x, CARD_Y + y, a);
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
        Strip *s = &strips[i];
        spring(&s->x, &s->xv, (float)s->first, 0.45f, 1, dt);
        for (int k = 0; k < s->n; k++) {
            int on = i == P.row && k == s->focus && focus && !U.finger;
            spring(&s->cards[k].s, &s->cards[k].sv, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
            if (s->cards[k].poster) fade(&s->cards[k].in, 1, 0.25f, dt);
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
