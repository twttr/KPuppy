/* What a screen shows and what a press on it does, without a place, a size, a finger or a focus: for the system's own views (views.h), which decide how it looks.
 * Only the screens of rows and of posters, the titles' pages and the menu are described yet; the others are drawn. */
#ifndef KP_SCENE_H
#define KP_SCENE_H
#include "page.h"
#include "rows.h"

/* The menu for a hand has four parts; the rest of app.h's lie within them. */
enum { HOME_TAB, CATALOGUE_TAB, MY_TAB, SEARCH_TAB, TABS };

typedef struct {
    int id;                  /* a tile's, which may have no picture, is below 0. 0: there's nothing here to show, but the numbers go on */
    int badge;               /* new episodes */
    int done;                /* of 100, where it was left; -1: it isn't told */
    const char *name, *picture; /* theirs whose they are: good till the app goes on */
    char note[120];          /* a second line: "Сезон 1, серия 3 · осталось 21 мин", "Названий: 5" */
} Cell;
typedef struct {
    const char *name;
    int row, n;              /* n: of its cells, those with nothing to show too */
    int waits;               /* what's in it isn't known yet */
    int wide;                /* the pictures are frames, not posters */
    int whole;               /* there's more of it: scene_all() */
} Section;
enum { GRID_ROW = -1 };
typedef struct {
    const Page *page;        /* a title's, over the rows: there's nothing else then */
    int kept, settings;      /* it's the screen of those */
    int grid;                /* there's G too, whose titles are the cells of the row GRID_ROW; of a search with no words there are rows as well */
    const char *title;
    int part;                /* of app.h's */
    int beside[4], beside_n; /* the parts of this tab, one of which is open; 0: it has no others */
    int links[3], links_n;   /* the parts that are gone to from here */
    Section s[ROWS_MOST];
    int n;
} Scene;

int scene_native(void);      /* the system's views are used: there are such, and it's the view for fingers */
int scene_covers(void);      /* they're over the whole screen now, so nothing is to be drawn */
void scene_show(void);       /* hands them what there is now */

enum { KEPT_LIST = 1000001, SETTINGS_LIST };
int scene_list(void);        /* what lies over the rows: G by its number, what's kept on the device or the settings; 0: nothing */
void scene_back(void);       /* out of it: to the rows, or from a part to Home */

int scene_tab(void);         /* the one that's open */
const char *scene_tab_name(int tab);
Cell scene_cell(int row, int k);
/* What was done with them. id: what was there when it was shown; if that's another now, nothing happens. */
int scene_press(int row, int k, int id); /* 1: it makes a new folder, whose name is to be asked for */
void scene_play(int row, int k, int id); /* at once, without its page */
void scene_folder(const char *name);
Page *scene_hold(int row, int k, int id); /* the page behind a title's menu, or NULL; till the next one is asked for */
void scene_all(int row);     /* the whole list the row is the beginning of */
void scene_part(int part);
int scene_to_tab(int tab);   /* 0: it's open already, at its beginning */
#endif
