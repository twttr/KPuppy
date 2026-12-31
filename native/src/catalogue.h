/* What the grid of posters holds: the catalogue with its filters, the search, any other list, the TV channels, and a new folder's name while it's typed.
 * How it's shown, moved and pointed at is grid.c's: nothing here knows of a focus, a finger or a place on the screen. */
#ifndef KP_CATALOGUE_H
#define KP_CATALOGUE_H
#include "cinema.h"

enum { TAG_TITLES = 60, TAG_GENRES, TAG_COUNTRIES, TAG_CHANGE, CATALOGUE_TAGS }; /* its answers'; grid.c's own begin at the last */
enum { CATALOGUE = 1, SEARCH, LIST, CHANNELS, NAMING }; /* open */
enum { GENRE, COUNTRY, YEAR, RATING, QUALITY, STATUS, SORT, FILTERS };

typedef struct {
    int open;                 /* what it is, 0: closed */
    int serial;               /* another one each time it's opened */
    int times;                /* how often it was emptied: what was in it is no more */
    char name[160];
    List wanted;              /* all but the search */
    Item *items;
    int n, page, more, asked, failed; /* page: the last one there; more: there's a next */
    int pick[FILTERS];        /* the genre's and the country's are their ids */
    char q[160];              /* what's typed */
    Uint32 typed;             /* when, till it's looked for */
    int looked_for;           /* q's answer is here or on its way */
    int changing;             /* an answer to a change of the bookmarks is awaited */
} Catalogue;
extern Catalogue G; /* to be read; it's changed by what follows */

/* type: a List's, and it's to stay; name: how it's called; genre 0: all. */
void catalogue_open(const char *type, const char *name, int genre);
void catalogue_part(const char *type, const char *name); /* a part of the menu: as it was left, if that's not long ago */
void catalogue_list(int open, List list, const char *name); /* LIST or CHANNELS */
void catalogue_search(void);       /* with the words of the last time */
void catalogue_name(void);         /* a new folder's */
void catalogue_close(void);
int catalogue_asked(const Result *r); /* an API answer it still waits for */
void catalogue_take(const Result *r);
int catalogue_tick(Uint32 now);    /* looks for what was typed, once the typing rests; 1: it does so now */

/* What can be done with it. */
void catalogue_more(void);         /* asks for the next page, or for the same again after a failure */
void catalogue_choose(int k);      /* opens a title's page, or plays a channel */
int catalogue_folder(void);        /* the folder of bookmarks that's shown, or 0 */
void catalogue_remove(int k);      /* takes a title out of that */
void catalogue_look_for(const char *s); /* in place of what's typed */
void catalogue_stale(void);        /* what's in a folder of bookmarks has changed */
void catalogue_type(const char *s); /* NULL: the last letter goes; "": all of them */
int catalogue_named(void);         /* something was typed */
void catalogue_create(void);       /* the folder of that name */

/* The filters; the options of each are counted from 0. */
int filter_there(int f);
int filter_options(int f);
int filter_now(int f);             /* the option that's chosen */
void filter_choose(int f, int option);
const char *option_name(int f, int option);
const char *filter_name(int f);    /* what's chosen, or what the filter is of */
#endif
