/* A film that never was: the player's screen on a computer. */
#include "video.h"
#include "log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static VideoInfo v;
static Uint32 since;
static int from, plays, breaks, fails, slow;
const int video_alone = 0;
int video_floats(void) { return 0; }
int video_small(int on) { (void)on; return 0; }
int video_casts(void) { return getenv("KPUPPY_AIRPLAY") ? CASTS_BY_AIRPLAY : CASTS_BY_GOOGLE; }
void video_cast(void) { snprintf(v.cast, sizeof v.cast, "%s", v.cast[0] ? "" : "TV"); say("video: shown %s", v.cast[0] ? "on a TV" : "here"); }
void video_see_through(SDL_Window *win) { (void)win; }
void video_start(void) { }
void video_play(const char *url, int ms, int voice)
{
    plays++;
    breaks = getenv("KPUPPY_BREAK") && plays <= 2; /* the first breaks off after a while, the second stands still */
    fails = getenv("KPUPPY_FAIL") && strstr(url, getenv("KPUPPY_FAIL")); /* what the addresses that don't play have in them */
    slow = getenv("KPUPPY_SLOW") && strstr(url, getenv("KPUPPY_SLOW")); /* these stand still for 11 s, play for 3 and stop */
    say("video: %s, voice %d, from %d ms", url, voice, ms);
    v = (VideoInfo){ .state = VIDEO_LOADING, .duration = getenv("KPUPPY_FILM_MS") ? atoi(getenv("KPUPPY_FILM_MS")) : 6731000 };
    if (strstr(url, ".mkv")) { /* its voices are only in the stream */
        v.voices = 3;
        for (int i = 0; i < 3; i++) strcpy(v.voice[i].lang, i == 2 ? "en" : "ru"), v.voice[i].channels = 6;
    }
    since = SDL_GetTicks();
    from = ms;
}
void video_voice(int k) { say("video: voice %d of the stream", k); }
void video_pause(int paused) { video_info(); from = v.position; since = SDL_GetTicks(); v.state = paused ? VIDEO_PAUSED : VIDEO_PLAYING; }
void video_seek(int ms) { from = ms; since = SDL_GetTicks(); }
void video_stop(void) { v.state = VIDEO_OFF; }
void video_quit(void) { }
VideoInfo video_info(void)
{
    if (v.state == VIDEO_LOADING && SDL_GetTicks() - since > 800) {
        v.shown = 1;
        v.state = fails ? VIDEO_FAILED : VIDEO_PLAYING;
        strcpy(v.error, "202 Media Not Found");
    }
    v.at = SDL_GetTicks();
    int gone = (int)(SDL_GetTicks() - since);
    if (slow && gone > 3000) gone = gone < 14000 ? 3000 : gone < 17000 ? gone - 11000 : 6000;
    if (breaks && gone > 2500 && v.state == VIDEO_PLAYING) {
        if (plays == 2 && *getenv("KPUPPY_BREAK") == '1') return v; /* "2": both break off */
        v.state = VIDEO_FAILED;
        return v;
    }
    if (v.state == VIDEO_PLAYING) v.position = from + gone;
    if (v.state == VIDEO_PLAYING && v.position >= v.duration) v.state = VIDEO_ENDED;
    if (v.state == VIDEO_FAILED && !breaks) v.shown = 0;
    return v;
}
