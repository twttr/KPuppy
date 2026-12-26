/* The home screen: rows of titles, and of tiles that lead to catalogues, collections and folders. The menu's other parts that have rows, too. */
#ifndef KP_HOME_H
#define KP_HOME_H
#include "gfx.h"
#include "ui.h"
#include "cinema.h"

enum { TAG_HOME = 20 }; /* its answers' tags begin here, and end before player.h's */

enum { NO_ROWS, HOME_ROWS, MOVIE_ROWS, SERIAL_ROWS, MORE_ROWS, MY_ROWS };
void home_open(int which, const char *name); /* asks for them, anew if they're open; NO_ROWS: only lets go of those there. name: the part's */
int home_known(void);            /* 1: enough of them to be shown, so nothing will move under the focus; 0: not yet; -1: the cinema didn't answer; -2: it has nothing there */
void home_forget(void);          /* what's still asked for no longer matters */
int home_asked(const Result *r); /* an API answer it still waits for */
void home_take(Result *r, int touched); /* touched: a key or the pointer has been there since they were opened */
const Item *home_item(void);     /* what's in focus, or NULL; a tile's id is below 0 */
Tex *home_poster(void);          /* its poster, if it's there */
int home_details(void);          /* the rest about it is asked for, once; 1: it was on the disk */
/* Arrows, and Return, which may open a title's page or a list. 0: the key leads out. */
int home_key(SDL_Keycode k);
int home_drag(const Drag *d);    /* 0: there's nothing to move */
int home_point(int x, int y);    /* 1: something takes a click there */
void home_red(void);             /* the red key: a folder goes, or a title from the history */
void home_tick(void);            /* while it's shown: asks anew for what has changed */
void home_update(float dt, int focus); /* focus: it isn't in the menu */
void home_draw(void);
#endif
