/* See scene.h. */
#include "scene.h"
#include "app.h"
#include "catalogue.h"
#include "grid.h"
#include "menu.h"
#include "player.h"
#include "settings.h"
#include "ui.h"
#include "views.h"
#include "words.h"

#include <stdio.h>
#include <string.h>

int scene_native(void) { return U.touch && views_there(); }
int scene_covers(void) { return (A.screen == HOME || A.screen == TITLE || A.screen == GRID || A.screen == KEPT || A.screen == SETTINGS) && scene_native(); }
static int rows_there(void) { return (A.screen == HOME || (A.screen == GRID && G.open == SEARCH)) && scene_native(); }

int scene_list(void)
{
    if (grid_is_open()) return grid_is_part() ? 0 : G.serial;
    return A.part == KEPT_PART ? KEPT_LIST : A.part == SETTINGS_PART ? SETTINGS_LIST : 0;
}

void scene_back(void)
{
    if (grid_is_part() || !grid_is_open()) {
        app_open(grid_is_part() ? HOME_PART : MY_PART);
        return;
    }
    grid_close();
    if (A.part == SEARCH_PART) app_open(SEARCH_PART); /* it was in its place */
    else A.screen = HOME;
    A.dirty = 1;
}

int scene_tab(void)
{
    static const int of[PARTS] = { [SEARCH_PART] = SEARCH_TAB, [HOME_PART] = HOME_TAB, [MOVIE_PART] = CATALOGUE_TAB, [SERIAL_PART] = CATALOGUE_TAB, [MORE_PART] = CATALOGUE_TAB,
                                   [LIVE_PART] = CATALOGUE_TAB, [MY_PART] = MY_TAB, [KEPT_PART] = MY_TAB, [SETTINGS_PART] = MY_TAB };
    return of[A.part];
}

const char *scene_tab_name(int tab) { return tab == CATALOGUE_TAB ? T("Каталог") : part_name((const int[]){ HOME_PART, 0, MY_PART, SEARCH_PART }[tab]); }

/* Where it was left, in words. */
static void place_says(const Item *it, char *s, size_t cap)
{
    char where[60] = "", left[40] = "";
    int min = it->time > 0 && it->seconds > it->time ? (it->seconds - it->time + 59) / 60 : 0;
    if (it->season) snprintf(where, sizeof where, T("Сезон %d, серия %d"), it->season, it->number);
    else if (it->number) snprintf(where, sizeof where, T("Часть %d"), it->number);
    if (min >= 60) snprintf(left, sizeof left, T("осталось %d ч %d мин"), min / 60, min % 60);
    else if (min) snprintf(left, sizeof left, T("осталось %d мин"), min);
    snprintf(s, cap, "%s%s%s", where, where[0] && left[0] ? " · " : "", left);
}

static Cell of_grid(int k)
{
    const Item *it = &G.items[k];
    float rate = it->kinopoisk > 0 ? it->kinopoisk : it->imdb;
    Cell c = { it->id, it->fresh, -1, it->title, it->poster, "" };
    if (G.open == CHANNELS) return c;
    int n = it->year ? snprintf(c.note, sizeof c.note, "%d", it->year) : 0;
    if (rate > 0) snprintf(c.note + n, sizeof c.note - (size_t)n, "%s%.1f", n ? " · " : "", rate);
    return c;
}

Cell scene_cell(int row, int k)
{
    if (row == GRID_ROW) return of_grid(k);
    const Row *r = &rows[row];
    const Item *it = &r->items[k];
    Cell c = { it->id, it->fresh, -1, it->title, it->poster, "" };
    if (it->id < 0) snprintf(c.note, sizeof c.note, "%s", it->original); /* (a folder's has how many are in it) */
    if (!r->places) return c;
    if (rows_placed(row, k) <= 0) c.id = 0;
    c.picture = it->thumb[0] ? it->thumb : it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster;
    c.done = it->placed && it->seconds > 0 && it->time > 0 ? SDL_min(100, it->time * 100 / it->seconds) : -1;
    place_says(it, c.note, sizeof c.note);
    return c;
}

/* The tab's name and what else there is in it. */
static void of_tab(Scene *s)
{
    static const int catalogue[] = { MOVIE_PART, SERIAL_PART, LIVE_PART, MORE_PART }, mine[] = { KEPT_PART, SETTINGS_PART, OTHER_PART };
    int tab = scene_tab();
    *s = (Scene){ .title = scene_tab_name(tab), .part = A.part };
    for (int i = 0; i < 4 && tab == CATALOGUE_TAB; i++) if (part_there(catalogue[i])) s->beside[s->beside_n++] = catalogue[i];
    for (int i = 0; i < 3 && tab == MY_TAB; i++) if (part_there(mine[i])) s->links[s->links_n++] = mine[i];
}

static void of_rows(Scene *s)
{
    for (int i = 0; i < rows_n; i++) {
        const Row *r = &rows[i];
        if (r->state == 2) continue;
        int there = 0, waits = !r->state;
        rows_places(i);
        for (int k = 0; k < r->n && r->state; k++) {
            int placed = rows_placed(i, k);
            there += placed > 0;
            waits |= !placed;
        }
        if (!there && !waits) continue; /* all of it is watched */
        s->s[s->n++] = (Section){ T(r->title), i, there ? r->n : 0, !there, r->places, r->list.type && r->list.what != KP_GENRES };
    }
}

void scene_show(void)
{
    static Scene s;
    if (!views_there()) return;
    int covers = scene_covers(), says = covers || (A.screen == PLAYER && scene_native());
    if (says && A.message[0] && (Sint32)(A.message_until - SDL_GetTicks()) <= 0) A.message[0] = 0;
    if (covers) {
        Page *p[1];
        if (A.screen == TITLE && title_pages(p, 1)) s = (Scene){ .page = p[0], .title = "", .part = A.part };
        else if (A.screen == KEPT || A.screen == SETTINGS) s = (Scene){ .title = part_name(A.part), .part = A.part, .kept = A.screen == KEPT, .settings = A.screen == SETTINGS };
        else if (scene_list()) s = (Scene){ .title = G.name, .part = A.part, .grid = 1 };
        else {
            of_tab(&s);
            s.grid = A.screen == GRID;
            if (A.screen == HOME || (G.open == SEARCH && !G.q[0])) of_rows(&s);
        }
    }
    views_show(covers ? &s : NULL, U.touch && menu_has_tabs(), says ? A.message : "", covers && player_asked());
}

/* The rows may have changed since they were shown. */
static int is_there(int row, int k, int id)
{
    if (row == GRID_ROW) return A.screen == GRID && scene_native() && k >= 0 && k < G.n && G.items[k].id == id;
    return rows_there() && row >= 0 && row < rows_n && rows[row].state == 1 && k >= 0 && k < rows[row].n && rows[row].items[k].id == id;
}

int scene_press(int row, int k, int id)
{
    if (!is_there(row, k, id) || player_asked()) return 0;
    A.dirty = A.touched = 1;
    A.message[0] = 0;
    if (row != GRID_ROW && rows[row].list.what == KP_FOLDERS && id == -1) return 1;
    if (row == GRID_ROW) {
        if (G.open == SEARCH) settings_searched(G.q);
        grid_choose(k);
    }
    else rows_choose(row, k);
    if (A.screen != PLAYER) A.screen = app_under();
    return 0;
}

void scene_play(int row, int k, int id)
{
    if (id <= 0 || row < 0 || !is_there(row, k, id) || player_asked()) return;
    A.dirty = A.touched = 1;
    A.message[0] = 0;
    play_title(&rows[row].items[k], 0, 0);
}

void scene_folder(const char *name)
{
    A.dirty = 1;
    if (name[strspn(name, " ")]) rows_new_folder(name);
    else message(T("Сначала набери название папки"), 3000);
}

Page *scene_hold(int row, int k, int id)
{
    static Page *held;
    if (id <= 0 || !is_there(row, k, id) || player_asked()) return NULL;
    if (held) page_close(held);
    A.dirty = A.touched = 1;
    return held = page_open(row == GRID_ROW ? &G.items[k] : &rows[row].items[k], 0);
}

void scene_all(int row)
{
    if (!rows_there() || row < 0 || row >= rows_n || !rows[row].list.type) return;
    A.dirty = A.touched = 1;
    grid_whole(&rows[row].list, T(rows[row].title));
    A.screen = app_under();
}

int scene_to_tab(int tab)
{
    static const int first[TABS] = { HOME_PART, MOVIE_PART, MY_PART, SEARCH_PART };
    if (A.part == first[tab]) return 0;
    scene_part(first[tab]);
    return 1;
}

void scene_part(int part)
{
    A.dirty = A.touched = 1;
    app_open(part);
}
