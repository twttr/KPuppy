/* See tell.h. */
#include "tell.h"
#include "app.h"
#include "cJSON.h"
#include "words.h"

#include <stdlib.h>
#include <string.h>

static Page *held;           /* the title whose menu is open */

static cJSON *array(cJSON *in, const char *name) { return cJSON_AddArrayToObject(in, name); }
static void word(cJSON *in, const char *s) { cJSON_AddItemToArray(in, cJSON_CreateString(s)); }
static void number(cJSON *in, int n) { cJSON_AddItemToArray(in, cJSON_CreateNumber(n)); }

static void parts(cJSON *in, const char *name, const int *part, int n)
{
    cJSON *all = array(in, name);
    for (int i = 0; i < n; i++) {
        cJSON *one = cJSON_CreateArray();
        number(one, part[i]);
        const char *said = part_name(part[i]), *arrow = "↔ "; /* the views have pictures of their own */
        word(one, strncmp(said, arrow, strlen(arrow)) ? said : said + strlen(arrow));
        cJSON_AddItemToArray(all, one);
    }
}

static cJSON *section(const Section *s)
{
    cJSON *o = cJSON_CreateObject(), *cells = array(o, "cells");
    cJSON_AddNumberToObject(o, "row", s->row);
    cJSON_AddStringToObject(o, "name", s->name);
    cJSON_AddBoolToObject(o, "waits", s->waits);
    cJSON_AddBoolToObject(o, "wide", s->wide);
    cJSON_AddBoolToObject(o, "whole", s->whole);
    for (int k = 0; k < s->n; k++) {
        Cell c = scene_cell(s->row, k);
        if (!c.id) continue;
        cJSON *one = cJSON_CreateArray();
        number(one, k);
        number(one, c.id);
        number(one, c.badge);
        number(one, c.done);
        word(one, c.name);
        word(one, c.picture);
        word(one, c.note);
        cJSON_AddItemToArray(cells, one);
    }
    return o;
}

/* The held title's menu, as far as the cinema has told of it. */
static void menu(cJSON *in)
{
    int what[PAGE_ACTIONS];
    char s[200];
    cJSON *o = cJSON_AddObjectToObject(in, "held"), *does = array(o, "does"), *folders = array(o, "folders");
    cJSON_AddStringToObject(o, "name", held->t.it.title);
    cJSON_AddBoolToObject(o, "known", held->t.it.detailed);
    cJSON_AddNumberToObject(o, "times", held->folders_times);
    for (int i = 0, n = held->t.it.detailed ? page_menu(held, what) : 0; i < n; i++) {
        cJSON *one = cJSON_CreateArray();
        page_menu_says(held, what[i], s, sizeof s);
        number(one, what[i]);
        word(one, s);
        cJSON_AddItemToArray(does, one);
    }
    for (int k = 0; k < held->folders_n; k++) {
        cJSON *one = cJSON_CreateArray();
        number(one, held->folders[k].has);
        word(one, held->folders[k].title);
        cJSON_AddItemToArray(folders, one);
    }
}

const char *tell(const Scene *s, int bar, const char *said, int busy)
{
    static char *was;
    cJSON *o = cJSON_CreateObject(), *words = array(o, "words"), *tabs = array(o, "tabs");
    if (!s) held = NULL;
    cJSON_AddBoolToObject(o, "covers", s != NULL);
    cJSON_AddBoolToObject(o, "bar", bar);
    cJSON_AddBoolToObject(o, "busy", busy);
    cJSON_AddStringToObject(o, "said", said);
    cJSON_AddNumberToObject(o, "tab", scene_tab());
    for (int i = 0; i < TABS; i++) word(tabs, scene_tab_name(i));
    /* in the order of Word, in Views.kt and Model.swift */
    const char *const all[] = { T("Все"), T("Отмена"), T("Создать"), T("Новая папка закладок"), T("Название папки"), T("В закладки"), T("Отметки о просмотре тоже пропадут") };
    for (unsigned i = 0; i < sizeof all / sizeof *all; i++) word(words, all[i]);
    if (s) {
        cJSON *rows = array(o, "rows");
        cJSON_AddStringToObject(o, "title", s->title);
        cJSON_AddNumberToObject(o, "part", s->part);
        parts(o, "beside", s->beside, s->beside_n);
        parts(o, "links", s->links, s->links_n);
        for (int i = 0; i < s->n; i++) cJSON_AddItemToArray(rows, section(&s->s[i]));
    }
    if (held) menu(o);
    char *now = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!now || (was && !strcmp(was, now))) {
        free(now);
        return NULL;
    }
    free(was);
    was = now;
    return was;
}

void tell_hold(int row, int k, int id) { held = scene_hold(row, k, id); A.dirty = 1; }
void tell_let_go(void) { held = NULL; A.dirty = 1; }

void tell_do(int what)
{
    int can[PAGE_ACTIONS];
    A.dirty = 1;
    for (int i = 0, n = held && held->t.it.detailed ? page_menu(held, can) : 0; i < n; i++) if (can[i] == what) {
        page_do(held, what);
        return;
    }
}

void tell_folder(int k)
{
    A.dirty = 1;
    if (held && k >= 0 && k < held->folders_n) page_folder(held, k);
}
