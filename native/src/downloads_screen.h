/* The screen of what's kept on the device: a line for each, a press plays it, the cross at its end removes it. */
#ifndef KP_DOWNLOADS_SCREEN_H
#define KP_DOWNLOADS_SCREEN_H
#include "ui.h"

void kept_open(void);
void kept_close(void);
void kept_take(Result *r);        /* TAG_KEPT_POSTER */
int kept_key(SDL_Keycode k);      /* arrows, Return, Escape; 0: it was up or back, and there's nowhere to go here */
int kept_point(int x, int y);
void kept_drag(const Drag *d);
void kept_update(float dt);
void kept_draw(int focused);
#endif
