/* A film that never was: the player's screen on a computer. */
#include "video.h"
#include "log.h"
#include <stdlib.h>
#include <string.h>
static VideoInfo v;
static Uint32 since;
static int from;
void video_see_through(SDL_Window *win) { (void)win; }
void video_start(void) { }
void video_play(const char *url, int ms, int voice)
{
    say("video: %s, voice %d, from %d ms", url, voice, ms);
    v = (VideoInfo){ .state = VIDEO_LOADING, .duration = getenv("KPUPPY_FILM_MS") ? atoi(getenv("KPUPPY_FILM_MS")) : 6731000 };
    since = SDL_GetTicks();
    from = ms;
}
void video_pause(int paused) { video_info(); from = v.position; since = SDL_GetTicks(); v.state = paused ? VIDEO_PAUSED : VIDEO_PLAYING; }
void video_seek(int ms) { from = ms; since = SDL_GetTicks(); }
void video_stop(void) { v.state = VIDEO_OFF; }
void video_quit(void) { }
VideoInfo video_info(void)
{
    if (v.state == VIDEO_LOADING && SDL_GetTicks() - since > 800) {
        v.shown = 1;
        v.state = getenv("KPUPPY_FAIL") ? VIDEO_FAILED : VIDEO_PLAYING;
        strcpy(v.error, "202 Media Not Found");
    }
    v.at = SDL_GetTicks();
    if (v.state == VIDEO_PLAYING) v.position = from + (int)(SDL_GetTicks() - since);
    if (v.state == VIDEO_PLAYING && v.position >= v.duration) v.state = VIDEO_ENDED;
    if (v.state == VIDEO_FAILED) v.shown = 0;
    return v;
}
