/* The settings' screen: what the cinema keeps for this TV, what the app keeps itself, and the account. */
#ifndef KP_SETTINGS_H
#define KP_SETTINGS_H
#include "net.h"
#include "ui.h"

enum { TAG_SETTINGS = 80 }; /* its answers' tags begin here, and end before title.h's */

typedef struct {
    char quality[8]; /* of a film nothing else was chosen for; the next lower where it lacks it */
    int adaptive;    /* streams that follow the network's speed */
    int watching;    /* what's being watched is on the home screen */
    int skips;       /* introdb.app is asked where an episode's intro and credits are */
    char voice[8], subs[8]; /* the languages for titles nothing was chosen for; "": the first voice, no subtitles */
    int subs_size, subs_place, subs_back; /* how subtitles look, see player.c */
    int view;        /* 0 as the device is, 1 for a TV, 2 for fingers */
    int reminded;    /* the day (since 1970) it last said that the subscription ends */
    int channel[12]; /* the ones watched last, the latest first; 0: no more */
} Settings;
extern Settings settings;

void settings_init(const char *data_dir);
void settings_save(void);
void settings_channel(int id); /* it's being watched */
void settings_open(void); /* asks the cinema anew */
void settings_remind(void); /* says so when the subscription is about to end, once a day */
void settings_take(Result *r);
int settings_key(SDL_Keycode k); /* arrows, Return, Escape; 0: it was up or back, and there's nowhere to go here */
int settings_point(int x, int y);
void settings_drag(const Drag *d);
void settings_update(float dt);
void settings_draw(int focused);

void sign_out(void); /* main.c's */
#endif
