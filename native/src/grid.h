/* Posters in rows of seven: the catalogue with its filters, the search with its keyboard, any other list, and the TV channels.
 * And the keyboard alone, for a new folder's name. */
#ifndef KP_GRID_H
#define KP_GRID_H
#include "cinema.h"
#include "ui.h"

enum { TAG_GRID = 60 /* catalogue.h's first */ }; /* its answers' tags begin here, and end before settings.h's */

/* type: a List's, and it's to stay; name: how it's called; genre 0: all. */
void grid_open(const char *type, const char *name, int genre);
void grid_part(const char *type, const char *name); /* the same as a part of the menu, for a system's own views */
void grid_search(void);          /* with the words of the last time */
void grid_list(int what, int id, const char *name); /* KP_COLLECTION or KP_FOLDER */
void grid_whole(const List *l, const char *name);  /* all of that list */
void grid_channels(void);
void grid_channel_stays(void);     /* the one that plays is among the ones watched last */
void grid_next_channel(int way);  /* the one after or before that plays */
void grid_name(void);            /* a new folder of bookmarks */
void grid_close(void);
const Item *grid_item(void);      /* the title in focus, or NULL */
int grid_is_open(void);
int grid_asks_name(void);        /* it's a new folder's name with fingers: a window over the screen it was asked for from */
int grid_is_part(void);          /* it's the search or the channels, parts of the menu */
int grid_asked(const Result *r); /* an API answer it still waits for */
void grid_take(Result *r);
/* Arrows, Return (which may open a title's page), and Escape for Back. 0: the key leads out. */
int grid_key(SDL_Keycode k);
int grid_typing(void);           /* the TV's own keyboard types into the search */
void grid_type(const char *s);   /* NULL: the last letter goes; "": all of them */
int grid_drag(const Drag *d);    /* 0: there's nothing to move */
int grid_point(int x, int y);    /* 1: something takes a click there */
void grid_choose(int k);          /* pressed in a system's own view: opens the title, or plays the channel */
void grid_red(void);             /* the red key: takes a title out of the folder that's shown */
int grid_tick(Uint32 now);       /* asks once the typing rests; 1: to be drawn anew */
void grid_update(float dt);
void grid_draw(int focused);
#endif
