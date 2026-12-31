/* What's told to the system's own views of the rows, and what their presses do. */
#include "alone.h"
#include "app.h"
#include "grid.h"
#include "menu.h"
#include "scene.h"
#include "ui.h"
#include "views.h"

struct App A;
struct Ui U;
void grid_open(const char *type, const char *name, int genre) { (void)type; (void)name; (void)genre; snprintf(done, sizeof done, "catalogue"); }
void grid_list(int what, int id, const char *name) { (void)what; (void)id; (void)name; }
void grid_whole(const List *l, const char *name) { (void)l; snprintf(done, sizeof done, "all of %s", name); }
void grid_name(void) { assert(!"it's asked for by the views"); }
const char *part_name(int part) { static char s[9]; snprintf(s, sizeof s, "%d", part); return s; }
int part_there(int part) { return part != LIVE_PART; }
int menu_has_tabs(void) { return 1; }
int player_asked(void) { return 0; }
Screen app_under(void) { return TITLE; }
void app_open(int part) { A.part = part; }
Page *page_open(const Item *it, int similar) { static Page p; (void)similar; p.t.it.id = it->id; return &p; }
void page_close(Page *p) { (void)p; }
int title_pages(Page **to, int most) { static Page p; (void)most; return *to = &p, 1; }

static Scene shown;
static int there;
int views_there(void) { return 1; }
void views_show(const Scene *s, int bar, const char *said, int busy) { (void)bar; (void)said; (void)busy; if ((there = s != NULL)) shown = *s; }

static void answer(int tag, int a, const char *body)
{
    Result r = answer_of(tag, a, 200, body);
    rows_take(&r);
}

int main(void)
{
    alone();
    A.screen = HOME;
    rows_open(HOME_ROWS, "Главная");
    scene_show();
    assert(!there); /* the view for a TV's remote is drawn */
    U.touch = 1;
    answer(TAG_ROW, 0, "{\"items\":[]}");
    answer(TAG_ROW, 1, "{\"items\":[{\"id\":1,\"title\":\"a\",\"new\":0},{\"id\":2,\"title\":\"b\",\"new\":3,\"year\":1999}]}");
    scene_show();
    assert(there && shown.n == 6 && !shown.s[0].waits && shown.s[2].waits); /* an empty row isn't told of */
    assert(!shown.s[0].wide && !shown.beside_n && !shown.links_n && shown.s[2].whole && !shown.s[0].whole);
    Cell c = scene_cell(shown.s[0].row, 0);
    assert(c.id == 2 && c.badge == 3 && !strcmp(c.name, "b"));

    /* a press on what's no longer there does nothing */
    assert(!scene_press(1, 0, 7) && !scene_press(1, 5, 2) && !scene_press(0, 0, 2) && !scene_press(-1, 0, 2) && A.screen == HOME && !scene_hold(1, 0, 7));
    assert(scene_hold(1, 0, 2)->t.it.id == 2 && A.screen == HOME);
    assert(!scene_press(1, 0, 2) && !strcmp(done, "title 2") && A.screen == TITLE);
    scene_show();
    assert(there && shown.page && !shown.n && !scene_press(1, 0, 2) && !scene_hold(1, 0, 2)); /* its page is over the rows */

    A.screen = HOME;
    rows_open(MY_ROWS, "Моё");
    answer(TAG_ROW, 2, "{\"items\":[]}");
    assert(scene_press(2, 0, -1) == 1 && A.screen == HOME);
    scene_folder("  ");
    assert(jobs[jobs_n - 1].tag != TAG_NEW_FOLDER);
    scene_folder("g");
    assert(jobs[jobs_n - 1].tag == TAG_NEW_FOLDER);
    /* what was watched last, with where each was left: what's watched to the end isn't there, and nothing is shown before it's known */
    A.part = HOME_PART;
    rows_places_too = 1;
    disk_clear();
    rows_open(HOME_ROWS, "Главная");
    answer(TAG_ROW, 0, "{\"history\":[{\"item\":{\"id\":7,\"title\":\"film\"}},{\"item\":{\"id\":8,\"title\":\"series\"}},{\"item\":{\"id\":9,\"title\":\"over\"}}]}");
    scene_show();
    scene_show();
    assert(shown.s[0].waits && shown.s[0].wide && jobs[jobs_n - 1].a == 7 && jobs[jobs_n - 3].a == 9 && jobs[jobs_n - 4].tag != TAG_LEFT);
    answer(TAG_LEFT, 8, "{\"item\":{\"id\":8,\"seasons\":[{\"number\":2,\"episodes\":[{\"number\":1,\"duration\":3000,\"watching\":{\"status\":1}},{\"number\":2,\"duration\":3000,\"thumbnail\":\"frame\",\"watching\":{\"status\":0,\"time\":1500}}]}]}}");
    scene_show();
    assert(!shown.s[0].waits && shown.s[0].n == 3 && !scene_cell(0, 0).id);
    c = scene_cell(0, 1);
    assert(c.id == 8 && c.done == 50 && !strcmp(c.picture, "frame") && !strcmp(c.note, "Сезон 2, серия 2 · осталось 25 мин"));
    answer(TAG_LEFT, 7, "{\"item\":{\"id\":7,\"videos\":[{\"number\":1,\"duration\":7200,\"watching\":{\"status\":0,\"time\":60}}]}}");
    c = scene_cell(0, 0);
    assert(c.id == 7 && c.done == 0 && !strcmp(c.note, "осталось 1 ч 59 мин"));
    answer(TAG_LEFT, 9, "{\"item\":{\"id\":9,\"videos\":[{\"number\":1,\"duration\":7200,\"watching\":{\"status\":1}}]}}");
    assert(!scene_cell(0, 2).id && !scene_press(0, 2, 0) && A.screen == HOME);
    /* once something was watched only the first is asked for again */
    int was = jobs_n;
    scene_show();
    assert(jobs_n == was);
    rows_stale();
    rows_tick();
    was = jobs_n;
    scene_show();
    scene_show();
    assert(jobs_n == was + 1 && jobs[was].a == 7);

    A.part = SERIAL_PART;
    assert(scene_tab() == CATALOGUE_TAB && scene_to_tab(CATALOGUE_TAB) && A.part == MOVIE_PART && !scene_to_tab(CATALOGUE_TAB));
    scene_show();
    assert(shown.beside_n == 3 && !shown.links_n); /* no channels here */
    A.screen = HOME;
    scene_all(0); /* it has no list of a type behind it */
    assert(A.screen == HOME);
    scene_all(3);
    assert(!strcmp(done, "all of Популярные фильмы") && A.screen == TITLE);
    puts("scene: ok");
}
