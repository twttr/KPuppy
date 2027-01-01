/* Where in the app one is: which cinema, screen and part of the menu, and the signing in. It leads the screens from one to another and hands them the
 * cinemas' answers. The keys, fingers, the window and the drawing are main.c's, the menu's look menu.c's. */
#ifndef KP_APP_H
#define KP_APP_H
#include "cinema.h"

typedef enum { LOGIN, LOADING, HOME, GRID, SETTINGS, KEPT, TITLE, PLAYER, SCREENS } Screen;
/* The parts of the menu, as they're numbered; the last leads to the other cinema. */
enum { SEARCH_PART, HOME_PART, MOVIE_PART, SERIAL_PART, MORE_PART, LIVE_PART, MY_PART, KEPT_PART, SETTINGS_PART, OTHER_PART, PARTS };

extern struct App {
    Screen screen;
    int part;                 /* the one that's open */
    int touched;              /* a key or the pointer has been there since it was opened */
    int dirty;                /* something has changed: it's to be drawn anew */
    int code_shown, code_failed; /* signing in: the code is there, or the cinema didn't answer */
    char code[12];            /* the one that's shown to let another device in, "": none is */
    enum { AS_IT_IS, BEGINS, ENDS } sharing; /* the server is asked for a code, or to delete it all */
    char message[220];
    Uint32 message_until;
} A;

int part_there(int part);          /* this cinema has it */
const char *part_name(int part);
void app_enter(void);              /* the first part, or the sign-in */
void app_open(int part);           /* asks for the same one anew */
void app_to_cinema(const Cinema *c); /* unless one is at it */
void app_join(const char *code);   /* signs in with the code another device shows */
void app_take(Result *r);
void app_tick(Uint32 now);
Screen app_under(void);            /* the screen that's under a film, or left by a title's page */
const Item *app_about(void);       /* the title that the screen is about, or NULL */
#endif
