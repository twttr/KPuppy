/* The page of a title: its words, what can be done with it, its episodes and what's like it. Pages open over one another. */
#ifndef KP_TITLE_H
#define KP_TITLE_H
#include "cinema.h"
#include "ui.h"

enum { TAG_TITLE = 100 }; /* its answers' tags begin here */

void title_open(const Item *it);
void title_menu_open(const Item *it); /* what can be done with it, over the screen that's there */
int title_menu(void);          /* it's open: keys and the pointer are its own */
void title_menu_draw(void);
const Item *title_like(void);  /* the similar title in focus, or NULL */
void title_close(void);        /* all the pages */
const Item *title_item(void);  /* the page on top, or NULL */
struct Page;
int title_pages(struct Page **to, int most); /* those that are open, the one on top first */
void title_back_to(int page);  /* closes those over the one with that serial; if there's none, all */
void title_refresh(void);      /* what's watched may have changed */
int title_asked(const Result *r); /* an API answer for a page still open */
void title_take(Result *r);
void title_offer(const Result *r); /* TAG_OFFER */
void title_key(SDL_Keycode k); /* arrows, Return, and Escape for Back, which closes the page in the end */
int title_on_episode(void);
void title_hold(void);         /* opens what can be done with the episode in focus */
int title_yellow(void);        /* 1: it did something here */
int title_drag(const Drag *d); /* 0: there's nothing to move */
int title_point(int x, int y); /* 1: something takes a click there */
void title_update(float dt);
void title_draw(void);
float title_down(void);        /* 0 to 1: gone down from the title's words */

/* app.c's and rows.c's */
void message(const char *s, Uint32 ms);
void catalogue_stale(void); /* what's in a folder of bookmarks has changed */
void rows_stale(void); /* what the account has watched or keeps has changed */
#endif
