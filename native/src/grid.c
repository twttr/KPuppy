/* How what catalogue.h holds looks, and how it's moved, typed and pointed at. */
#include "grid.h"
#include "catalogue.h"
#include "log.h"
#include "scene.h"
#include "settings.h"
#include "ui.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TAG_GRID_POSTER = CATALOGUE_TAGS };
/* On a phone as many cards as there's room for, and they fill its width. */
#define GAP (TALL ? 20 : 42)
#define ACROSS (TALL ? 3 : PHONE ? (ROOM + 142) / 254 : CARDS_ACROSS)
#define WIDE (PHONE ? (ROOM - (ACROSS - 1) * GAP) / ACROSS : CARD_W)
#define HIGH (PHONE ? WIDE * 3 / 2 : CARD_H)
#define STEP (WIDE + GAP)
#define ROW_H (HIGH + (TALL ? 24 : 44))
enum { CARDS_Y = 190, INFO_Y = 146 };
enum { BAR, KEYS, CARDS }; /* where the focus is */
enum { KEYS_Y = 226, KEY_W = 84, KEY_H = 60, KEYS_GAP = 56, KEYS_TALL = 330, FIELD_Y = 130, FIELD_H = 76 }; /* KEYS_TALL: how much lower the posters begin under the keyboard */
enum { LIST_W = 440, LIST_Y = 124 };
#define LOGO (TALL ? 130 : 150)
#define LIST_ROW (PHONE ? 72 : 58)
#define LIST_SEEN (PHONE ? (H - LIST_Y - BAR_LOW - 50) / LIST_ROW : 13)
#define FIELD_W FIT(1200)
#define NAME_X (TALL ? 100 : LEFT) /* beside the button that leads back */
#define BAR_LOW (TALL ? 84 : 0) /* the filters are below it, and move sideways */

static struct {
    int gen, times;            /* gen: a poster asked for before the last change is dropped; times: G's, when these cards were made */
    Card *cards;               /* one for each of G's items */
    int cards_n;
    int area, focus;
    int part;                         /* the catalogue is a part of the menu */
    int pill, list, option, first;    /* the filter in focus; whether its list is open */
    float pill_x[FILTERS + 1], bar_x, list_in; /* bar_x: how far the filters were moved */
    int key_row, key_i, tv, found;    /* tv: the TV's own keyboard was asked for; found: to go on to what's found */
    int top;                          /* the first row in sight, when it's fingers that move them */
    float y, yv, down, downv;         /* the scroll in rows; from the keyboard to the posters */
} P;

int grid_is_open(void) { return G.open; }
int grid_is_part(void) { return G.open == SEARCH || G.open == CHANNELS || (G.open == CATALOGUE && P.part); }
int grid_asked(const Result *r) { return catalogue_asked(r); }

int grid_asks_name(void) { return G.open == NAMING && U.finger; }

static void tv_keyboard(int on);

static void keep_posters(void)
{
    if (scene_native()) return; /* they fetch their own */
    int logo = G.open == CHANNELS;
    for (int i = 0; i < G.n; i++) {
        int off = i / ACROSS - P.focus / ACROSS;
        keep_picture(&P.cards[i], G.items[i].poster, off >= -2 && off <= 4, TAG_GRID_POSTER, i, P.gen, logo ? LOGO : WIDE * 11 / 10, logo ? LOGO : HIGH * 11 / 10, 2 + abs(off) * 20 + abs(i - P.focus) % 20);
    }
}

static void drop_cards(void)
{
    for (int i = 0; i < P.cards_n; i++) {
        if (P.cards[i].asked && !P.cards[i].poster) job_drop(TAG_GRID_POSTER, i, P.gen);
        r_tex_free(&P.cards[i].poster);
    }
    free(P.cards);
    P.cards = NULL;
    P.cards_n = P.focus = P.top = 0;
    P.y = P.yv = 0;
    P.gen++;
}

/* The cards for what's there now: to be called after whatever may change it. */
static void follow(void)
{
    if (P.times != G.times) drop_cards();
    P.times = G.times;
    if (G.n > P.cards_n) {
        Card *cards = realloc(P.cards, (size_t)G.n * sizeof *cards);
        if (!cards) abort();
        memset(cards + P.cards_n, 0, (size_t)(G.n - P.cards_n) * sizeof *cards);
        P.cards = cards;
        P.cards_n = G.n;
    }
    if (!G.open && P.tv) tv_keyboard(0);
}

void grid_close(void)
{
    catalogue_close();
    follow();
}

/* It was opened anew. */
static void opened(int area)
{
    follow();
    P.list = P.pill = 0;
    P.list_in = 0;
    P.area = area;
    P.down = area != KEYS;
}

void grid_open(const char *type, const char *name, int genre)
{
    grid_close();
    catalogue_open(type, name, genre);
    P.part = 0;
    opened(CARDS);
}

void grid_part(const char *type, const char *name)
{
    grid_close();
    catalogue_part(type, name);
    opened(CARDS);
    P.part = 1;
}

void grid_list(int what, int id, const char *name)
{
    grid_close();
    catalogue_list(LIST, (List){ what, .id = id }, name);
    opened(CARDS);
}

void grid_whole(const List *l, const char *name)
{
    grid_close();
    catalogue_list(LIST, *l, name);
    opened(CARDS);
}

void grid_channels(void)
{
    grid_close();
    catalogue_list(CHANNELS, (List){ KP_CHANNELS }, "");
    opened(CARDS);
}

void grid_search(void)
{
    grid_close();
    catalogue_search();
    opened(KEYS);
}

void grid_name(void)
{
    grid_close();
    catalogue_name();
    opened(KEYS);
    P.key_row = P.key_i = 0;
    if (U.finger) tv_keyboard(1);
}

void grid_red(void)
{
    if (catalogue_folder() && G.n) catalogue_remove(P.focus);
}

void grid_take(Result *r)
{
    if (r->tag == TAG_GRID_POSTER) {
        if (r->b != P.gen || r->a >= P.cards_n) return;
        Card *c = &P.cards[r->a];
        if (r->rgba && !c->poster && c->asked) c->poster = r_tex(r->rgba, r->w, r->h);
        else if (!r->rgba) c->failed = 1;
        keep_posters();
        return;
    }
    int focus = P.focus, times = G.times, page = r->tag == TAG_TITLES && catalogue_asked(r);
    catalogue_take(r);
    follow();
    if (G.times != times && G.open == LIST) { /* the focus stays where it was, whatever title comes there */
        P.focus = focus;
        P.y = (float)(focus / ACROSS);
    }
    if (!page) return;
    if (P.focus >= G.n) P.focus = G.n ? G.n - 1 : 0; /* the last one was taken out */
    if (G.more && !G.failed && G.n < 3 * ACROSS) catalogue_more(); /* its pages are small, or the search goes on in another place */
    if (P.found && G.n) P.area = CARDS;
    if (G.n || !G.asked) P.found = 0;
    keep_posters();
}

int grid_tick(Uint32 now)
{
    if (P.tv && U.finger && !SDL_IsTextInputActive()) tv_keyboard(0); /* it was put away by its own button */
    if (!catalogue_tick(now)) return 0;
    follow();
    return 1;
}

/* Where the open list begins: under its filter, within the screen. */
static float list_x(void) { return fmaxf(LEFT, fminf(P.pill_x[P.pill], W - 48 - LIST_W)); }

static void choose(void)
{
    P.list = 0;
    filter_choose(P.pill, P.option);
    follow();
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
    else s = G.open == NAMING && i == READY ? T("Готово") : T(others[i - 10]), col = from[i - 10], span = from[i - 9] - col;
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

void grid_type(const char *s) { catalogue_type(s); }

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
    if (G.open == NAMING && P.key_row == 3 && P.key_i == READY) {
        catalogue_create();
        return;
    }
    if (G.open == NAMING && P.key_row < 3 && G.q[0]) s = small(s);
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
    if (G.n) P.area = CARDS;
}

const Item *grid_item(void) { return G.open && G.open != CHANNELS && P.area == CARDS && !P.list && !P.tv && P.focus < G.n ? &G.items[P.focus] : NULL; }

void grid_channel_stays(void) { if (G.open == CHANNELS && P.focus < G.n) settings_channel(-G.items[P.focus].id); }

void grid_choose(int k)
{
    P.focus = k; /* the channels go on from it */
    catalogue_choose(k);
}

void grid_next_channel(int way)
{
    if (G.open != CHANNELS || !G.n) return;
    P.focus = (P.focus + way + G.n) % G.n;
    catalogue_choose(P.focus);
}

static int card_key(SDL_Keycode k)
{
    int to = P.focus, row = P.focus / ACROSS, col = P.focus % ACROSS;
    if (k == SDLK_RETURN) {
        if (G.n) catalogue_choose(P.focus);
        else if (G.failed) catalogue_more();
        return 1;
    }
    if (k == SDLK_UP && !row) {
        if (G.open == CHANNELS) return 0;
        if (G.open != LIST) P.area = G.open == SEARCH ? KEYS : BAR;
        return 1;
    }
    if (k == SDLK_LEFT && col) to--;
    if (k == SDLK_RIGHT && col < ACROSS - 1) to++;
    if (k == SDLK_UP) to -= ACROSS;
    if (k == SDLK_DOWN && row < (G.n - 1) / ACROSS) to = to + ACROSS < G.n ? to + ACROSS : G.n - 1;
    if (to >= G.n || to == P.focus) return 1;
    P.focus = to;
    if (G.more && !G.asked && G.n - to < 4 * ACROSS) catalogue_more();
    keep_posters();
    return 1;
}

int grid_key(SDL_Keycode k)
{
    if (P.tv) { /* a key that reaches the app while it's up closes it; OK goes on to what was found */
        tv_keyboard(0);
        P.found = k == SDLK_RETURN && G.open == SEARCH;
        if (G.open == NAMING) P.key_row = 3, P.key_i = READY;
        if (G.open == NAMING && U.finger && k == SDLK_RETURN) catalogue_create();
        if (P.found && !G.typed) to_cards();
        return 1;
    }
    P.found = 0;
    if (P.list) {
        if (k == SDLK_RETURN) choose();
        else if (k == SDLK_ESCAPE || k == SDLK_LEFT) P.list = 0;
        else strip_move(filter_options(P.pill), &P.option, &P.first, LIST_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
        return 1;
    }
    if (k == SDLK_ESCAPE) {
        if (G.open != SEARCH || P.area == KEYS || U.finger) return 0;
        P.area = KEYS;
        P.focus = 0;
        keep_posters();
        return 1;
    }
    if (P.area == CARDS) {
        return card_key(k);
    } else if (P.area == BAR) {
        if (k == SDLK_LEFT && P.pill) P.pill -= filter_there(P.pill - 1) ? 1 : 2;
        if (k == SDLK_RIGHT && P.pill < FILTERS - 1) P.pill += filter_there(P.pill + 1) ? 1 : 2;
        if (k == SDLK_DOWN) P.area = CARDS;
        if (k == SDLK_RETURN) {
            P.list = 1;
            P.option = filter_now(P.pill);
            P.first = P.option > LIST_SEEN / 2 ? P.option - LIST_SEEN / 2 : 0;
            int most = filter_options(P.pill) - LIST_SEEN;
            if (P.first > most) P.first = most > 0 ? most : 0;
        }
    } else {
        if (k == SDLK_RETURN) type_key();
        if (k == SDLK_LEFT) P.key_i = P.key_i ? P.key_i - 1 : keys_in(P.key_row) - 1;
        if (k == SDLK_RIGHT) P.key_i = (P.key_i + 1) % keys_in(P.key_row);
        if (k == SDLK_UP && !P.key_row) return G.open == NAMING;
        if (k == SDLK_UP) key_row(P.key_row - 1);
        else if (k == SDLK_DOWN && P.key_row < KEY_ROWS - 1) key_row(P.key_row + 1);
        else if (k == SDLK_DOWN) to_cards();
    }
    return 1;
}

/* With fingers there's a field to type into, not the letters. */
static int field(void) { return U.finger && G.open == SEARCH; }
/* How much lower the posters begin than in a catalogue. */
static float lowered(void) { return field() ? 60 : (1 - P.down) * KEYS_TALL + (G.open == CATALOGUE ? BAR_LOW : 0); }

int grid_drag(const Drag *d)
{
    if (P.list) {
        if (d->tall && !d->end) roll(&P.first, &P.option, filter_options(P.pill), LIST_SEEN, -d->by / LIST_ROW);
        return 1;
    }
    if (TALL && G.open == CATALOGUE && !d->tall && d->y < 120 + BAR_LOW) {
        if (!d->end) P.bar_x -= d->by;
        return 1;
    }
    if (!d->tall || !G.n) return 0;
    int was = P.top;
    P.top = drag(&P.y, &P.yv, -d->by / ROW_H, d->end, (G.n - 1) / ACROSS);
    if (P.top == was) return 1;
    P.focus = P.top * ACROSS;
    P.area = CARDS;
    if (G.more && !G.asked && G.n - P.focus < 6 * ACROSS) catalogue_more();
    keep_posters();
    return 1;
}

/* The window for a new folder's name: high enough to stay clear of the keyboard. */
enum { ASK_H = 292, ASK_FIELD = 84, ASK_BUTTONS = 196 }; /* from its top */
#define ASK_W FIT(620)
#define ASK_X ((W - ASK_W) / 2)
#define ASK_Y (TALL ? 190 : DOWN < 0 ? 28 : 150)

static void point_ask(int x, int y)
{
    x -= ASK_X, y -= ASK_Y;
    if (x < 0 || x >= ASK_W || y < 0 || y >= ASK_H || (y >= ASK_BUTTONS && x < ASK_W / 2)) {
        grid_close();
    } else if (y >= ASK_BUTTONS) {
        if (!catalogue_named()) return;
        tv_keyboard(0);
        catalogue_create();
    } else if (y >= ASK_FIELD && y < ASK_FIELD + FIELD_H) {
        if (G.q[0] && x > ASK_W - 100) grid_type("");
        tv_keyboard(1);
    }
}

int grid_point(int x, int y)
{
    if (grid_asks_name()) {
        point_ask(x, y);
        return 0;
    }
    if (P.list) {
        int k = P.first + (y - (LIST_Y + BAR_LOW) - 14) / LIST_ROW;
        if (x < list_x() || x > list_x() + LIST_W || y < (LIST_Y + BAR_LOW) + 14 || k >= filter_options(P.pill) || k >= P.first + LIST_SEEN) {
            if (U.finger) P.list = 0;
            return 0;
        }
        P.option = k;
        return 1;
    }
    if (G.open == CATALOGUE && y >= 40 + BAR_LOW && y < 120 + BAR_LOW) {
        for (int i = 0; i < FILTERS; i++) {
            if (x < P.pill_x[i] || x >= P.pill_x[i + 1]) continue;
            P.area = BAR;
            P.pill = i;
            return 1;
        }
        return 0;
    }
    if (field() && y >= FIELD_Y && y < FIELD_Y + FIELD_H && x >= LEFT && x < LEFT + FIELD_W) {
        if (G.q[0] && x > LEFT + FIELD_W - 90) grid_type("");
        tv_keyboard(1);
        return 0;
    }
    int top = CARDS_Y + (field() ? 60 : P.area == KEYS ? KEYS_TALL : G.open == CATALOGUE ? BAR_LOW : 0);
    if (!field() && P.area == KEYS && y >= KEYS_Y && y < KEYS_Y + KEY_ROWS * KEY_H) {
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
    if (!G.n && G.failed && G.open != SEARCH && y >= top) return P.area = CARDS, 1; /* once more */
    if (y < top || x < LEFT) return 0;
    int row = (y - top) / ROW_H, col = (x - LEFT) / STEP, k = ((U.finger ? P.top : P.focus / ACROSS) + row) * ACROSS + col;
    if (col >= ACROSS || (x - LEFT) % STEP > WIDE || (y - top) % ROW_H > HIGH || k >= G.n) return 0;
    /* only the row at the top takes the focus at once: another would come up under the pointer */
    if (row && !U.finger) return 0;
    P.area = CARDS;
    P.focus = k;
    return 1;
}

/* ---- drawing ---- */

void grid_update(float dt)
{
    static int across;
    if (!U.finger || across != ACROSS) P.top = P.focus / ACROSS; /* (the phone was turned) */
    across = ACROSS;
    spring(&P.y, &P.yv, (float)P.top, 0.45f, 1, dt);
    spring(&P.down, &P.downv, P.area != KEYS, 0.45f, 1, dt);
    fade(&P.list_in, (float)P.list, 0.12f, dt);
    for (int i = 0; i < G.n; i++) {
        Card *c = &P.cards[i];
        int on = i == P.focus && P.area == CARDS && !U.finger;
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
        if (!filter_there(i)) continue;
        snprintf(s[i], sizeof s[i], "%s", filter_name(i));
        all += (float)text_w(U.semi, px, s[i]);
        n++;
    }
    /* up to the clock at most: what's around the words gives way */
    float pad = TALL ? 40 : fminf(56, (W - 240 - LEFT - all) / (float)n);
    P.bar_x = TALL ? fmaxf(0, fminf(all + (float)n * pad - ROOM, P.bar_x)) : 0;
    x -= P.bar_x;
    int most = DOWN < 0 && pad < 12 ? (W - 240 - LEFT) / n - 12 : 0; /* a phone has no room for a long genre beside a long country */
    if (most) pad = 12;
    for (int i = 0; i < FILTERS; i++) {
        P.pill_x[i] = x;
        if (filter_there(i)) {
            int own = text_w(U.semi, px, s[i]);
            x += (float)(most && own > most ? most : own) + pad;
        }
    }
    P.pill_x[FILTERS] = x;
    const float top = 52 + BAR_LOW;
    glass(P.pill_x[0], top, x - P.pill_x[0], 57, 28.5f, 1, 1);
    for (int i = 0; i < FILTERS; i++) {
        if (!filter_there(i)) continue;
        float w = P.pill_x[i + 1] - P.pill_x[i];
        int on = focused && P.area == BAR && i == P.pill && (!U.finger || P.list), set = filter_now(i) != 0;
        if (on) r_shape(P.pill_x[i], top, w, 57, 28.5f, 255, 255, 255, 245, 0, 1, 1);
        else if (set) r_shape(P.pill_x[i] + 4, top + 4, w - 8, 49, 24.5f, 255, 255, 255, 46, 0, 1, 1);
        put_grey(U.semi, px, s[i], P.pill_x[i] + w / 2, top + 28, most, 1, on || set ? 1 : 0.7f, on ? 20 : 255);
    }
    if (TALL) put(U.bold, 32, G.name, NAME_X, 80, W - NAME_X - LEFT, 0, 0.9f);
    else if (text_w(U.bold, 32, G.name) < W - 240 - x) put(U.bold, 32, G.name, W - 48 - 130 - 32, 80, 0, 2, 0.9f);
}

static void draw_list(void)
{
    float a = P.list_in, x = list_x();
    int n = filter_options(P.pill), shown = n < LIST_SEEN ? n : LIST_SEEN;
    if (a <= 0) return;
    r_shape(x, (LIST_Y + BAR_LOW), LIST_W, (float)shown * LIST_ROW + 28, 30, 30, 30, 36, (Uint8)(250 * a), 0, 1, 1);
    for (int k = P.first; k < n && k < P.first + shown; k++) {
        float y = (LIST_Y + BAR_LOW) + 14 + (float)(k - P.first) * LIST_ROW, mid = y + LIST_ROW / 2.0f;
        int on = k == P.option;
        if (on) r_shape(x + 12, y + 2, LIST_W - 24, LIST_ROW - 4, 20, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
        if (k == filter_now(P.pill)) put_grey(U.bold, 26, "✓", x + 40, mid, 0, 1, a, on ? 20 : 255);
        put_grey(U.semi, 27, option_name(P.pill, k), x + 66, mid, LIST_W - 96, 0, a, on ? 20 : 255);
    }
}

static void draw_field(float x, float y, float w, const char *hint)
{
    float mid = y + FIELD_H / 2.0f;
    r_shape(x, y, w, FIELD_H, 28, 255, 255, 255, P.tv ? 56 : 30, 0, 1, 1);
    int n = put(U.semi, 36, G.q[0] ? G.q : hint, x + 32, mid, (int)w - 140, 0, G.q[0] ? 1 : 0.5f);
    if (P.tv) r_shape(x + 32 + (G.q[0] ? (float)n + 5 : -6), mid - 22, 3, 44, 1.5f, 255, 255, 255, 220, 0, 1, 1);
    if (G.q[0]) put(U.semi, 44, "×", x + w - 46, mid - 2, 0, 1, 0.7f);
}

static void draw_ask(void)
{
    float x = ASK_X, y = ASK_Y, half = ASK_W / 2.0f, foot = y + (ASK_BUTTONS + ASK_H) / 2.0f;
    r_fill(0, 0, 0, 150);
    r_shape(x, y, ASK_W, ASK_H, 40, 40, 40, 47, 255, 0, 1, 1);
    put(U.bold, 32, T("Новая папка"), x + half, y + 46, ASK_W - 60, 1, 1);
    draw_field(x + 28, y + ASK_FIELD, ASK_W - 56, T("Название папки"));
    r_shape(x, y + ASK_BUTTONS, ASK_W, 2, 0, 255, 255, 255, 34, 0, 1, 1);
    r_shape(x + half - 1, y + ASK_BUTTONS, 2, ASK_H - ASK_BUTTONS, 0, 255, 255, 255, 34, 0, 1, 1);
    put(U.medium, 32, T("Отмена"), x + half / 2, foot, (int)half - 30, 1, 1);
    if (G.changing) draw_spinner(x + half * 1.5f, foot, 22, 1);
    else put(U.bold, 32, T("Создать"), x + half * 1.5f, foot, (int)half - 30, 1, catalogue_named() ? 1 : 0.35f);
}

static void draw_keyboard(int focused, float a, float up)
{
    float x, w;
    int n = put(U.bold, 44, G.q[0] ? G.q : G.open == NAMING ? T("Название папки") : T("Название фильма или сериала"), LEFT, 172 - up, 1700, 0, a * (G.q[0] ? 1 : 0.4f));
    if (G.q[0]) r_shape(LEFT + (float)n + 6, 150 - up, 3, 44, 1.5f, 255, 255, 255, (Uint8)(200 * a), 0, 1, 1);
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
    const Item *it = &G.items[P.focus];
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
    float x = LEFT + (float)(i % ACROSS) * STEP, grow = 1 + 0.12f * c->s, w = WIDE * grow, h = HIGH * grow;
    x -= (w - WIDE) / 2;
    y -= (h - HIGH) / 2;
    if (c->s > 0.01f) r_shadow_under(x, y, w, h, 16 * grow, 44, 20, 0.55f * c->s * a);
    r_shape(x, y, w, h, 16 * grow, 48, 48, 58, (Uint8)(255 * a), 0, 1, 1);
    if (c->poster) {
        float fit = LOGO * grow / fmaxf((float)c->poster->w, (float)c->poster->h), lw = c->poster->w * fit, lh = c->poster->h * fit;
        r_image(c->poster, x + (w - lw) / 2, y + 30 * grow + (LOGO * grow - lh) / 2, lw, lh, 255, 255, 255, (Uint8)(255 * a * c->in), 0);
    }
    put_lines(U.semi, 23, G.items[i].title, x + 16, y + (HIGH - 100) * grow, WIDE - 28, 3, 30, a, 0);
    if (c->s > 0.01f) {
        r_sheen(x, y, w, h, 16 * grow, -0.6f, -0.8f, c->s * a);
        r_rim(x, y, w, h, 16 * grow, 2, (Uint8)(190 * c->s * a), -0.6f, -0.8f);
    }
}

void grid_draw(int focused)
{
    if (grid_asks_name()) {
        draw_ask();
        return;
    }
    float lower = lowered();
    for (int pass = 0; pass < 2; pass++) { /* the focused card over its neighbours */
        for (int i = pass ? P.focus : 0; i < (pass ? P.focus + 1 : G.n) && i < G.n; i++) {
            float d = (float)(i / ACROSS) - P.y, y = CARDS_Y + lower + d * ROW_H, a = d < 0 ? 1 + d * 2.2f : 1;
            Card *c = &P.cards[i];
            if (a <= 0 || y > H || (!pass && i == P.focus)) continue;
            if (G.open == CHANNELS) {
                draw_channel(i, y, a);
                continue;
            }
            draw_picture(c->poster, c->failed || !G.items[i].poster[0] ? G.items[i].title : NULL, LEFT + (float)(i % ACROSS) * STEP, y, WIDE, HIGH, 0.12f, c->s, c->in, a);
        }
    }
    part("posters");
    if (G.open == CATALOGUE) draw_bar(focused);
    else if (G.open == LIST) put(U.bold, 38, G.name, NAME_X, 80, TALL ? W - NAME_X - LEFT : catalogue_folder() ? 900 : W - 420, 0, 1);
    else if (field()) draw_field(LEFT, FIELD_Y, FIELD_W, T("Название фильма или сериала"));
    else if (P.down < 0.99f) draw_keyboard(focused, 1 - P.down, P.down * 200);
    if (G.open == NAMING) put(U.bold, 38, T("Новая папка закладок"), NAME_X, 80, TALL ? W - NAME_X - LEFT : W - 420, 0, 1);
    if (catalogue_folder() && G.n && !U.finger) put(U.medium, 26, T("Красная кнопка уберёт название из папки"), W - 240, 80, 0, 2, 0.6f);
    part("over the posters");
    float middle = (CARDS_Y + lower + H) / 2;
    if (G.n) {
        if (P.area != KEYS && !U.finger) draw_info(INFO_Y + lower);
    } else if (G.asked || G.changing) {
        draw_spinner(W / 2.0f, middle, 34, 1);
    } else if (G.failed) {
        put_middle(U.medium, 32, G.open != SEARCH ? named(U.touch ? "%s не ответил. Коснись экрана, чтобы попробовать ещё раз." : "%s не ответил. Нажми OK, чтобы попробовать ещё раз.") : named("%s не ответил. Измени запрос, чтобы попробовать ещё раз."), middle, 0, 0.8f);
    } else if (G.open == NAMING) {
        put_middle(U.medium, 32, T("Набери название и нажми «Готово»"), middle, 0, 0.5f);
    } else if (G.open != SEARCH || G.looked_for) {
        put_middle(U.medium, 32, G.open == LIST ? T("Здесь пока пусто") : T("Ничего не нашлось"), middle, 0, 0.7f);
    } else {
        put_middle(U.medium, 32, T("Начни вводить название, хватит двух букв"), middle, 0, 0.5f);
    }
    if (G.open == CATALOGUE) draw_list();
}
