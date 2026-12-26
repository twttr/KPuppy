/* The settings' screen: what KinoPub keeps for this TV, what the app keeps itself, and the account. */
#ifndef KP_SETTINGS_H
#define KP_SETTINGS_H
#include "net.h"

enum { TAG_SETTINGS = 80 }; /* its answers' tags begin here, and end before title.h's */

typedef struct {
    char quality[8]; /* of a film nothing else was chosen for; the next lower where it lacks it */
    int adaptive;    /* streams that follow the network's speed */
    int watching;    /* what's being watched is on the home screen */
} Settings;
extern Settings settings;

void settings_init(const char *data_dir);
void settings_open(void); /* asks KinoPub anew */
void settings_take(Result *r);
int settings_key(SDL_Keycode k); /* arrows, Return, Escape; 0: it was up or back, and there's nowhere to go here */
int settings_point(int x, int y);
void settings_update(float dt);
void settings_draw(int focused);

void sign_out(void); /* main.c's */
#endif
