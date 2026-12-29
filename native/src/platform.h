/* What each system does its own way. A system is a folder in platform/ with these functions and those of video.h and views.h; nothing else in the
 * app asks which one it runs on. The build picks the folder. */
#ifndef KP_PLATFORM_H
#define KP_PLATFORM_H
#include <stddef.h>

enum { MOST_PIXELS = 12 << 20 }; /* a larger picture isn't read */

/* On the main thread once there's a window, before anything else but platform_log(). base: the folder that has assets/, with a slash. */
void platform_start(char *base, size_t cap);
/* More of SDL's flags for the window. */
extern const unsigned platform_window;
/* What the device is called among the account's: "LG webOS TV", and its system: "webOS 05.30.25". No quotes in them. */
extern const char *platform_name;
void platform_version(char *out, size_t cap);
/* The language of the system's menu, as "en-GB"; empty: unknown. */
void platform_locale(char *out, size_t cap);
/* A folder for the app's data, when SDL's and the home folder can't be written. NULL: there's none. */
extern const char *const platform_data;
/* A folder for the log and for the script of keys (script.h), where no other app can write. NULL: the system has none, and neither is kept. */
extern const char *const platform_tmp;
/* A line of the log, for where the system keeps such; it's in the app's own file already. Under the log's lock, so it can't say() anything. */
void platform_log(const char *line);
/* How it's used when the settings leave that open: 1 in the hand, by fingers; 0 as a TV; -1: always as a TV, fingers don't come. */
int platform_touch(void);
/* 1: a phone, on which all is drawn larger. */
int platform_small(void);
/* How much of the window, as SDL counts, is under the camera or the corners at the ends of its longer side, whichever is more. 0: nothing. */
int platform_side(void);
/* How bright the screen is (0) or how loud the sound (1), 0 to 1; to: set to that, below 0 only asked. -1: that's not for the app to do here. */
float platform_level(int loud, float to);
/* A key of the system's own, as SDL names it; any other as it came. The remote's coloured keys are the letters a keyboard has for them:
 * red SDLK_v, green SDLK_s, yellow SDLK_y. Back is SDLK_AC_BACK, the channels' keys SDLK_PAGEUP and SDLK_PAGEDOWN. */
int platform_key(int sym);
extern const int platform_colours; /* the remote has the red and the green key, which open the voices and the subtitles in the player */
/* The letters in what an SDL_TEXTINPUT brought. */
const char *platform_typed(const char *text);
/* A JPEG or a WebP in RGBA, malloc'd, on any thread. It may come smaller while it still covers fit_w x fit_h. NULL: it can't be read here. */
unsigned char *platform_picture(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h);
/* RGBA as a JPEG, malloc'd, with a zero after it. NULL: it can't be made here. */
char *platform_jpeg(const unsigned char *rgba, int w, int h, size_t *len);
#endif
