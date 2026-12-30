/* See scene.h. */
#include "scene.h"
#include "app.h"
#include "menu.h"
#include "player.h"
#include "ui.h"
#include "views.h"
#include "words.h"

#include <string.h>

int scene_native(void) { return U.touch && views_there(); }
int scene_covers(void) { return A.screen == HOME && scene_native(); }

Cell scene_cell(int row, int k)
{
    const Item *it = &rows[row].items[k];
    return (Cell){ it->id, it->fresh, it->title, it->poster };
}

static void of_rows(Scene *s)
{
    *s = (Scene){ .part = A.part, .row = -1 };
    for (int i = 0; i < rows_n; i++) {
        const Row *r = &rows[i];
        if (r->state == 2) continue;
        s->s[s->n++] = (Section){ T(r->title), i, r->state ? r->n : 0, !r->state };
        if (s->row >= 0 || !r->state || r->items[0].id < 0) continue;
        const Item *it = &r->items[0];
        s->row = i;
        if (!it->detailed && !it->wide[0]) rows_details(i, 0);
        s->top = (Cell){ it->id, it->fresh, it->title, it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster };
        about_facts(it, s->facts, sizeof s->facts);
    }
}

void scene_show(void)
{
    static Scene s;
    if (!views_there()) return;
    int covers = scene_covers();
    if (covers) {
        if (A.message[0] && (Sint32)(A.message_until - SDL_GetTicks()) <= 0) A.message[0] = 0;
        of_rows(&s);
    }
    views_show(covers ? &s : NULL, U.touch && menu_has_tabs(), covers ? A.message : "", covers && player_asked());
}

/* The rows may have changed since they were shown. */
static int is_there(int row, int k, int id)
{
    return scene_covers() && row >= 0 && row < rows_n && rows[row].state == 1 && k >= 0 && k < rows[row].n && rows[row].items[k].id == id;
}

int scene_press(int row, int k, int id)
{
    if (!is_there(row, k, id) || player_asked()) return 0;
    A.dirty = A.touched = 1;
    A.message[0] = 0;
    if (rows[row].list.what == KP_FOLDERS && id == -1) return 1;
    rows_choose(row, k);
    A.screen = app_under();
    return 0;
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
    return held = page_open(&rows[row].items[k], 0);
}

void scene_part(int part)
{
    A.dirty = A.touched = 1;
    app_open(part);
}
