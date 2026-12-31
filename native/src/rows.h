/* What the rows of the home screen and of the menu's other parts hold, and what can be done with it. How it's shown, moved and pointed at is
 * home.c's: nothing here knows of a focus, a finger or a place on the screen, so another way to show it needs only this. */
#ifndef KP_ROWS_H
#define KP_ROWS_H
#include "cinema.h"

enum { TAG_ROW = 20, TAG_DETAILS, TAG_CHANGED, TAG_NEW_FOLDER, TAG_LEFT, ROWS_TAGS }; /* its answers'; home.c's own begin at the last */
enum { NO_ROWS, HOME_ROWS, MOVIE_ROWS, SERIAL_ROWS, MORE_ROWS, MY_ROWS, SEARCH_ROWS, ROWS_MOST = 10 }; /* the last: no part has more of them */

typedef struct {
    const char *title;       /* in Russian, for T() */
    List list;               /* what: 0: types[]. Of genres, collections, folders and types it's tiles, their ids below 0 */
    int places;              /* it's what was watched last, see rows_places() */
    int part;                /* NEWS, REST: only the series with new episodes, or without: two rows of one list, one after the other */
    Item *items;
    int n, state;            /* state: 0 asked, 1 there, 2 empty or failed: it's not to be shown */
    int times;               /* how often its titles were changed under it */
    int old;                 /* what it had the last time, till the cinema answers */
} Row;
extern Row *rows; /* those that are open */
extern int rows_n;

/* Set before rows_open(): Home begins with what was watched last, series too, each with the place where it was left. Else with the films not watched to their end. */
extern int rows_places_too;

void rows_open(int which, const char *name); /* asks for them, anew if they're open; what's on the disk is there at once. NO_ROWS: only lets go of those there. name: the part's */
void rows_forget(void);            /* what's still asked for no longer matters */
int rows_known(void);              /* 1: enough of them to be shown, so nothing will move under the focus; 0: not yet; -1: the cinema didn't answer; -2: it has nothing there */
int rows_asked(const Result *r);   /* an API answer they still wait for */
unsigned rows_take(const Result *r); /* a bit for each row that has other titles now */
void rows_stale(void);             /* what the account has watched or keeps has changed */
void rows_tick(void);              /* while they're shown: asks anew for what has changed */

enum { PLACES_MOST = 20 };
void rows_places(int row);         /* asks for where its titles were left, of the first PLACES_MOST: what isn't known yet, and what has changed. Then it's in each Item */
int rows_placed(int row, int k);   /* 1: it's to be shown; 0: not yet; -1: it's watched, or too far down */

/* What can be done with the k-th in a row. */
int rows_details(int row, int k);  /* the rest about it is asked for, once; 1: it was on the disk */
void rows_choose(int row, int k);  /* opens a title's page, or a tile's catalogue, list or the naming of a new folder */
int rows_can_remove(int row, int k); /* it's a folder, or in the history */
void rows_remove(int row, int k);  /* for good */
void rows_new_folder(const char *name);
#endif
