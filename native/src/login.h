/* The sign-in: the cinemas, and the code to be typed in elsewhere; or the keys for a code that another of one's devices shows. */
#ifndef KP_LOGIN_H
#define KP_LOGIN_H
#include <SDL.h>

int login_key(SDL_Keycode k);      /* arrows, Return, Escape. 0: back, and there's nowhere to go here */
int login_digit(SDL_Keycode k);    /* 1: it's one, for the code */
void login_point(int x, int y);    /* pressed there */
void login_joined(int status);     /* what came of the code, as shared_join() has it */
void login_draw(void);
#endif
