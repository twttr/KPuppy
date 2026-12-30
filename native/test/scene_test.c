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
void grid_name(void) { assert(!"it's asked for by the views"); }
void about_facts(const Item *it, char *s, size_t cap) { snprintf(s, cap, "%d", it->year); }
int menu_has_tabs(void) { return 1; }
int player_asked(void) { return 0; }
Screen app_under(void) { return TITLE; }
void app_open(int part) { A.part = part; }
Page *page_open(const Item *it, int similar) { static Page p; (void)similar; p.t.it.id = it->id; return &p; }
void page_close(Page *p) { (void)p; }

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
    int was = jobs_n;
    scene_show();
    scene_show();
    assert(there && shown.n == 6 && !shown.s[0].waits && shown.s[2].waits); /* an empty row isn't told of */
    assert(shown.row == 1 && shown.top.id == 2 && !strcmp(shown.facts, "1999") && jobs_n == was + 1); /* its wide picture is asked for once */
    Cell c = scene_cell(shown.s[0].row, 0);
    assert(c.id == 2 && c.badge == 3 && !strcmp(c.name, "b"));

    /* a press on what's no longer there does nothing */
    assert(!scene_press(1, 0, 7) && !scene_press(1, 5, 2) && !scene_press(0, 0, 2) && !scene_press(-1, 0, 2) && A.screen == HOME && !scene_hold(1, 0, 7));
    assert(scene_hold(1, 0, 2)->t.it.id == 2 && A.screen == HOME);
    assert(!scene_press(1, 0, 2) && !strcmp(done, "title 2") && A.screen == TITLE);
    scene_show();
    assert(!there && !scene_press(1, 0, 2));

    A.screen = HOME;
    rows_open(MY_ROWS, "Моё");
    answer(TAG_ROW, 2, "{\"items\":[]}");
    assert(scene_press(2, 0, -1) == 1 && A.screen == HOME);
    scene_folder("  ");
    assert(jobs[jobs_n - 1].tag != TAG_NEW_FOLDER);
    scene_folder("g");
    assert(jobs[jobs_n - 1].tag == TAG_NEW_FOLDER);
    puts("scene: ok");
}
