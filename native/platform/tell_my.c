/* What's kept on the device and the settings, as parts of tell.c's text, and what's pressed there. Apart from the rest, as the settings' rows and the filters have names in common. */
#include "tell.h"
#include "app.h"
#include "downloads.h"
#include "downloads_screen.h"
#include "settings_rows.h"
#include "settings_screen.h"
#include "words.h"

#include <unistd.h>

static void word(cJSON *in, const char *s) { cJSON_AddItemToArray(in, cJSON_CreateString(s)); }
static void number(cJSON *in, int n) { cJSON_AddItemToArray(in, cJSON_CreateNumber(n)); }

void tell_downloads(cJSON *in)
{
    cJSON *o = cJSON_AddObjectToObject(in, "kept"), *all = cJSON_AddArrayToObject(o, "all");
    char s[300];
    cJSON_AddNumberToObject(o, "id", scene_list());
    for (int i = 0; i < downloads_n; i++) {
        const Download *d = &downloads[i];
        const char *poster = download_file(d, "poster.jpg");
        cJSON *one = cJSON_CreateArray();
        number(one, d->serial);
        number(one, d->state == D_THERE);
        number(one, kept_part(d));
        word(one, d->title);
        kept_about(d, s, sizeof s);
        word(one, s);
        kept_state(d, s, sizeof s);
        word(one, s);
        word(one, access(poster, R_OK) ? "" : poster);
        number(one, d->state == D_THERE || d->state == D_GONE ? -1 : d->paused);
        cJSON_AddItemToArray(all, one);
    }
    kept_room(s, sizeof s);
    cJSON_AddStringToObject(o, "room", s);
}

void tell_kept(int serial, int remove)
{
    A.dirty = A.touched = 1;
    for (int i = 0; i < downloads_n && A.screen == KEPT; i++) {
        if (downloads[i].serial != serial) continue;
        if (remove) downloads_remove(&downloads[i]);
        else kept_play(&downloads[i]);
        return;
    }
}

void tell_settings(cJSON *in)
{
    cJSON *o = cJSON_AddObjectToObject(in, "settings"), *all = cJSON_AddArrayToObject(o, "rows");
    cJSON_AddNumberToObject(o, "id", scene_list());
    cJSON_AddStringToObject(o, "user", account.user);
    cJSON_AddStringToObject(o, "until", account.until);
    for (int row = 0; row < ROWS; row++) {
        if (!setting_there(row)) continue;
        int is_switch = setting_is_switch(row), n = setting_options(row);
        if (row != LEAVE && !is_switch && !n && !setting_waits(row)) continue; /* there's no server to choose */
        cJSON *one = cJSON_CreateObject(), *options = cJSON_AddArrayToObject(one, "options");
        cJSON_AddNumberToObject(one, "row", row);
        cJSON_AddStringToObject(one, "name", setting_name(row));
        cJSON_AddStringToObject(one, "about", setting_about(row));
        cJSON_AddBoolToObject(one, "waits", setting_waits(row));
        cJSON_AddBoolToObject(one, "switch", is_switch);
        cJSON_AddBoolToObject(one, "leaves", row == LEAVE);
        const char *about, *sure = setting_ends(row, &about);
        cJSON_AddStringToObject(one, "sure", sure ? sure : "");
        cJSON_AddStringToObject(one, "sureAbout", sure ? about : "");
        cJSON_AddNumberToObject(one, "now", is_switch ? setting_on(row) : n ? setting_now(row) : 0);
        for (int k = 0; k < n; k++) word(options, setting_option(row, k));
        cJSON_AddItemToArray(all, one);
    }
}

void tell_setting(int row, int k)
{
    A.dirty = A.touched = 1;
    if (A.screen == SETTINGS && row >= 0 && row < ROWS && setting_there(row)) settings_press(row, k);
}
