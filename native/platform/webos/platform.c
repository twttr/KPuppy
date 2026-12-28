/* An LG TV. See platform.h. */
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "platform.h"

const unsigned platform_window = 0;
const char *platform_name = "LG webOS TV";
/* None of the usual ones can be written; this one can, and outlives a restart. Every app can write beside it, so the folder has to be
 * this app's own. */
const char *const platform_tmp = "/tmp"; /* (inside the app's jail) */
const int platform_colours = 1;
const char *const platform_data = "/media/developer/" KPUPPY_ID;

void platform_start(char *base, size_t cap)
{
    char *found = SDL_GetBasePath();
    snprintf(base, cap, "%s", found ? found : "./");
    SDL_free(found);
}

static cJSON *read_json(const char *path)
{
    char text[4096] = "";
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    text[fread(text, 1, sizeof text - 1, f)] = 0;
    fclose(f);
    return cJSON_Parse(text);
}

void platform_version(char *out, size_t cap)
{
    cJSON *o = read_json("/var/run/nyx/os_info.json");
    const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "webos_manufacturing_version"));
    if (!v || strspn(v, "0123456789.") != strlen(v)) v = "";
    snprintf(out, cap, "webOS%s%.20s", *v ? " " : "", v);
    cJSON_Delete(o);
}

void platform_locale(char *out, size_t cap)
{
    cJSON *o = read_json("/var/luna/preferences/localeInfo");
    const char *ui = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(o, "localeInfo"), "locales"), "UI"));
    snprintf(out, cap, "%s", ui ? ui : "");
    cJSON_Delete(o);
}

float platform_level(int loud, float to) { return -1; }
int platform_small(void) { return 0; }
int platform_side(void) { return 0; }
int platform_touch(void) { return -1; }
void platform_log(const char *line) { (void)line; }

/* LG's SDL gives a key's scancode where its code should be, and the remote's own keys as numbers of LG's. */
int platform_key(int sym)
{
    switch (sym) {
    case SDL_SCANCODE_RIGHT: return SDLK_RIGHT;
    case SDL_SCANCODE_LEFT: return SDLK_LEFT;
    case SDL_SCANCODE_DOWN: return SDLK_DOWN;
    case SDL_SCANCODE_UP: return SDLK_UP;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return SDLK_RETURN;
    case SDL_SCANCODE_0: return SDLK_0;
    case SDL_SCANCODE_AC_BACK: case 482: return SDLK_AC_BACK;
    case SDL_SCANCODE_BACKSPACE: return SDLK_BACKSPACE; /* (the TV's keyboard) */
    case SDL_SCANCODE_CLEAR: return SDLK_CLEAR;
    case 450: case SDL_SCANCODE_AUDIOPLAY: return SDLK_AUDIOPLAY;
    case SDL_SCANCODE_PAUSE: return SDLK_PAUSE;
    case SDL_SCANCODE_STOP: case SDL_SCANCODE_AUDIOSTOP: return SDLK_AUDIOSTOP;
    case 285: return SDLK_AUDIOPREV; /* rewind */
    case 286: return SDLK_AUDIONEXT; /* fast forward */
    case 480: return SDLK_PAGEUP;    /* the channels' keys */
    case 481: return SDLK_PAGEDOWN;
    case 486: return SDLK_v;         /* red */
    case 487: return SDLK_s;         /* green */
    case 488: return SDLK_y;         /* yellow */
    case 489: return SDLK_b;         /* blue */
    default: return sym;
    }
}

/* LG's SDL has one more number before the letters (the input's serial, which read as text gave a byte of 1), as it has in a key's event,
 * which is why platform_key() finds a scancode. */
const char *platform_typed(const char *text) { return text + 4; }
