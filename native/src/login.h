/* The sign-in: the cinemas, and the code to be typed in elsewhere. */
#ifndef KP_LOGIN_H
#define KP_LOGIN_H
#include <SDL.h>

void login_key(SDL_Keycode k);     /* left and right: the cinemas */
void login_point(int x, int y);    /* pressed there */
void login_draw(void);
#endif
