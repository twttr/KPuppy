/* A computer with Linux, for a look at the app and for its tests. See platform.h. */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "loader.h"
#include "log.h"
#include "platform.h"

const unsigned platform_window = 0;
const char *platform_name = "Computer";
const char *const platform_data = NULL;
const char *const platform_tmp = "/tmp";
const int platform_colours = 1; /* (as on the TV, for the tests) */

void platform_start(char *base, size_t cap)
{
    char *found = SDL_GetBasePath();
    snprintf(base, cap, "%s", found ? found : "./");
    SDL_free(found);
}

void platform_version(char *out, size_t cap) { snprintf(out, cap, "Linux"); }
void platform_locale(char *out, size_t cap) { snprintf(out, cap, "%s", ""); } /* (so the tests see the same words everywhere) */
float platform_level(int loud, float to)
{
    static float level[2] = { 0.5f, 0.5f };
    return to < 0 ? level[loud] : (level[loud] = to);
}
int platform_touch(void) { return getenv("KPUPPY_TOUCH") ? 1 : -1; }
int platform_small(void) { return getenv("KPUPPY_PHONE") != NULL; }
int platform_side(void) { return getenv("KPUPPY_SIDE") ? atoi(getenv("KPUPPY_SIDE")) : 0; }
void platform_log(const char *line) { (void)line; }
int platform_key(int sym) { return sym; }
const char *platform_typed(const char *text) { return text; }

/* loader.h's: only when it's asked for, as the menu has one part more then. */
int loader_there(void) { return getenv("KPUPPY_LOADS") != NULL; }
int loader_may(void) { return 1; }
void loader_busy(int on) { say(on ? "loader: begins" : "loader: is done"); }
