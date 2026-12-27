/* The film's screen: the stream, the panel over it, voices, subtitles, quality and the next episode. */
#ifndef KP_PLAYER_H
#define KP_PLAYER_H
#include "cinema.h"
#include "video.h"

enum { TAG_PLAYER = 50 }; /* its answers' tags begin here, and end before title.h's */

void player_init(const char *data_dir); /* where the choices made for titles are kept */
void play_title(const Item *it, int season, int video); /* video 0: whatever is next */
void play_title_anew(const Item *it, int season, int video); /* the same, from its start wherever it was left */
void play_trailer(const Item *it, const char *url);
void play_channel(const char *title, const char *url);
int player_asked(void);     /* a film was asked for and the cinema hasn't answered */
void player_forget(void);   /* that question */
void player_leave(void);
int player_mine(const Result *r); /* an answer still waited for */
void player_take(Result *r);
void player_key(SDL_Keycode k); /* arrows, Return, Escape for Back, 'v' and 's' for the lists of voices and subtitles */
void player_finger(Uint32 type, int x, int y); /* SDL_FINGERDOWN... */
void player_pause(void); /* another app is in front */
int player_point(int x, int y); /* 1: something takes a click there */
int player_saving(void); /* the place it was left at is on its way to the cinema */
int player_media_key(SDL_Keycode k); /* Play, Pause, Stop, rewind, fast forward, and the channels' keys */
void player_tick(Uint32 now, const VideoInfo *v);
void player_update(float dt, const VideoInfo *v);
void player_draw(const VideoInfo *v);

/* main.c's: the film's screen comes or goes. told: what's watched is still on its way to the cinema (TAG_MARK) */
void player_screen(int on, int told);
#endif
