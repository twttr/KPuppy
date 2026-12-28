/* KPuppy: the window, the keys, the menu, signing in, and the picture behind it all.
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
#include "home.h"
#include "cinema.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "player.h"
#include "settings_screen.h"
#include "settings.h"
#include "title.h"
#include "ui.h"
#include "video.h"
#include "words.h"

enum { TAG_PICTURE = 1, TAG_CODE, TAG_POLL, TAG_NOTIFY }; /* (home.h, player.h and title.h have their own) */

/* The menu. */
static const struct { const char *name; int rows; } parts[] = {
    { "Поиск", NO_ROWS }, { "Главная", HOME_ROWS }, { "Фильмы", MOVIE_ROWS }, { "Сериалы", SERIAL_ROWS }, { "Ещё", MORE_ROWS },
    { "Эфир", NO_ROWS }, { "Моё", MY_ROWS }, { "Настройки", NO_ROWS }, { "", NO_ROWS },
};
enum { PARTS = sizeof parts / sizeof *parts, SEARCH_PART = 0, HOME_PART = 1, LIVE_PART = 5, MY_PART = 6, SETTINGS_PART = 7, OTHER_PART = 8 }; /* the last leads to the other cinema */
static const int icons[PARTS] = { ICON_SEARCH, ICON_HOME, ICON_FILM, ICON_RECENTS, ICON_TILES, ICON_TV, ICON_PERSON, ICON_SETTINGS, ICON_GLOBE };
/* On a phone the menu is a bar at the foot: these, and "more", which opens a list of the others over it. */
static const int tabs[] = { HOME_PART, 2, 3, SEARCH_PART }, others[] = { MY_PART, LIVE_PART, 4, SETTINGS_PART, OTHER_PART };
enum { TABS = sizeof tabs / sizeof *tabs, OTHERS = sizeof others / sizeof *others };
typedef enum { LOGIN, LOADING, HOME, GRID, SETTINGS, TITLE, PLAYER } Screen;

static struct {
    SDL_Window *win;
    Tex *glow;
    Screen screen;
    int part, menu, pill;     /* the part that's open; whether the menu has the focus, and on which of the parts */
    float pill_x[PARTS + 1];  /* where the menu's words lie */
    int touched;              /* a key or the pointer has been there since the part was opened */
    Uint32 ok_at;             /* OK went down on a card, and hasn't come up; 0: it isn't down */
    Uint32 ok_seen;           /* the last sign of it from the remote, the first or a repeat */
    int ok_done;              /* it was held long enough, and what follows of it means nothing */
    Tex *pic, *pic_old;       /* the picture behind everything, and the one it covers */
    int pic_soft, pic_old_soft, pic_id, pic_asked, pic_stood_in;
    float pic_in;
    int side, wide, high; /* as SDL counts: what's left free at the left and at the right, or upright at the top; how wide and high what's drawn is */
    int more; /* a phone's list of the other parts is open */
    float more_in;
    int fits; /* the view the size was found for; -1: to be found anew */
    int pressed, pressed_x, pressed_y; /* a finger rests there */
    Uint32 pressed_at;
    int hidden, dirty, diagnostics;
    /* signing in */
    int code_shown, code_failed;
    Uint32 poll_at;
    char message[220];
    Uint32 message_until;
} S;

static int has_part(int i) { return (i != LIVE_PART && i != MY_PART) || cinema->list_address(&(List){ i == MY_PART ? KP_HISTORY : KP_CHANNELS }, 0); }

static const char *part_name(int i)
{
    static char s[60];
    if (i != OTHER_PART) return T(parts[i].name);
    snprintf(s, sizeof s, "↔ %s", T(other_cinema()->name));
    return s;
}

/* What the screen is about. */
static const Item *about(void)
{
    const Item *it = title_item();
    return it ? it : home_item();
}

void message(const char *s, Uint32 ms)
{
    snprintf(S.message, sizeof S.message, "%s", s);
    S.message_until = SDL_GetTicks() + ms;
    S.dirty = 1;
}

/* The rows' screen opens once those it starts with are known. */
static void first_screen(void)
{
    if (S.screen != LOADING) return;
    int known = home_known();
    if (known > 0) S.screen = HOME;
    else if (known) message(known == -2 ? T("Здесь пока пусто") : named(U.touch ? "%s не отвечает. Коснись экрана, чтобы попробовать ещё раз." : "%s не отвечает. Нажми OK, чтобы попробовать ещё раз."), 7 * 86400000);
}

static void to_other_cinema(void);

/* Opens a part of the menu, or asks for the same one anew. */
static void open_part(int part)
{
    if (part == OTHER_PART) {
        to_other_cinema();
        return;
    }
    S.part = S.pill = part;
    S.menu = S.more = 0;
    S.message[0] = 0;
    title_close();
    grid_close();
    home_open(parts[part].rows, T(parts[part].name));
    if (part == SEARCH_PART || part == LIVE_PART) {
        S.screen = GRID;
        if (part == SEARCH_PART) grid_search();
        else grid_channels();
    } else if (part == SETTINGS_PART) {
        S.screen = SETTINGS;
        settings_open();
    } else {
        S.touched = 0;
        S.screen = LOADING;
        first_screen();
    }
}

static void ask_code(void);

/* What this device is called among the account's: "LG webOS TV", "webOS 05.30.25", "KPuppy 1.0.0". */
static void tell_name(void)
{
    char version[60];
    platform_version(version, sizeof version);
    if (cinema->tell_name) cinema->tell_name(version, TAG_NOTIFY, 0, 0);
}

void sign_out(void)
{
    cinema->sign_out();
    job_call(cinema->leave, NULL, TAG_NOTIFY, 0);
    disk_clear(); /* it's of the account that was here */
    ask_code();
}

static void enter(void)
{
    if (cinema->signed_in()) {
        tell_name(); /* each time, as the version may be a new one */
        settings_remind();
        open_part(HOME_PART);
    } else ask_code();
}

static void to_other_cinema(void)
{
    cinema = other_cinema();
    say("cinema: %s", cinema->name);
    settings_save();
    S.pic_asked = S.pic_stood_in = 0;
    S.poll_at = 0;
    home_forget();
    S.message[0] = 0;
    enter();
}

static void ask_code(void)
{
    home_forget();
    S.menu = 0;
    title_close();
    grid_close();
    S.screen = LOGIN;
    S.code_shown = S.code_failed = 0;
    S.poll_at = 0;
    job_call(cinema->ask_code, NULL, TAG_CODE, 0);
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
    return it && it->id != S.pic_id && now - focus_moved > 400;
}

/* 0 to 1 with no visible edge where it begins or ends. */
static float soft_step(float t)
{
    t = fmaxf(0, fminf(1, t));
    return t * t * (3 - 2 * t);
}

/* The picture behind everything: it goes to the screen's edges, under the camera too. */
#define PIC_W (W + 2 * U.side)
#define PIC_H (TALL ? W * 4 / 5 + U.over : H)

/* How much of the picture is kept at a place in it: less where the words go, from the left, the foot and the top. */
static float kept(float x, float y)
{
    if (TALL) return 0.75f * (1 - soft_step((y - 0.3f * PIC_H) / (0.7f * PIC_H))) * (1 - 0.4f * soft_step(1 - y / 200)); /* it ends before the screen does */
    return (1 - 0.9f * soft_step(1 - x / 1750)) * (1 - 0.82f * soft_step((y - 330) / (H - 330))) * (1 - 0.4f * soft_step(1 - y / 200));
}

/* The same as a layer of black, for a card's poster, which is on the GPU already. */
static const Tex *veil(void)
{
    static Tex *both[2];
    static unsigned char px[96 * 54 * 4];
    Tex **t = &both[TALL];
    if (*t) return *t;
    float sx = TALL ? PIC_W / 96.0f : 20, sy = TALL ? PIC_H / 54.0f : 20;
    for (int y = 0; y < 54; y++)
        for (int x = 0; x < 96; x++) px[(y * 96 + x) * 4 + 3] = (unsigned char)(255 * (1 - kept((x + 0.5f) * sx, (y + 0.5f) * sy)) + 0.5f);
    return *t = r_tex(px, 96, 54);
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

/* Once the focus rests, its picture: the wide frame, else the poster, blurred. */
static void want_picture(Uint32 now)
{
    const Item *it = about();
    if (!it || (S.screen != HOME && S.screen != TITLE) || now - focus_moved < 280) return;
    if (S.pic_asked > 0 && S.pic_asked != it->id && job_drop(TAG_PICTURE, S.pic_asked, 0)) S.pic_asked = 0; /* passed by before its turn came */
    Tex *card = title_item() ? NULL : home_poster();
    if (card && it->id != S.pic_id) show_picture(r_tex_bake(card, veil(), 480, TALL ? 480 * PIC_H / PIC_W : 270), 1, it->id); /* till the wide one is here */
    if (picture_late(now)) {
        if (S.pic && S.pic_in > 0) S.dirty = 1;
        if (it->poster[0] && S.pic_stood_in != it->id) { /* the poster, blurred, till the wide one is here */
            S.pic_stood_in = it->id;
            job_image(it->poster, TAG_PICTURE, it->id, 1, 480, 270, 1);
        }
    } else S.pic_stood_in = 0;
    if (it->id < 0) return;
    if (!it->detailed && (!it->wide[0] || !it->plot)) {
        if (S.screen == HOME && home_details()) S.dirty = 1; /* (a title's page asks by itself) */
    } else if ((S.pic_id != it->id || (S.pic_soft && it->wide[0])) && S.pic_asked != it->id) {
        const char *url = it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster;
        S.pic_asked = it->id;
        if (*url) job_image(url, TAG_PICTURE, it->id, !it->wide[0], it->wide[0] ? 1280 : 480, it->wide[0] ? 720 : 270, 1);
        else no_picture(it->id);
    }
}

/* The screen that's under a film, or left by a title's page. */
static Screen under(void) { return title_item() ? TITLE : grid_is_open() ? GRID : HOME; }

/* ---- playing (player.c) ---- */

void player_screen(int on, int told)
{
    S.screen = on ? PLAYER : under();
    if (!on && !told) title_refresh(); /* (else once the cinema has it) */
    S.dirty = 1;
}

/* ---- answers ---- */

static void take(Result *r)
{
    S.dirty = 1;
    /* what the cinema left behind answers is of no use, but for the places that are being saved */
    if (r->from != cinema && !(r->tag >= TAG_PLAYER && r->tag < TAG_GRID)) return;
    if (r->status == 401 && (rows_asked(r) || player_mine(r) || title_asked(r) || grid_asked(r) || (S.screen == SETTINGS && r->tag >= TAG_SETTINGS && r->tag < TAG_TITLE))) {
        cinema->sign_out();
        player_forget();
        player_leave();
        disk_clear();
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
    if (r->tag >= TAG_HOME) {
        home_take(r, S.touched);
        first_screen();
        return;
    }
    switch (r->tag) {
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
    case TAG_CODE:
        S.code_shown = r->status == 200 && r->body;
        if (S.code_shown) memcpy(&kp_code, r->body, sizeof kp_code);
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
    float s = fmaxf((float)PIC_W / r->w, (float)PIC_H / r->h); /* where r_cover() puts it */
    float x0 = (r->w - PIC_W / s) / 2, y0 = (r->h - PIC_H / s) / 4;
    float *left = malloc((size_t)r->w * sizeof *left);
    if (!left) return;
    for (int x = 0; x < r->w; x++) left[x] = kept((x - x0) * s, 200) / kept(PIC_W, 200);
    for (int y = 0; y < r->h; y++) {
        float keep = kept(PIC_W, (y - y0) * s);
        unsigned char *p = r->rgba + (size_t)y * r->w * 4;
        for (int x = 0; x < r->w; x++, p += 4)
            for (int k = 0; k < 3; k++) p[k] = (unsigned char)(p[k] * keep * left[x] + (TALL ? (1 - keep) * (k == 2 ? 15 : 12) : 0) + 0.5f);
    }
    free(left);
}

/* What glass refracts, and what's shown of a blurred picture. */
static void draw_behind(float in)
{
    int plain = S.screen == LOGIN || S.screen == SETTINGS || (S.screen == GRID && !grid_asks_name());
    if (!S.pic || plain || TALL || (!S.pic_old && in < 1)) r_fill(12, 12, 15, 255);
    if (plain || !S.pic) {
        r_image(S.glow, -500, -700, 1700, 1500, 176, 34, 46, 120, 0);
        r_image(S.glow, TALL ? -100 : 900, TALL ? H - 1000 : 300, 1500, 1300, 40, 60, 150, 110, 0);
    }
    if (plain) return;
    if (S.pic_old) r_cover_shaded(S.pic_old, -U.side, -U.over, PIC_W, PIC_H, 255, 255);
    if (S.pic) r_cover_shaded(S.pic, -U.side, -U.over, PIC_W, PIC_H, 255, (Uint8)(255 * in));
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
    if (S.pic_old && !S.pic_old_soft) r_cover_shaded(S.pic_old, -U.side, -U.over, PIC_W, PIC_H, lit, 255);
    if (!S.pic_old) r_cover_shaded(S.pic, -U.side, -U.over, PIC_W, PIC_H, lit, (Uint8)(255 * S.pic_in)); /* over the same dark as in the backdrop */
    else if (!S.pic_soft) r_cover_shaded(S.pic, -U.side, -U.over, PIC_W, PIC_H, lit, S.pic_old_soft ? 255 : (Uint8)(255 * S.pic_in));
    r_backdrop_image(1, (Uint8)(255 * blurred), dim);
}

static void draw_clock(void)
{
    if (TALL) return; /* there's no room */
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
    const float pad = 56;
    for (int i = 0; i < PARTS; i++) S.pill_x[i] = x, x += has_part(i) ? (float)text_w(U.semi, 28, part_name(i)) + pad : 0;
    S.pill_x[PARTS] = x;
    glass(S.pill_x[0], 52, x - S.pill_x[0], 57, 28.5f, 1, 1);
    for (int i = 0; i < PARTS; i++) {
        float w = S.pill_x[i + 1] - S.pill_x[i];
        if (!has_part(i)) continue;
        int on = S.menu && i == S.pill;
        if (on) r_shape(S.pill_x[i], 52, w, 57, 28.5f, 255, 255, 255, 245, 0, 1, 1);
        else if (i == S.part) r_shape(S.pill_x[i] + 4, 56, w - 8, 49, 24.5f, 255, 255, 255, 46, 0, 1, 1);
        put_grey(U.semi, 28, part_name(i), S.pill_x[i] + w / 2, 80, 0, 1, on || i == S.part ? 1 : 0.7f, on ? 20 : 255);
    }
}

/* ---- a phone's menu ---- */

enum { MORE_W = 420 };
#define TAB_WIDE (TALL ? (W - 64) / (TABS + 1) : 190)
#define TABS_X ((W - (TABS + 1) * TAB_WIDE) / 2)
#define MORE_ROW (TALL ? 84 : 72)
#define MORE_X (TABS_X + (TABS + 1) * TAB_WIDE - MORE_W)

static int has_tabs(void) { return PHONE && (S.screen == HOME || S.screen == SETTINGS || S.screen == LOADING || (S.screen == GRID && (grid_is_part() || grid_asks_name()))); }
static int is_other(int part) { for (int i = 0; i < OTHERS; i++) if (others[i] == part) return 1; return 0; }
static int more_open(void) { return S.more || (S.menu && !U.finger && is_other(S.pill)); }
static int more_rows(void) { int n = 0; for (int i = 0; i < OTHERS; i++) n += has_part(others[i]); return n; }
static int more_y(void) { return TABS_Y - 14 - more_rows() * MORE_ROW - 24; }

/* The part of the menu under a finger: -1: none, PARTS: "more". */
static int tab_under(int x, int y)
{
    if (y >= TABS_Y && x >= TABS_X && x < TABS_X + (TABS + 1) * TAB_WIDE) {
        int i = (x - TABS_X) / TAB_WIDE;
        return i < TABS ? tabs[i] : PARTS;
    }
    if (!more_open() || x < MORE_X || x >= MORE_X + MORE_W || y < more_y() + 12) return -1;
    int k = (y - more_y() - 12) / MORE_ROW;
    for (int i = 0; i < OTHERS; i++) if (has_part(others[i]) && !k--) return others[i];
    return -1;
}

static void draw_icon(int kind, float x, float y, float size, int grey, float alpha)
{
    static Tex *made[ICON_COUNT];
    if (!made[kind]) made[kind] = gfx_icon(kind, 96);
    if (made[kind]) r_image(made[kind], x - size / 2, y - size / 2, size, size, (Uint8)grey, (Uint8)grey, (Uint8)grey, (Uint8)(255 * alpha), 0);
}

static void draw_tabs(void)
{
    float a = S.more_in, y = (float)more_y();
    int on = S.menu && !U.finger, now = on ? S.pill : S.part;
    if (S.screen == SETTINGS || (S.screen == GRID && grid_is_part())) put(U.bold, 44, part_name(S.part), LEFT, 80, 0, 0, 1);
    static Tex *dark; /* what's under the bar is dimmed */
    if (!dark) dark = gfx_gradient(1, 0, 0.9f);
    r_image(dark, (float)-U.side, (float)TABS_Y - 50, PIC_W, (float)(H - TABS_Y + 50), 255, 255, 255, 255, 0);
    if (a > 0) {
        r_shape(MORE_X, y, MORE_W, (float)(more_rows() * MORE_ROW + 24), 40, 34, 34, 40, (Uint8)(252 * a), 0, 1, 1);
        y += 12;
        for (int i = 0; i < OTHERS; i++) {
            int part = others[i], lit = on && part == S.pill;
            if (!has_part(part)) continue;
            if (part == now) r_shape(MORE_X + 12, y + 2, MORE_W - 24, MORE_ROW - 4, 28, 255, 255, 255, (Uint8)((lit ? 245 : 40) * a), 0, 1, 1);
            draw_icon(icons[part], MORE_X + 56, y + MORE_ROW / 2.0f, 42, lit ? 20 : 255, a);
            put_grey(U.semi, 28, part == 4 ? T("Другие разделы") : part == OTHER_PART ? T(other_cinema()->name) : part_name(part), MORE_X + 98, y + MORE_ROW / 2.0f, MORE_W - 120, 0, a, lit ? 20 : 255);
            y += MORE_ROW;
        }
    }
    y = (float)TABS_Y;
    r_shape(TABS_X, y, (TABS + 1) * TAB_WIDE, TABS_H, TABS_H / 2.0f, 34, 34, 40, 246, 0, 1, 1);
    for (int i = 0; i <= TABS; i++) {
        int open = i < TABS ? tabs[i] == now && !S.more : S.more || is_other(now), lit = on && open;
        float x = (float)(TABS_X + i * TAB_WIDE), mid = x + TAB_WIDE / 2.0f, bright = open ? 1 : 0.7f;
        const char *name = i < TABS ? part_name(tabs[i]) : T("Ещё");
        int kind = i < TABS ? icons[tabs[i]] : ICON_MORE;
        if (open) r_shape(x + 6, y + 6, TAB_WIDE - 12, TABS_H - 12, TABS_H / 2.0f - 6, 255, 255, 255, lit ? 245 : 46, 0, 1, 1);
        if (TALL) {
            draw_icon(kind, mid, y + 38, 48, lit ? 20 : 255, bright);
            put_grey(U.semi, 19, name, mid, y + 77, TAB_WIDE - 8, 1, bright, lit ? 20 : 255);
        } else {
            float left = mid - ((float)text_w(U.semi, 24, name) + 50) / 2;
            draw_icon(kind, left + 20, y + TABS_H / 2.0f, 40, lit ? 20 : 255, bright);
            put_grey(U.semi, 24, name, left + 50, y + TABS_H / 2.0f, 0, 0, bright, lit ? 20 : 255);
        }
    }
}

/* The cinemas at the top of the sign-in, side by side: the one at x, or NULL. */
enum { TAB_W = 300, TAB_H = 72 };
#define LOWER (DOWN < 0 ? -125 : TALL ? DOWN / 2 : DOWN)
#define TAB_Y (150 + LOWER) /* (what's here is in the middle then) */
static const Cinema *const cinemas[] = { &kinopub, &vokino };

static const Cinema *tab_at(int x, int y)
{
    if (y < TAB_Y || y >= TAB_Y + TAB_H || x < W / 2 - TAB_W || x >= W / 2 + TAB_W) return NULL;
    return cinemas[x >= W / 2];
}

static int sign_in_to(const Cinema *c)
{
    if (c && c != cinema) to_other_cinema();
    return 1;
}

static void draw_login(void)
{
    if (DOWN >= 0) put(U.medium, 32, T("Выбери кинотеатр"), W / 2.0f, 105 + LOWER, 0, 1, 0.75f);
    glass(W / 2.0f - TAB_W, TAB_Y, 2 * TAB_W, TAB_H, TAB_H / 2.0f, 1, 1);
    for (int i = 0; i < 2; i++) {
        float x = W / 2.0f - TAB_W * (1 - i);
        int on = cinemas[i] == cinema;
        if (on) r_shape(x, TAB_Y, TAB_W, TAB_H, TAB_H / 2.0f, 255, 255, 255, 245, 0, 1, 1);
        put_grey(U.semi, 30, T(cinemas[i]->name), x + TAB_W / 2.0f, TAB_Y + TAB_H / 2.0f, 0, 1, on ? 1 : 0.8f, on ? 20 : 255);
    }
    put(U.bold, px_for(U.bold, 60, named("Вход в %s"), ROOM), named("Вход в %s"), W / 2.0f, 325 + LOWER, 0, 1, 1);
    if (S.code_failed) {
        put_middle(U.medium, 32, named("%s не отвечает. Пробую ещё раз."), 580 + LOWER, 0, 0.8f);
        return;
    }
    if (!S.code_shown) {
        draw_spinner(W / 2.0f, 600 + LOWER, 30, 1);
        return;
    }
    put(U.medium, 32, T("Открой на телефоне или компьютере"), W / 2.0f, 425 + LOWER, 0, 1, 0.75f);
    put(U.semi, 40, kp_code.address, W / 2.0f, 485 + LOWER, FIT(1600), 1, 1);
    glass(W / 2.0f - FIT(840) / 2.0f, 565 + LOWER, FIT(840), 230, 60, 0.6f, 1);
    put(U.bold, 120, kp_code.user_code, W / 2.0f, 680 + LOWER, FIT(780), 1, 1);
    put_middle(U.medium, 32, T("и введи этот код. Дальше всё произойдёт само."), 875 + LOWER, 0, 0.75f);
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
    U.spin = fmodf(U.spin + dt, 1);
    fade(&S.more_in, more_open(), 0.15f, dt);
    home_update(dt, !S.menu);
    if (S.screen == TITLE || title_menu()) title_update(dt);
    if (S.screen == SETTINGS) settings_update(dt);
    if (S.screen == GRID) grid_update(dt);
    int late = picture_late(now);
    if (late) r_tex_free(&S.pic_old);
    if (S.pic) fade(&S.pic_in, late ? 0 : 1, late ? 0.3f : 0.45f, dt);
    if (S.pic_in >= 1) r_tex_free(&S.pic_old);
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
        int asks = S.screen == GRID && grid_asks_name(); /* over the home screen */
        U.blurred = S.screen == HOME || S.screen == TITLE || asks ? blurred_now() : 0;
        if (S.screen == PLAYER) {
            r_backdrop_image(1, 255, 90);
            player_draw(v);
        } else if (S.screen == HOME || S.screen == TITLE || asks) {
            /* a title's page has more to read over the picture, and more yet further down */
            float shade = S.screen == TITLE ? 0.72f - 0.32f * title_down() : 1;
            draw_behind_words(shade);
            part("behind");
            draw_clock();
            if (S.screen == TITLE) {
                title_draw();
                if (U.finger) draw_back(1);
            } else {
                if (!PHONE) draw_menu();
                part("menu");
                home_draw();
            }
            if (player_asked()) {
                glass(W / 2.0f - 70, 330, 140, 140, 40, 1, 1);
                draw_spinner(W / 2.0f, 400, 34, 1);
            }
        } else {
            r_backdrop_image(0, 255, 0); /* the glows, in one layer */
            part("behind");
            if (S.screen == GRID) grid_draw(!S.menu);
            if (S.screen == GRID && U.finger && !grid_is_part()) draw_back(1);
            if (S.screen != LOGIN) draw_clock();
            if (S.screen != LOGIN && !PHONE && (!grid_is_open() || grid_is_part())) draw_menu();
            if (S.screen == LOGIN) draw_login();
            else if (S.screen == GRID) part("the rest of the catalogue");
            else if (S.screen == SETTINGS) settings_draw(!S.menu);
            else if (!S.message[0]) draw_spinner(W / 2.0f, 540, 34, 1);
        }
    }
    if (has_tabs()) draw_tabs();
    if (S.screen == GRID && grid_asks_name()) grid_draw(1);
    if (title_menu()) title_menu_draw();
    if (S.message[0]) {
        if ((Sint32)(S.message_until - SDL_GetTicks()) <= 0) {
            S.message[0] = 0;
        } else {
            float half = fminf((float)W - 420, (float)text_w(U.semi, 30, S.message)) / 2 + 40;
            float y = title_menu() ? H - 120 : 505; /* (the menu is in the middle) */
            if (TALL) {
                float more = put_middle(U.semi, 28, S.message, 0, 0, 0);
                r_shape(16, y, W - 32, 74 + more, 37, 20, 20, 24, 235, 0, 1, 1);
                put_middle(U.semi, 28, S.message, y + 37, 0, 1);
            } else r_shape(W / 2.0f - half, y, 2 * half, 74, 37, 20, 20, 24, 235, 0, 1, 1);
            if (!TALL) put(U.semi, 30, S.message, W / 2.0f, y + 37, W - 420, 1, 1);
        }
    }
    if (S.diagnostics) draw_diagnostics();
    ui_words_clean();
}

/* ---- keys ---- */

static int is_back(SDL_Keycode k) { return k == SDLK_ESCAPE || k == SDLK_AC_BACK || k == SDLK_BACKSPACE; }

/* LG's SDL puts the scancode where the key's code should be. */
/* A key as the screens know it. The system's own keys come from platform_key() by the names in platform.h; the rest is SDL's, the same everywhere. */
static SDL_Keycode remote_key(SDL_Keycode k)
{
    switch (k = platform_key(k)) {
    case SDLK_KP_ENTER: case SDLK_SELECT: return SDLK_RETURN; /* (the middle of Android's remote) */
    case SDLK_AUDIOREWIND: return SDLK_AUDIOPREV;
    case SDLK_AUDIOFASTFORWARD: return SDLK_AUDIONEXT;
    default: return k;
    }
}

/* While the TV's keyboard is up: 1, if the key is about the text. A letter comes as SDL_TEXTINPUT too. */
static int typing_key(SDL_Keycode k)
{
    int to = remote_key(k), erase = to == SDLK_BACKSPACE;
    if (to == SDLK_CLEAR) { /* its "Clear all" */
        say("the TV's keyboard: cleared");
        grid_type("");
        return 1;
    }
    say("the TV's keyboard: a key%s", erase ? ", backspace" : is_back(to) ? ", back" : to == SDLK_RETURN ? ", return" : "");
    if (erase) grid_type(NULL);
    return erase || !(is_back(to) || to == SDLK_RETURN || to == SDLK_LEFT || to == SDLK_RIGHT || to == SDLK_UP || to == SDLK_DOWN);
}

/* Keys that move a focus: it has to be seen then. */
static int by_keys(SDL_Keycode k) { return k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN || k == SDLK_RETURN; }

/* The title in focus, when OK held on it opens its menu. */
static const Item *to_hold(void)
{
    if (S.menu || S.diagnostics || player_asked() || title_menu()) return NULL;
    const Item *it = S.screen == HOME ? home_item() : S.screen == GRID ? grid_item() : S.screen == TITLE ? title_like() : NULL;
    return it && it->id > 0 ? it : NULL;
}

static int holdable(void) { return to_hold() || (S.screen == TITLE && !S.menu && !S.diagnostics && !player_asked() && title_on_episode()); }

static void hold(void)
{
    const Item *it = to_hold();
    S.ok_at = 0;
    S.dirty = S.touched = 1;
    if (it) title_menu_open(it);
    else title_hold();
    S.message[0] = 0;
}

/* Back on the first screen. 0: the app ends. In the hand Back is a swipe from the screen's edge, made before one thinks: there it takes two. */
static int leave_home(void)
{
    static Uint32 asked;
    if (!U.touch || (asked && SDL_GetTicks() - asked < 3000)) return 0;
    asked = SDL_GetTicks() | 1;
    message(T("Ещё раз «Назад», чтобы выйти"), 3000);
    return 1;
}

/* 0: the app ends. */
static int key(SDL_Keycode sym, int scancode)
{
    SDL_Keycode k = remote_key(sym);
    S.dirty = S.touched = 1;
    if (S.screen == GRID && grid_typing() && typing_key(sym)) return 1;
    if (k == SDLK_y && S.screen == PLAYER && !S.diagnostics) { /* the qualities */
        player_key(k);
        return 1;
    }
    if (k == SDLK_0 || k == SDLK_b || (k == SDLK_y && !(S.screen == TITLE && !S.diagnostics && title_yellow()))) {
        S.diagnostics = !S.diagnostics;
        return 1;
    }
    if (k == SDLK_y) return 1;
    if (S.diagnostics && is_back(k)) {
        S.diagnostics = 0;
        return 1;
    }
    if (S.screen == PLAYER && (k == SDLK_v || k == SDLK_s || player_media_key(k))) {
        player_key(k);
        return 1;
    }
    if (k == SDLK_v) {
        if (S.menu || S.diagnostics || player_asked() || title_menu()) return 1;
        if (S.screen == HOME) home_red();
        if (S.screen == GRID) grid_red();
        return 1;
    }
    if (S.more) { /* a tap has chosen from it, or Back closes it */
        S.more = 0;
        if (is_back(k)) return 1;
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
        if (!title_item()) S.screen = under();
        return 1;
    }
    if (S.screen == LOGIN) {
        if (k == SDLK_LEFT || k == SDLK_RIGHT) sign_in_to(cinemas[k == SDLK_RIGHT]);
        return !is_back(k);
    }
    if (S.menu) {
        if (k == SDLK_LEFT && S.pill > 0) do S.pill--; while (!has_part(S.pill)); /* (the first and the last are always there) */
        else if (k == SDLK_RIGHT && S.pill < PARTS - 1) do S.pill++; while (!has_part(S.pill));
        else if (k == SDLK_DOWN || (k == SDLK_RETURN && S.pill == S.part)) S.menu = 0, S.pill = S.part;
        else if (k == SDLK_RETURN) open_part(S.pill);
        else if (is_back(k) && S.part == HOME_PART) return leave_home();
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
        focus_moved = SDL_GetTicks();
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
        if (S.part == HOME_PART) return leave_home();
        open_part(HOME_PART);
        return 1;
    }
    if (S.screen == LOADING && k == SDLK_UP) S.menu = 1;
    if (S.screen == LOADING && k == SDLK_RETURN && S.message[0]) open_part(S.part);
    if (S.screen != HOME) return 1;
    if (!home_key(k)) S.menu = 1;
    S.screen = under();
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
    if (S.screen == GRID && grid_asks_name()) {
        grid_point(x, y);
        if (!grid_is_open()) S.screen = HOME;
        S.dirty = 1;
        return 0;
    }
    if (has_tabs() && !player_asked()) {
        int part = tab_under(x, y), was = S.more;
        if (U.finger) S.more = part == PARTS && !was;
        S.dirty = 1;
        if (part >= 0 && part < PARTS) return S.menu = 1, S.pill = part, 1;
        if (part == PARTS || was) return 0;
    } else if ((S.screen == HOME || S.screen == SETTINGS || S.screen == LOADING || grid_is_part()) && !player_asked() && y >= 40 && y < 120) {
        for (int i = 0; i < PARTS; i++) {
            if (x < S.pill_x[i] || x >= S.pill_x[i + 1]) continue;
            S.menu = S.dirty = 1;
            S.pill = i;
            return 1;
        }
        return 0;
    }
    if ((S.screen != SETTINGS && S.screen != GRID && S.screen != HOME) || (S.screen == HOME && player_asked())) return 0;
    if (!(S.screen == GRID ? grid_point(x, y) : S.screen == SETTINGS ? settings_point(x, y) : home_point(x, y))) return 0;
    S.menu = 0;
    S.dirty = 1;
    return 1;
}

static void hide(int hidden)
{
    if (S.hidden == hidden) return;
    say(hidden ? "in the background" : "back in front");
    S.hidden = hidden;
    S.dirty = 1;
    S.ok_at = 0;
    int away = video_info().cast[0]; /* the TV goes on with it */
    if (hidden && !video_alone && S.screen == PLAYER && (away || !player_asked())) {
        if (!away) player_pause();
    } else if (hidden) player_forget(), player_leave();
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
    if (platform_data) strcpy(list[4], platform_data);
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

/* The form of the screen: a tablet's is higher than a TV's, a phone's wider, and small, so there all is drawn larger: words as large as
 * other apps have them. What's under a phone's camera stays free, and held sideways as much on the other side. */
static void fit(void)
{
    int w = 0, h = 0, high = U.touch && platform_small() ? 780 : 1080, wide = high * 16 / 9;
    SDL_GetWindowSize(S.win, &w, &h);
    int upright = platform_small() && h > w;
    if (upright) high = 1173, wide = 660;
    S.side = platform_side();
    if (upright) h -= S.side;
    else w -= 2 * S.side;
    if (w <= 0 || h <= 0) w = wide, h = high;
    int was = TALL;
    U.top = upright ? S.side * wide / w : 0;
    U.foot = U.top * 34 / 47; /* the line's place on an iPhone, which has both or none */
    U.side = upright || !S.side ? 0 : S.side * high / h + 1; /* (rounded up) */
    U.over = U.top ? U.top + 1 : 0;
    W = upright || h * wide > w * high ? wide : w * high / h;
    H = upright || h * wide > w * high ? h * wide / w : high;
    if (was != TALL && S.pic_id) { /* its shade is of the other form */
        no_picture(0);
        S.pic_asked = S.pic_stood_in = 0;
    }
    S.high = h;
    S.fits = U.touch;
    S.wide = w;
    say("the screen: %d x %d, drawn as %d x %d, %d free at the %s", w, h, W, H, S.side, upright ? "top" : "sides");
}

/* Where the pointer or a finger is, in the space that's drawn in. */
static float across(float x) { return (x - (float)(TALL ? 0 : S.side)) * W / S.wide; }
static float below(float y) { return (y - (float)(TALL ? S.side : 0)) * W / S.wide; }
/* The window's size. */
static float whole_w(void) { return (float)(S.wide + (TALL ? 0 : 2 * S.side)); }
static float whole_h(void) { return (float)(S.high + (TALL ? S.side : 0)); }
/* What's left free, as a part of the longer side. */
static float free_part(void) { return (float)S.side / (TALL ? whole_h() : whole_w()); }

#include "script.h"

/* A tap: what's there is pressed at once. 0: the app ends. */
static int tap(int x, int y)
{
    if (S.screen == LOGIN) return sign_in_to(tab_at(x, y));
    int leads_back = S.screen == TITLE || (S.screen == GRID && !grid_is_part() && !grid_asks_name());
    if (leads_back && !title_menu() && x < BACK_W && y < BACK_H) return key(SDLK_ESCAPE, 0);
    return point(x, y) || (S.screen == LOADING && S.message[0]) ? key(SDLK_RETURN, 0) : 1;
}

/* In the view for fingers what's under one moves with it; in the TV's a drag moves the focus against it, a step at a time. 0: the app ends. */
static int finger(const SDL_TouchFingerEvent *f)
{
    enum { STEP = 130, SLACK = 22 };
    static SDL_FingerID id;
    static float x, y, speed; /* where it was told of last, or the last step was made */
    static Uint32 at;
    static int down, dragged;
    static Drag d;
    float to_x = across(f->x * whole_w()), to_y = below(f->y * whole_h());
    S.dirty = S.touched = 1;
    if (f->type == SDL_FINGERDOWN) {
        if (down) return 1; /* a second finger */
        id = f->fingerId;
        down = 1;
        dragged = S.ok_done = 0;
        x = to_x, y = to_y;
        speed = 0;
        at = f->timestamp;
        d = (Drag){ .x = (int)x, .y = (int)y };
        U.finger = U.touch;
    } else if (!down || f->fingerId != id) {
        return 1;
    }
    int up = f->type == SDL_FINGERUP;
    if (up) down = 0;
    S.pressed = !up && !dragged && !S.ok_done && S.screen != PLAYER; /* (a finger never lies still: held once, it isn't again) */
    if (f->type == SDL_FINGERDOWN) S.pressed_x = d.x, S.pressed_y = d.y, S.pressed_at = SDL_GetTicks();
    if (S.screen == PLAYER && !title_menu()) {
        player_finger(f->type, (int)to_x, (int)to_y);
        return 1;
    }
    if (S.ok_done) return 1; /* it was held */
    float dx = to_x - x, dy = to_y - y;
    if (!dragged) {
        if (fmaxf(fabsf(dx), fabsf(dy)) < SLACK) return up ? tap(d.x, d.y) : 1;
        dragged = 1;
        S.pressed = 0;
        d.tall = fabsf(dy) > fabsf(dx);
        if (S.screen == GRID && grid_typing()) grid_key(SDLK_ESCAPE); /* its keyboard goes */
    }
    if (U.finger) {
        Uint32 gone = f->timestamp - at;
        d.end = up;
        d.by = d.tall ? dy : dx;
        x = to_x, y = to_y;
        at = f->timestamp;
        if (gone) speed += (d.by * 1000 / (float)gone - speed) * fminf(1, (float)gone / 40);
        if (up) d.by = speed;
        S.more = 0;
        if (title_menu() || S.screen == TITLE) title_drag(&d);
        else if (S.screen == HOME) home_drag(&d);
        else if (S.screen == GRID) grid_drag(&d);
        else if (S.screen == SETTINGS) settings_drag(&d);
        if (up) U.held = NULL;
        return 1;
    }
    for (; dx = to_x - x, dy = to_y - y, fmaxf(fabsf(dx), fabsf(dy)) >= STEP;) {
        int wide = fabsf(dx) > fabsf(dy);
        if (wide) x += copysignf(STEP, dx), y = to_y;
        else y += copysignf(STEP, dy), x = to_x;
        if (!key(wide ? dx < 0 ? SDLK_RIGHT : SDLK_LEFT : dy < 0 ? SDLK_DOWN : SDLK_UP, 0)) return 0;
    }
    return 1;
}

/* A finger that rests on a title opens its menu, as OK held does; an episode has one of its own. */
static void finger_rests(void)
{
    S.pressed = 0;
    if ((S.screen != HOME && S.screen != GRID && S.screen != TITLE) || title_menu() || S.more || (S.screen == GRID && grid_asks_name()) || (has_tabs() && S.pressed_y >= TABS_Y) || !point(S.pressed_x, S.pressed_y)) return;
    if (holdable()) hold(), S.ok_done = 1;
}

int main(int argc, char *argv[])
{
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_BACK", "true"); /* Back comes to the app */
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_EXIT", "true");
    SDL_SetHint("SDL_WEBOS_CURSOR_SLEEP_TIME", "5000");
    SDL_SetHint("SDL_ANDROID_TRAP_BACK_BUTTON", "1");
    SDL_SetHint("SDL_TOUCH_MOUSE_EVENTS", "0"); /* finger() has them */
    SDL_SetHint("SDL_MOUSE_TOUCH_EVENTS", "0"); /* else Android's mouse is a finger as well */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        say("SDL: %s", SDL_GetError());
        return 1;
    }
    SDL_version sdl;
    SDL_GetVersion(&sdl);
    say("KPuppy " KPUPPY_VERSION "; SDL %d.%d.%d", sdl.major, sdl.minor, sdl.patch);
    r_gl_attributes();
    S.win = SDL_CreateWindow("KPuppy", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, getenv("KPUPPY_W") ? atoi(getenv("KPUPPY_W")) : 1920, getenv("KPUPPY_H") ? atoi(getenv("KPUPPY_H")) : 1080,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | platform_window | (platform_small() ? SDL_WINDOW_RESIZABLE : 0) | (getenv("KPUPPY_SCRIPT") ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP)); /* (that's what lets it be turned) */
    if (S.win) fit();
    if (!S.win || !r_init(S.win, W, H, free_part())) {
        say("window or OpenGL ES: %s", SDL_GetError());
        return 1;
    }
    int alpha = 0;
    SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &alpha);
    say("%s, alpha %d bits", r_gl_info(0), alpha);
    char base[400], ca[460];
    platform_start(base, sizeof base);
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
    kinopub.init(data);
    vokino.init(data);
    disk_init(data);
    player_init(data);
    settings_init(data); /* (it knows which cinema it was) */
    U.touch = U.finger = settings_touch();
    net_decoded = darken;
    net_start(ca);
    video_see_through(S.win);
    video_start();
    enter();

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
                const char *letters = platform_typed(e.text.text);
                say("the TV's keyboard: %d bytes", (int)strlen(letters));
                if (*letters) grid_type(letters); /* (an empty one comes too, for its own bookkeeping) */
                S.dirty = 1;
                break;
            case SDL_KEYDOWN: {
                if (U.finger && !(S.screen == GRID && grid_typing()) && by_keys(remote_key(e.key.keysym.sym))) U.finger = 0;
                SDL_Keycode k = remote_key(e.key.keysym.sym);
                if (e.key.repeat && !(S.screen == GRID && grid_typing()) && (k == SDLK_RETURN || !(by_keys(k) || player_media_key(k)))) break; /* only moves go on while held */
                if (remote_key(e.key.keysym.sym) == SDLK_RETURN) {
                    int held = (S.ok_at || S.ok_done) && SDL_GetTicks() - S.ok_seen < 1000; /* (LG's SDL doesn't mark repeats as such) */
                    S.ok_seen = SDL_GetTicks();
                    if (held) break;
                    S.ok_done = 0;
                    if (holdable()) { /* its own work is done once it comes up */
                        S.ok_at = SDL_GetTicks() | 1;
                        break;
                    }
                }
                if (!key(e.key.keysym.sym, (int)e.key.keysym.scancode)) running = 0;
                break;
            }
            case SDL_KEYUP:
                if (remote_key(e.key.keysym.sym) != SDLK_RETURN) break;
                if (S.ok_at) key(SDLK_RETURN, 0);
                S.ok_at = S.ok_done = 0;
                break;
            case SDL_MOUSEMOTION: point((int)across(e.motion.x), (int)below((float)e.motion.y)); break;
            case SDL_MOUSEBUTTONDOWN:
                if (S.screen == LOGIN) sign_in_to(tab_at((int)across(e.button.x), (int)below((float)e.button.y)));
                else if (point((int)across(e.button.x), (int)below((float)e.button.y)) || (S.screen == LOADING && S.message[0])) {
                    if (holdable()) S.ok_at = SDL_GetTicks() | 1;
                    else key(SDLK_RETURN, 0);
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (S.ok_at) key(SDLK_RETURN, 0);
                S.ok_at = 0;
                break;
            case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: running &= finger(&e.tfinger); break;
            case SDL_MOUSEWHEEL: if ((S.screen == HOME || S.screen == TITLE || S.screen == SETTINGS || S.screen == GRID || S.screen == PLAYER) && e.wheel.y) key(e.wheel.y < 0 ? SDLK_DOWN : SDLK_UP, 0); break;
            case SDL_APP_DIDENTERBACKGROUND: hide(1); break;
            case SDL_APP_DIDENTERFOREGROUND: hide(0); break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_HIDDEN || e.window.event == SDL_WINDOWEVENT_MINIMIZED) hide(1);
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || e.window.event == SDL_WINDOWEVENT_SHOWN || e.window.event == SDL_WINDOWEVENT_RESTORED) hide(0);
                else if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) S.fits = -1;
                break;
            }
        }
        if (S.fits != U.touch || S.side != platform_side()) fit(), r_resize(W, H, free_part()), S.dirty = 1; /* (the view for fingers has another size on a phone) */
        Uint32 now = SDL_GetTicks();
        if (S.ok_at && (Sint32)(now - S.ok_at) > 500) hold(), S.ok_done = 1;
        if (S.pressed && now - S.pressed_at > 500) finger_rests();
        /* while something moves, one answer a frame: a picture takes milliseconds to hand to the GPU */
        for (Result *r; (r = net_poll());) {
            take(r);
            result_free(r);
            if (moving) break;
        }
        if (S.poll_at && S.screen == LOGIN && (Sint32)(now - S.poll_at) >= 0) {
            S.poll_at = 0;
            if (S.code_shown) job_call(cinema->poll_code, NULL, TAG_POLL, 0);
            else ask_code();
        }
        if (S.screen == HOME) rows_tick();
        if (!S.hidden) want_picture(now); /* (iOS lets nobody draw in the background) */
        if (S.screen == GRID && grid_tick(now)) S.dirty = 1;
        VideoInfo v = video_info();
        if (S.screen == PLAYER) {
            player_tick(now, &v);
            v = video_info();
        }
        static Uint32 with_us; /* the TV was switched off, and nobody sees the film: not at once, as the next episode takes a moment to get there */
        if (!S.hidden || v.cast[0]) with_us = now;
        else if (S.screen == PLAYER && v.state == VIDEO_PLAYING && now - with_us > 5000) player_pause();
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
