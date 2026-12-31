/* The settings' screen. */
#ifndef KP_SETTINGS_SCREEN_H
#define KP_SETTINGS_SCREEN_H
#include "ui.h"

void settings_open(void); /* asks the cinema anew */
void settings_press(int row, int k); /* pressed in a system's own view: chooses the k-th option, turns the switch, or signs out at once */
int settings_key(SDL_Keycode k); /* arrows, Return, Escape; 0: it was up or back, and there's nowhere to go here */
int settings_point(int x, int y);
void settings_drag(const Drag *d);
void settings_update(float dt);
void settings_draw(int focused);
#endif
