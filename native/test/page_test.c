/* A title's page with no screen, no network and no focus: page.c alone. */
#include "alone.h"
#include "page.h"
#include "catalogue.h"
#include "player.h"
#include "app.h"
#include "scene.h"
#include "../platform/tell.h"
#include "cJSON.h"

static int stale;
int film_voice(int id, const char *key, const Play *p) { (void)id; (void)key; (void)p; return 0; }
void film_key(const Track *t, char *out, size_t cap) { (void)t; (void)cap; *out = 0; }
void rows_stale(void) { stale++; }
void play_title(const Item *it, int season, int video) { snprintf(done, sizeof done, "plays %d %d %d", it->id, season, video); }
void play_title_anew(const Item *it, int season, int video) { snprintf(done, sizeof done, "anew %d %d %d", it->id, season, video); }
void play_trailer(const Item *it, const char *url) { snprintf(done, sizeof done, "trailer %d %s", it->id, url); }

/* what the pages lie in, for tell.c */
struct App A;
static Page *open_now;
static int grid_open_now;
int title_pages(Page **to, int most) { (void)most; return open_now ? *to = open_now, 1 : 0; }
void title_back_to(int page) { (void)page; open_now = NULL; }
int player_asked(void) { return 0; }
Screen app_under(void) { return open_now ? TITLE : HOME; }
const char *part_name(int part) { (void)part; return ""; }
int scene_tab(void) { return 0; }
const char *scene_tab_name(int tab) { (void)tab; return ""; }
void tell_downloads(cJSON *in) { (void)in; }
void tell_settings(cJSON *in) { (void)in; }
void tell_film(cJSON *in) { (void)in; }
int video_casts(void) { return 0; }
int scene_native(void) { return 1; }
int scene_list(void) { return grid_open_now; }
void scene_back(void) { grid_open_now = 0; A.screen = HOME; }
Catalogue G;
int filter_there(int f) { return f != STATUS; }
int filter_options(int f) { return f + 2; }
int filter_now(int f) { return f == YEAR; }
const char *filter_name(int f) { return f == YEAR ? "2020" : "any"; }
const char *option_name(int f, int k) { (void)f; return k ? "one" : "any"; }
void filter_choose(int f, int option) { snprintf(done, sizeof done, "filter %d %d", f, option); }
void catalogue_look_for(const char *s) { snprintf(done, sizeof done, "looks for %s", s); }
void catalogue_more(void) { snprintf(done, sizeof done, "more"); }
void catalogue_stale(void) {}
Cell scene_cell(int row, int k) { (void)row; (void)k; return (Cell){ 0 }; }
Page *scene_hold(int row, int k, int id) { (void)row; (void)k; (void)id; return NULL; }

/* That part of what the system's views are told of the page, as text. */
static const char *told(const char *name)
{
    static char *s;
    const char *now = tell(&(Scene){ .page = open_now }, 0, "", 0);
    static cJSON *all;
    if (now) cJSON_Delete(all), all = cJSON_Parse(now);
    free(s);
    return s = cJSON_PrintUnformatted(cJSON_GetObjectItem(cJSON_GetObjectItem(all, "page"), name));
}

static void answer(int tag, int a, int status, const char *body)
{
    Result r = answer_of(tag, a, status, body);
    page_take(&r);
}

static const char *says(const Page *p, int what)
{
    static char s[160];
    page_says(p, what, s, sizeof s);
    return s;
}

static int in_menu(const Page *p, int action)
{
    int what[PAGE_ACTIONS];
    for (int k = 0, n = page_menu(p, what); k < n; k++) if (what[k] == action) return 1;
    return 0;
}

#define SERIAL(first, second) "{\"item\":{\"id\":7,\"title\":\"s\",\"type\":\"serial\",\"director\":\"А Б\",\"cast\":\"В Г, Д Е\",\"seasons\":[" \
    "{\"number\":1,\"episodes\":[{\"id\":1,\"number\":1,\"duration\":3000," first "},{\"id\":2,\"number\":2,\"duration\":3000," second "}]}," \
    "{\"number\":2,\"episodes\":[{\"id\":3,\"number\":1,\"duration\":3000,\"watched\":-1,\"watching\":{\"status\":-1,\"time\":0}}]}]}}"
#define SEEN_ONE "\"watched\":1,\"watching\":{\"status\":1,\"time\":0}"
#define NOT_SEEN "\"watched\":-1,\"watching\":{\"status\":-1,\"time\":0}"
#define MIDWAY "\"watched\":0,\"watching\":{\"status\":0,\"time\":600}"
#define FILM(watching) "{\"item\":{\"id\":9,\"title\":\"f\",\"type\":\"movie\",\"videos\":[{\"id\":5,\"number\":1,\"duration\":6000," watching "}]}}"

int main(void)
{
    alone();

    /* a series: its seasons, its people, and what's next */
    Page *p = page_open(&(Item){ .id = 7, .serial = 1 }, 1);
    assert(!in_menu(p, PLAY) && !p->answers);
    answer(TAG_PAGE, 0, 200, SERIAL(SEEN_ONE, NOT_SEEN));
    assert(p->answers == 1 && p->episodes_times == 1 && p->seasons_n == 2 && p->season_at[1] == 2 && p->season_at[2] == 3 && page_episodic(p));
    assert(p->people == 4 && p->person[1].directs && !strcmp(p->person[3].name, "Д Е") && page_can(p, PEOPLE));
    page_do(p, PLAY);
    assert(!strcmp(done, "plays 7 1 2") && !page_can(p, ANEW) && !page_can(p, SEEN) && in_menu(p, SEEN));
    answer(TAG_PAGE, 0, 200, SERIAL(SEEN_ONE, MIDWAY));
    assert(p->answers == 2 && p->episodes_times == 1 && page_can(p, ANEW)); /* the same episodes, one begun */
    page_do(p, ANEW);
    assert(!strcmp(done, "anew 7 1 2"));

    /* the same for the system's views */
    open_now = p;
    A.screen = TITLE;
    assert(!strcmp(told("main"), "[[0,\"Продолжить: серия 2\",1]]") && !strcmp(told("seasons"), "[[\"Сезон 1\",\"Изменить отметку у всего сезона 1\"],[\"Сезон 2\",\"Изменить отметку у всего сезона 2\"]]"));
    assert(strstr(told("episodes"), "[1,0,20,0,-1,\"Серия 2\",\"50 мин · осталось 40 мин\",") && !strcmp(told("next"), "1") && !strcmp(told("people"), "[[1,\"А Б\"],[0,\"В Г\"],[0,\"Д Е\"]]"));
    tell_do(ANEW);
    assert(!strcmp(done, "anew 7 1 2"));
    tell_episode(2, EPISODE_PLAY);
    assert(!strcmp(done, "plays 7 2 1"));
    tell_episode(3, EPISODE_PLAY); /* there's none */
    tell_like(0, 5);
    tell_offer(0); /* nothing can be kept here */
    assert(!strcmp(done, "plays 7 2 1") && !told("offer"));

    /* an episode is marked at once, one at a time, and unmarked when it wasn't done */
    page_episode_do(p, 2, EPISODE_SEEN);
    int was = jobs_n;
    page_episode_do(p, 0, EPISODE_SEASON);
    page_do(p, GOOD);
    assert(p->t.ep[2].seen && p->busy && jobs_n == was);
    answer(TAG_SEEN, 2, 500, "");
    assert(!p->t.ep[2].seen && !p->busy && !stale && !strncmp(done, "says ", 5));
    page_episode_do(p, 0, EPISODE_SEASON);
    answer(TAG_SEEN, -1, 200, "{}");
    assert(stale == 1 && jobs[jobs_n - 1].tag == TAG_PAGE); /* it's asked what's watched now */

    /* "will watch" waits for the list */
    was = jobs_n;
    page_do(p, FOLLOW);
    assert(jobs_n == was && !p->followed);
    answer(TAG_FOLLOWED, 0, 200, "{\"items\":[{\"id\":7,\"title\":\"s\"}]}");
    assert(p->followed);
    page_do(p, FOLLOW);
    assert(!p->followed && p->busy);
    answer(TAG_FOLLOW, 0, 0, "");
    assert(p->followed && !p->busy);

    /* what's similar, without itself; then a person's, and what comes late for the first question is dropped */
    answer(TAG_LIKE, 0, 200, "{\"items\":[{\"id\":7,\"title\":\"s\"},{\"id\":8,\"title\":\"x\"}]}");
    assert(p->like_n == 1 && p->like[0].id == 8 && p->like_times == 1);
    Result late = answer_of(TAG_LIKE, 0, 200, "{\"items\":[]}");
    page_person(p, 3);
    page_take(&late);
    assert(p->like_n == 1 && p->like_times == 1);
    answer(TAG_LIKE, 103, 200, "{\"items\":[{\"id\":20,\"title\":\"y\"},{\"id\":21,\"title\":\"z\"}]}");
    assert(p->like_n == 2 && !strcmp(p->who, "Д Е"));
    page_person(p, 0);
    answer(TAG_LIKE, 200, 0, "");
    assert(p->like_n == 2 && p->like_times == 2); /* no answer: what's there stays */

    /* the folders are there once it's known which of them have it */
    answer(TAG_IN_FOLDERS, 0, 200, "{\"folders\":[]}");
    page_do(p, FOLDERS);
    answer(TAG_FOLDERS, 0, 200, "{\"items\":[{\"id\":1,\"title\":\"a\",\"count\":3},{\"id\":2,\"title\":\"b\",\"count\":0}]}");
    assert(p->folders_n == 2 && !p->folders_times && p->busy);
    answer(TAG_IN_FOLDERS, 1, 200, "{\"folders\":[{\"id\":1,\"title\":\"a\"}]}");
    assert(p->folders_times == 1 && !p->busy && p->folders[0].has && !p->folders[1].has);
    page_folder(p, 1);
    assert(p->folders[1].has && p->folders[1].count == 1);
    answer(TAG_FOLDER, 1, 500, "");
    assert(!p->folders[1].has && !p->folders[1].count && p->in_folder);

    /* a film in a menu: out of the history only when it's in it; each page has its own answers */
    Page *film = page_open(&(Item){ .id = 9 }, 0);
    answer(TAG_PAGE, 0, 200, FILM(NOT_SEEN));
    assert(film->answers == 1 && p->t.it.id == 7 && !page_episodic(film) && page_can(film, SEEN) && !in_menu(film, REMOVE));
    assert(strcmp(says(film, PLAY), "Смотреть") == 0);
    answer(TAG_PAGE, 0, 200, FILM(MIDWAY));
    assert(!strcmp(says(film, PLAY), "Продолжить с 10:00") && in_menu(film, REMOVE));
    page_do(film, REMOVE);
    late = answer_of(TAG_REMOVED, 0, 200, "{}");
    page_take(&late);
    assert(film->removed && !p->removed);
    page_close(film);
    assert(!page_asked(&late) && p->answers >= 2);
    int before = stale;
    page_take(&late);
    assert(stale == before + 1); /* the home screen hears of it all the same */
    page_close(p);

    /* what's told of the titles in a grid, and what's asked of them */
    open_now = NULL;
    grid_open_now = 4;
    A.screen = GRID;
    G = (Catalogue){ .open = CATALOGUE, .serial = 4, .more = 1 };
    const char *all = tell(&(Scene){ .grid = 1, .title = "Фильмы" }, 0, "", 0);
    assert(strstr(all, "\"pages\":[-4]") && strstr(all, "\"name\":\"2020\",\"now\":1") && strstr(all, "\"options\":[\"any\",\"one\",\"one\"") && strstr(all, "Ничего не нашлось"));
    tell_filter(YEAR, 1);
    assert(!strcmp(done, "filter 2 1"));
    tell_filter(YEAR, 9);
    tell_filter(FILTERS, 0);
    tell_search("a"); /* it's no search */
    assert(!strcmp(done, "filter 2 1"));
    tell_more();
    assert(!strcmp(done, "more"));
    tell_back_to(0);
    assert(!grid_open_now && A.screen == HOME);
    puts("a title's page: ok");
    return 0;
}
