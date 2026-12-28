/* The picture behind everything: of the title in focus, under the words of the screen. */
#ifndef KP_PICTURE_H
#define KP_PICTURE_H
#include "net.h"

enum { TAG_PICTURE = 1 };

void picture_start(void);          /* once there's something to draw with, and before net_start() */
void picture_want(Uint32 now);     /* once the focus rests, its picture is asked for */
void picture_take(Result *r);
void picture_forget(void);         /* what's asked for no longer matters */
void picture_turned(void);         /* the screen has another form */
void picture_update(float dt);
int picture_fades(void);
float picture_blurred(void);       /* how blurred it's shown */
float picture_in(void);            /* how far it has come in, in as many steps as are worth a new backdrop */
void picture_behind(float in);     /* what glass refracts, and what's shown of a blurred picture */
void picture_draw(float shade);    /* the same on the screen; shade: 1, or less for a darker picture */
#endif
