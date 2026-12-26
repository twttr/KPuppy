/* An LG TV. See platform.h. */
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "platform.h"

const char *const platform_name = "LG webOS TV";
/* None of the usual ones can be written; this one can, and outlives a restart. Every app can write beside it, so the folder has to be
 * this app's own. */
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
int platform_touch(void) { return -1; }
void platform_log(const char *line) { (void)line; }

/* LG's SDL has one more number before the letters (the input's serial, which read as text gave a byte of 1), as it has in a key's event,
 * which is why remote_key() finds a scancode. */
const char *platform_typed(const char *text) { return text + 4; }
