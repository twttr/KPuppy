/* A screen shown by the system's own views in place of what's drawn here. It's a part of a system's folder, as platform.h and video.h are; those
 * that have no such views share platform/no_views.c. All on the main thread. */
#ifndef KP_VIEWS_H
#define KP_VIEWS_H
#include "net.h"
#include "scene.h"

enum { TAG_VIEWS = 10 }; /* the pictures they ask for */

int views_there(void);           /* 1: this system has them. 0: nothing below is called */
int views_beside(void);          /* 1: their menu lies beside what's drawn, which gets the rest of the window; 0: over it */
/* s: what's to be shown, over all that's drawn; NULL: nothing is. bar: the menu's bar is at the foot, over what's drawn too. said: a message
 * over the screen, or "". busy: something is awaited, and nothing can be pressed. What's as it was costs next to nothing. */
void views_show(const Scene *s, int bar, const char *said, int busy);
void views_wait(int ms);         /* the thread is theirs so long, or till something has happened: they scroll only then */
void views_take(Result *r);      /* a picture; it may be kept, then r->rgba is NULL */
#endif
