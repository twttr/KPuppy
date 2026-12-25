/* Posters in rows of seven: the catalogue with its filters, the search with its keyboard, any other list, and the TV channels.
 * And the keyboard alone, for a new folder's name. */
#ifndef KP_GRID_H
#define KP_GRID_H
#include "kinopub.h"

enum { TAG_GRID = 60 }; /* its answers' tags begin here, and end before settings.h's */

/* type: KinoPub's ("movie"); name: how it's called; genre 0: all. */
void grid_open(const char *type, const char *name, int genre);
void grid_search(void);          /* with the words of the last time */
void grid_list(const char *path, const char *name); /* path: what KinoPub is asked for, but the page */
void grid_channels(void);
void grid_name(void);            /* a new folder of bookmarks */
void grid_close(void);
int grid_is_open(void);
int grid_is_part(void);          /* it's the search or the channels, parts of the menu */
int grid_asked(const Result *r); /* an API answer it still waits for */
void grid_take(Result *r);
/* Arrows, Return (which may open a title's page), and Escape for Back. 0: the key leads out. */
int grid_key(SDL_Keycode k);
int grid_typing(void);           /* the TV's own keyboard types into the search */
void grid_type(const char *s);   /* NULL: the last letter goes */
int grid_point(int x, int y);    /* 1: something takes a click there */
void grid_red(void);             /* the red key: takes a title out of the folder that's shown */
int grid_changed(void);          /* the folder has lost a title since it was opened */
void part_again(void);           /* main.c: asks for the rows anew and comes back to the same place */
int grid_tick(Uint32 now);       /* asks once the typing rests; 1: to be drawn anew */
void grid_update(float dt);
void grid_draw(int focused);
/* KinoPub's type of the genres that titles of a type have. */
const char *grid_genres(const char *type);
#endif
