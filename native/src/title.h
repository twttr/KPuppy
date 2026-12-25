/* The page of a title: its words, what can be done with it, its episodes and what's like it. Pages open over one another. */
#ifndef KP_TITLE_H
#define KP_TITLE_H
#include "kinopub.h"

enum { TAG_TITLE = 100 }; /* its answers' tags begin here */

void title_open(const Item *it);
void title_close(void);        /* all the pages */
const Item *title_item(void);  /* the page on top, or NULL */
void title_refresh(void);      /* what's watched may have changed */
int title_asked(const Result *r); /* an API answer for a page still open */
void title_take(Result *r);
void title_key(SDL_Keycode k); /* arrows, Return, and Escape for Back, which closes the page in the end */
int title_yellow(void);        /* 1: it did something here */
int title_point(int x, int y); /* 1: something takes a click there */
void title_update(float dt);
void title_draw(void);
float title_down(void);        /* 0 to 1: gone down from the title's words */

/* main.c's */
void message(const char *s, Uint32 ms);
void play_title(const Item *it, int season, int video); /* video 0: whatever is next */
void play_trailer(const Item *it, const char *url);
#endif
