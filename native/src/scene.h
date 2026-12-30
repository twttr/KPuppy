/* What a screen shows and what a press on it does, without a place, a size, a finger or a focus: for the system's own views (views.h), which decide how it looks.
 * Only the screens of rows are described yet, and the menu's bar; the others are drawn. */
#ifndef KP_SCENE_H
#define KP_SCENE_H
#include "page.h"
#include "rows.h"

typedef struct {
    int id;                  /* a tile's, which may have no picture, is below 0 */
    int badge;               /* new episodes */
    const char *name, *picture; /* theirs whose they are: good till the app goes on */
} Cell;
typedef struct { const char *name; int row, n, waits; } Section; /* waits: what's in it isn't known yet */
typedef struct {
    int part;                /* of the menu */
    int row;                 /* the row whose first title is shown large at the top; -1: none */
    Cell top;                /* that title, with a wide picture */
    char facts[420];         /* about it */
    Section s[ROWS_MOST];
    int n;
} Scene;

int scene_native(void);      /* the system's views are used: there are such, and it's the view for fingers */
int scene_covers(void);      /* they're over the whole screen now, so nothing is to be drawn */
void scene_show(void);       /* hands them what there is now */

Cell scene_cell(int row, int k);
/* What was done with them. id: what was there when it was shown; if that's another now, nothing happens. */
int scene_press(int row, int k, int id); /* 1: it makes a new folder, whose name is to be asked for */
void scene_folder(const char *name);
Page *scene_hold(int row, int k, int id); /* the page behind a title's menu, or NULL; till the next one is asked for */
void scene_part(int part);   /* of the menu */
#endif
