/* The screen of what's kept on the device: a line for each, a press plays it, the cross at its end removes it. */
#ifndef KP_DOWNLOADS_SCREEN_H
#define KP_DOWNLOADS_SCREEN_H
#include "downloads.h"
#include "ui.h"

void kept_open(void);
void kept_close(void);
void kept_take(Result *r);        /* TAG_KEPT_POSTER */
/* One of them in words, for a system's own views too. */
void kept_about(const Download *d, char *s, size_t cap); /* the episode, the quality, the voice */
void kept_state(const Download *d, char *s, size_t cap); /* how much of it is there, or where it was left */
int kept_part(const Download *d);  /* that in % */
void kept_room(char *s, size_t cap); /* what all of them take, and what's free; or, with none, how to get some */
void kept_play(Download *d); /* one that isn't there yet is paused, or goes on */
int kept_key(SDL_Keycode k);      /* arrows, Return, Escape; 0: it was up or back, and there's nowhere to go here */
int kept_point(int x, int y);
void kept_drag(const Drag *d);
void kept_update(float dt);
void kept_draw(int focused);
#endif
