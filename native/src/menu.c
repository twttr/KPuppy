/* See menu.h. What the parts are and what opens them is app.h's. */
#include "menu.h"
#include "app.h"
#include "grid.h"
#include "scene.h"
#include "ui.h"
#include "words.h"

#include <math.h>

struct Menu M;
static float pill_x[PARTS + 1];  /* where the strip's words lie */
static float more_in;

static const int icons[PARTS] = { ICON_SEARCH, ICON_HOME, ICON_FILM, ICON_RECENTS, ICON_TILES, ICON_TV, ICON_PERSON, ICON_DOWNLOAD, ICON_SETTINGS, ICON_GLOBE };
/* On a phone the menu is a bar at the foot: these, and "more", which opens a list of the others over it. */
const int menu_tabs[] = { HOME_PART, MOVIE_PART, SERIAL_PART, SEARCH_PART }, menu_others[] = { MY_PART, KEPT_PART, LIVE_PART, MORE_PART, SETTINGS_PART, OTHER_PART };

void menu_let_go(void)
{
    M.on = M.more = 0;
    M.pill = A.part;
}

/* The parts in one strip of glass; the open one is marked, the one in focus is white. */
void menu_draw(void)
{
    float x = LEFT, all = 0;
    int n = 0;
    for (int i = 0; i < PARTS; i++) if (part_there(i)) all += (float)text_w(U.semi, 28, part_name(i)), n++;
    const float pad = fminf(56, (W - 200 - LEFT - all) / (float)n); /* up to the clock at most */
    for (int i = 0; i < PARTS; i++) pill_x[i] = x, x += part_there(i) ? (float)text_w(U.semi, 28, part_name(i)) + pad : 0;
    pill_x[PARTS] = x;
    glass(pill_x[0], 52, x - pill_x[0], 57, 28.5f, 1, 1);
    for (int i = 0; i < PARTS; i++) {
        float w = pill_x[i + 1] - pill_x[i];
        if (!part_there(i)) continue;
        int on = M.on && i == M.pill;
        if (on) r_shape(pill_x[i], 52, w, 57, 28.5f, 255, 255, 255, 245, 0, 1, 1);
        else if (i == A.part) r_shape(pill_x[i] + 4, 56, w - 8, 49, 24.5f, 255, 255, 255, 46, 0, 1, 1);
        put_grey(U.semi, 28, part_name(i), pill_x[i] + w / 2, 80, 0, 1, on || i == A.part ? 1 : 0.7f, on ? 20 : 255);
    }
}

/* ---- a phone's menu ---- */

enum { MORE_W = 420 };
#define TAB_WIDE (TALL ? (W - 64) / (MENU_TABS + 1) : 190)
#define TABS_X ((W - (MENU_TABS + 1) * TAB_WIDE) / 2)
#define MORE_ROW (TALL ? 84 : 72)
#define MORE_X (TABS_X + (MENU_TABS + 1) * TAB_WIDE - MORE_W)

int menu_has_tabs(void) { return (PHONE || scene_native()) && !(scene_native() && scene_list()) && (A.screen == HOME || A.screen == SETTINGS || A.screen == KEPT || A.screen == LOADING || (A.screen == GRID && (grid_is_part() || grid_asks_name()))); }
const char *menu_other_name(int part) { return part == MORE_PART ? T("Другие разделы") : part == OTHER_PART ? T(other_cinema()->name) : part_name(part); }
static int is_other(int part) { for (int i = 0; i < MENU_OTHERS; i++) if (menu_others[i] == part) return 1; return 0; }
static int more_open(void) { return M.more || (M.on && !U.finger && is_other(M.pill)); }
static int more_rows(void) { int n = 0; for (int i = 0; i < MENU_OTHERS; i++) n += part_there(menu_others[i]); return n; }
static int more_y(void) { return TABS_Y - 14 - more_rows() * MORE_ROW - 24; }

/* The part of the menu under a finger: -1: none, PARTS: "more". */
static int tab_under(int x, int y)
{
    if (y >= TABS_Y && x >= TABS_X && x < TABS_X + (MENU_TABS + 1) * TAB_WIDE) {
        int i = (x - TABS_X) / TAB_WIDE;
        return i < MENU_TABS ? menu_tabs[i] : PARTS;
    }
    if (!more_open() || x < MORE_X || x >= MORE_X + MORE_W || y < more_y() + 12) return -1;
    int k = (y - more_y() - 12) / MORE_ROW;
    for (int i = 0; i < MENU_OTHERS; i++) if (part_there(menu_others[i]) && !k--) return menu_others[i];
    return -1;
}

static void draw_icon(int kind, float x, float y, float size, int grey, float alpha)
{
    static Tex *made[ICON_COUNT];
    if (!made[kind]) made[kind] = gfx_icon(kind, 96);
    if (made[kind]) r_image(made[kind], x - size / 2, y - size / 2, size, size, (Uint8)grey, (Uint8)grey, (Uint8)grey, (Uint8)(255 * alpha), 0);
}

void menu_draw_tabs(void)
{
    float a = more_in, y = (float)more_y();
    int on = M.on && !U.finger, now = on ? M.pill : A.part;
    if (A.screen == SETTINGS || A.screen == KEPT || (A.screen == GRID && grid_is_part())) put(U.bold, 44, part_name(A.part), LEFT, 80, 0, 0, 1);
    if (scene_native()) return; /* it has a bar of its own over this */
    static Tex *dark; /* what's under the bar is dimmed */
    if (!dark) dark = gfx_gradient(1, 0, 0.9f);
    r_image(dark, (float)-U.side, (float)TABS_Y - 50, (float)(W + 2 * U.side), (float)(H - TABS_Y + 50), 255, 255, 255, 255, 0);
    if (a > 0) {
        r_shape(MORE_X, y, MORE_W, (float)(more_rows() * MORE_ROW + 24), 40, 34, 34, 40, (Uint8)(252 * a), 0, 1, 1);
        y += 12;
        for (int i = 0; i < MENU_OTHERS; i++) {
            int part = menu_others[i], lit = on && part == M.pill;
            if (!part_there(part)) continue;
            if (part == now) r_shape(MORE_X + 12, y + 2, MORE_W - 24, MORE_ROW - 4, 28, 255, 255, 255, (Uint8)((lit ? 245 : 40) * a), 0, 1, 1);
            draw_icon(icons[part], MORE_X + 56, y + MORE_ROW / 2.0f, 42, lit ? 20 : 255, a);
            put_grey(U.semi, 28, menu_other_name(part), MORE_X + 98, y + MORE_ROW / 2.0f, MORE_W - 120, 0, a, lit ? 20 : 255);
            y += MORE_ROW;
        }
    }
    y = (float)TABS_Y;
    r_shape(TABS_X, y, (MENU_TABS + 1) * TAB_WIDE, TABS_H, TABS_H / 2.0f, 34, 34, 40, 246, 0, 1, 1);
    for (int i = 0; i <= MENU_TABS; i++) {
        int open = i < MENU_TABS ? menu_tabs[i] == now && !M.more : M.more || is_other(now), lit = on && open;
        float x = (float)(TABS_X + i * TAB_WIDE), mid = x + TAB_WIDE / 2.0f, bright = open ? 1 : 0.7f;
        const char *name = i < MENU_TABS ? part_name(menu_tabs[i]) : T("Ещё");
        int kind = i < MENU_TABS ? icons[menu_tabs[i]] : ICON_MORE;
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

void menu_update(float dt) { fade(&more_in, more_open(), 0.15f, dt); }

/* ---- keys and fingers ---- */

void menu_key(SDL_Keycode k)
{
    if (k == SDLK_LEFT && M.pill > 0) do M.pill--; while (!part_there(M.pill)); /* (the first and the last are always there) */
    else if (k == SDLK_RIGHT && M.pill < PARTS - 1) do M.pill++; while (!part_there(M.pill));
    else if (k == SDLK_DOWN || k == SDLK_RETURN) menu_let_go();
}

int menu_point(int x, int y)
{
    if (menu_has_tabs() && scene_native()) return -1;
    if (menu_has_tabs()) {
        int part = tab_under(x, y), was = M.more;
        if (U.finger) M.more = part == PARTS && !was;
        A.dirty = 1;
        if (part >= 0 && part < PARTS) return M.on = 1, M.pill = part, 1;
        return part == PARTS || was ? 0 : -1;
    }
    if ((A.screen != HOME && A.screen != SETTINGS && A.screen != KEPT && A.screen != LOADING && !grid_is_part()) || y < 40 || y >= 120) return -1;
    for (int i = 0; i < PARTS; i++) {
        if (x < pill_x[i] || x >= pill_x[i + 1]) continue;
        M.on = A.dirty = 1;
        M.pill = i;
        return 1;
    }
    return 0;
}
