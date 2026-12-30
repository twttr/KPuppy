/* The menu: a strip of glass at the top, or on a phone a bar at the foot with a list of the parts that have no place in it. */
#ifndef KP_MENU_H
#define KP_MENU_H
#include <SDL.h>

extern struct Menu {
    int on, pill;             /* whether it has the focus, and on which of the parts */
    int more;                 /* a phone's list of the other parts is open */
} M;

void menu_let_go(void);            /* the focus goes to the part that's open */
void menu_key(SDL_Keycode k);      /* arrows, and Return on the part that's open, which leads back to it */
int menu_point(int x, int y);      /* 1: there's a part to press; 0: it takes no press; -1: it isn't about the menu */
enum { MENU_TABS = 4, MENU_OTHERS = 6 };
extern const int menu_tabs[MENU_TABS], menu_others[MENU_OTHERS]; /* the parts that have a place in the bar, and those behind "more" */
const char *menu_other_name(int part); /* as it's called there */
int menu_has_tabs(void);           /* it's the bar at the foot, and it's shown */
void menu_update(float dt);
void menu_draw(void);              /* the strip */
void menu_draw_tabs(void);         /* the bar */
#endif
