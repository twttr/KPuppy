/* See tell.h. */
#include "tell.h"
#include "app.h"
#include "cJSON.h"
#include "offer.h"
#include "downloads.h"
#include "player.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Page *held;           /* the title whose menu is open */
static int offered;          /* the page whose episode is to be fetched, by its number */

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

static void folders_of(const Page *p, cJSON *to)
{
    for (int k = 0; k < p->folders_n; k++) {
        cJSON *one = cJSON_CreateArray();
        number(one, p->folders[k].has);
        word(one, p->folders[k].title);
        cJSON_AddItemToArray(to, one);
    }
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
    folders_of(held, folders);
}

static void about(cJSON *in, const Page *p)
{
    const Item *it = &p->t.it;
    cJSON *facts = array(in, "facts"), *rates = array(in, "rates");
    char s[60];
#define ADD(to, ...) do { snprintf(s, sizeof s, __VA_ARGS__); word(to, s); } while (0)
    if (it->year) ADD(facts, "%d", it->year);
    if (p->seasons_n > 1) ADD(facts, T("Сезонов: %d"), p->seasons_n);
    if (it->minutes >= 60) ADD(facts, T("%d ч %02d мин"), it->minutes / 60, it->minutes % 60);
    else if (it->minutes) ADD(facts, T("%d мин"), it->minutes);
    if (it->genres[0]) word(facts, it->genres);
    if (it->countries[0]) word(facts, it->countries);
    if (it->likes + it->dislikes > 0) ADD(rates, T("Кинопаб %d%%"), (int)(100LL * it->likes / (it->likes + it->dislikes)));
    if (it->kinopoisk > 0) ADD(rates, T("КП %.1f"), it->kinopoisk);
    if (it->imdb > 0) ADD(rates, "IMDb %.1f", it->imdb);
#undef ADD
    cJSON_AddStringToObject(in, "name", it->title);
    cJSON_AddStringToObject(in, "original", it->original);
    cJSON_AddStringToObject(in, "picture", it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster);
    cJSON_AddStringToObject(in, "plot", it->plot ? it->plot : "");
}

/* What the page can do: the main button, those under it, the two votes, and what's done seldom. */
static void actions(cJSON *in, const Page *p)
{
    static const struct { const char *name; int what[4], n; } of[] = {
        { "main", { PLAY }, 1 }, { "does", { FOLLOW, SEEN, FOLDERS, LOAD }, 4 }, { "votes", { GOOD, BAD }, 2 }, { "more", { ANEW, TRAILER }, 2 },
    };
    char s[200];
    for (unsigned i = 0; i < sizeof of / sizeof *of; i++) {
        cJSON *all = array(in, of[i].name);
        for (int k = 0; k < of[i].n && p->t.it.detailed; k++) {
            int what = of[i].what[k];
            if (!page_can(p, what)) continue;
            cJSON *one = cJSON_CreateArray();
            number(one, what);
            int on = page_short(p, what, s, sizeof s);
            word(one, s);
            number(one, on);
            cJSON_AddItemToArray(all, one);
        }
    }
    int k = kp_next(&p->t);
    cJSON_AddNumberToObject(in, "got", k < 0 ? -1 : offer_got(p->t.it.id, &p->t.ep[k]));
}

static void episodes(cJSON *in, const Page *p)
{
    cJSON *seasons = array(in, "seasons"), *all = array(in, "episodes");
    char s[220];
    cJSON_AddNumberToObject(in, "next", kp_next(&p->t));
    cJSON_AddBoolToObject(in, "marks", cinema->tell_seen != NULL);
    cJSON_AddBoolToObject(in, "loads", downloads_there());
    if (!page_episodic(p)) return;
    for (int i = 0; i < p->seasons_n; i++) {
        cJSON *one = cJSON_CreateArray();
        snprintf(s, sizeof s, p->seasons[i] ? T("Сезон %d") : "", p->seasons[i]);
        word(one, s);
        *s = 0;
        if (cinema->tell_season && p->seasons[i]) page_episode_says(p, p->season_at[i], EPISODE_SEASON, s, sizeof s);
        word(one, s);
        cJSON_AddItemToArray(seasons, one);
        for (int k = p->season_at[i]; k < p->season_at[i + 1]; k++) {
            const Episode *e = &p->t.ep[k];
            int min = !e->seen && e->time > 0 && e->seconds > e->time ? (e->seconds - e->time + 59) / 60 : 0, n = 0;
            cJSON *row = cJSON_CreateArray();
            number(row, k);
            number(row, i);
            number(row, e->seen ? 100 : min ? e->time * 100 / e->seconds : -1);
            number(row, e->seen);
            number(row, offer_got(p->t.it.id, e));
            page_episode_name(e, s, sizeof s);
            word(row, s);
            *s = 0;
            if (e->seconds) n = snprintf(s, sizeof s, T("%d мин"), (e->seconds + 30) / 60);
            if (min) n += snprintf(s + n, sizeof s - (size_t)n, " · "), snprintf(s + n, sizeof s - (size_t)n, T("осталось %d мин"), min);
            word(row, s);
            word(row, e->thumb);
            cJSON_AddItemToArray(all, row);
        }
    }
}

/* The page of a title. */
static void page(cJSON *in, const Page *p)
{
    cJSON *o = cJSON_AddObjectToObject(in, "page"), *people = array(o, "people"), *likes = array(o, "likes");
    cJSON_AddNumberToObject(o, "id", p->serial);
    cJSON_AddBoolToObject(o, "known", p->t.it.detailed);
    about(o, p);
    actions(o, p);
    episodes(o, p);
    for (int k = 1; k < p->people; k++) {
        cJSON *one = cJSON_CreateArray();
        number(one, p->person[k].directs);
        word(one, p->person[k].name);
        cJSON_AddItemToArray(people, one);
    }
    cJSON_AddStringToObject(o, "who", p->who);
    for (int k = 0; k < p->like_n; k++) {
        cJSON *one = cJSON_CreateArray();
        number(one, k);
        number(one, p->like[k].id);
        number(one, p->like[k].fresh);
        number(one, -1);
        word(one, p->like[k].title);
        word(one, p->like[k].poster);
        word(one, "");
        cJSON_AddItemToArray(likes, one);
    }
    cJSON_AddNumberToObject(o, "times", p->folders_times);
    folders_of(p, array(o, "folders"));
    if (offered && (offered != p->serial || (!offer_lines() && !offer_waits()))) offered = 0; /* another page, or it can't be had */
    if (!offered) return;
    cJSON *offer = cJSON_AddObjectToObject(o, "offer"), *lines = array(offer, "lines");
    char s[200];
    cJSON_AddStringToObject(offer, "name", offer_head());
    for (int k = 0; k < offer_lines(); k++) {
        cJSON *one = cJSON_CreateArray();
        offer_says(k, s, sizeof s);
        number(one, offer_now(k));
        word(one, s);
        cJSON_AddItemToArray(lines, one);
    }
}

const char *tell(const Scene *s, int bar, const char *said, int busy)
{
    static char *was;
    cJSON *o = cJSON_CreateObject(), *words = array(o, "words"), *tabs = array(o, "tabs"), *pages = array(o, "pages");
    Page *open[50];
    if (!s || s->page) held = NULL;
    cJSON_AddBoolToObject(o, "covers", s != NULL);
    cJSON_AddBoolToObject(o, "bar", bar);
    cJSON_AddBoolToObject(o, "busy", busy);
    cJSON_AddStringToObject(o, "said", said);
    cJSON_AddNumberToObject(o, "tab", scene_tab());
    for (int i = title_pages(open, sizeof open / sizeof *open) - 1; i >= 0; i--) number(pages, open[i]->serial); /* the one on top last; they stay open under a film too */
    for (int i = 0; i < TABS; i++) word(tabs, scene_tab_name(i));
    /* in the order of Word, in Views.kt and Model.swift */
    const char *const all[] = { T("Все"), T("Отмена"), T("Создать"), T("Новая папка закладок"), T("Название папки"), T("В закладки"), T("Отметки о просмотре тоже пропадут"),
                                T("Серии"), T("Похожие"), T("Оценить"), T("Актёры"), T("режиссёр"), T("Смотреть"), T("Скачать"), T("Отметить просмотренной"), T("Снять отметку о просмотре"), T("Ещё"), T("Назад") };
    for (unsigned i = 0; i < sizeof all / sizeof *all; i++) word(words, all[i]);
    if (s && s->page) page(o, s->page);
    else if (s) {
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

/* The one that takes a press now. */
static Page *open_page(void)
{
    Page *p[1];
    return A.screen == TITLE && !player_asked() && title_pages(p, 1) ? p[0] : NULL;
}

void tell_hold(int row, int k, int id) { held = scene_hold(row, k, id); A.dirty = 1; }
void tell_let_go(void) { held = NULL; A.dirty = 1; }

void tell_do(int what)
{
    int can[PAGE_ACTIONS];
    Page *p = held ? NULL : open_page();
    A.dirty = 1;
    if (p && what != LOAD && what != PEOPLE && page_can(p, what)) page_do(p, what);
    for (int i = 0, n = held && held->t.it.detailed ? page_menu(held, can) : 0; i < n; i++) if (can[i] == what) {
        page_do(held, what);
        return;
    }
}

void tell_folder(int k)
{
    Page *p = held ? held : open_page();
    A.dirty = 1;
    if (p && k >= 0 && k < p->folders_n) page_folder(p, k);
}

void tell_back_to(int to)
{
    A.dirty = A.touched = 1;
    if (A.screen != TITLE) return;
    title_back_to(to);
    A.screen = app_under();
}

void tell_person(int k)
{
    Page *p = open_page();
    A.dirty = 1;
    if (p && k >= 0 && k < p->people) page_person(p, k);
}

void tell_like(int k, int id)
{
    Page *p = open_page();
    A.dirty = 1;
    if (p && k >= 0 && k < p->like_n && p->like[k].id == id) title_open(&p->like[k]);
}

void tell_episode(int k, int what)
{
    int can[EPISODE_ACTIONS];
    Page *p = open_page();
    A.dirty = 1;
    for (int i = 0, n = p && k >= 0 && k < p->t.n ? page_episode_menu(p, can) : 0; i < n; i++) if (can[i] == what && what != EPISODE_LOAD) page_episode_do(p, k, what);
}

void tell_offer(int k)
{
    Page *p = open_page();
    A.dirty = 1;
    if (!p || k >= p->t.n || !page_can(p, LOAD)) return;
    page_load(p, k);
    offered = p->serial;
}

void tell_choose(int k)
{
    A.dirty = 1;
    if (offered && k >= 0 && k < offer_lines() && !offer_press(k)) offered = 0;
}

void tell_no_offer(void) { offered = 0; A.dirty = 1; }
