/* A film on the TV: webOS's media server fetches and decodes it, and before webOS 5 libAcbAPI puts it on the video
 * plane, which lies under the app's window. Everything runs on a thread of its own. */
#ifndef KP_VIDEO_H
#define KP_VIDEO_H
#include <SDL.h>

typedef enum { VIDEO_OFF, VIDEO_LOADING, VIDEO_PLAYING, VIDEO_PAUSED, VIDEO_ENDED, VIDEO_FAILED } VideoState;
typedef struct {
    VideoState state;
    int shown;         /* the picture has been put on the plane */
    int buffering;
    int position, duration; /* ms */
    Uint32 at;              /* when the position was told, SDL's ticks */
    char error[200];
} VideoInfo;

/* Takes away what SDL told the compositor: that the window hides all that's under it. */
void video_see_through(SDL_Window *win);
void video_start(void);
enum { VIDEO_LIVE = -1 }; /* from_ms of a TV channel: no place in it, and more ways of asking are tried */
/* voice: the audio track to take, from 0; -1 leaves the stream's own. */
void video_play(const char *url, int from_ms, int voice);
void video_pause(int paused);
void video_seek(int ms);
void video_stop(void);
/* Stops and waits: what an app leaves on the plane outlives it, and its next run would show nothing. */
void video_quit(void);
VideoInfo video_info(void);
#endif
