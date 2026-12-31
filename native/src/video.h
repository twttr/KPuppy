/* A film; each system has its own (platform.h). On the TV webOS's media server fetches and decodes it. From webOS 5 on it shows it in a window the TV makes
 * for it, before that libAcbAPI puts it on the video plane; both lie under the app's window. Everything runs on a thread of its own. */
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
    struct { char lang[8]; int channels; } voice[24]; /* the audio tracks the server found in the stream */
    int voices;
    char error[200];
    char cast[80];          /* the other screen it's shown on, a TV's name; empty: it's here */
} VideoInfo;

/* One film at a time for all the TV's apps: it's let go of when another app comes to the front. Else it waits there, paused. */
extern const int video_alone;
/* How it can be shown on another screen. video_cast() brings up the system's list of those. What the app draws, the subtitles too, stays here. */
enum { CASTS_NOT, CASTS_BY_GOOGLE, CASTS_BY_AIRPLAY };
int video_casts(void);
void video_cast(void);
int video_floats(void); /* the film is in a small window over all apps: 2; or may be about to be, behind another app: 1; -1: its own button asked for the whole screen again */
int video_small(int on); /* into that window, though the app is in front, till it's told otherwise. 0: it can't be */
/* Takes away what SDL told the compositor: that the window hides all that's under it. */
void video_see_through(SDL_Window *win);
void video_start(void);
/* voice: the audio track to take, from 0; -1 leaves the stream's own. */
void video_play(const char *url, int from_ms, int voice);
void video_pause(int paused);
void video_seek(int ms);
void video_voice(int k); /* another of the stream's audio tracks, from 0 */
void video_stop(void);
/* Stops and waits: what an app leaves on the plane outlives it, and its next run would show nothing. */
void video_quit(void);
VideoInfo video_info(void);
#endif
