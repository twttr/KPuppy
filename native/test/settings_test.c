/* The settings with no screen, no network and no focus: settings.c alone. */
#define ITS_OWN_SETTINGS
#include "alone.h"
#include "settings_rows.h"
#include "words.h"
#include "app.h"

struct App A;
void share(void) { A.sharing = BEGINS; }
void share_no_more(void) { A.sharing = ENDS; }

static void answer(int tag, int status, const char *body)
{
    Result r = answer_of(tag, 0, status, body);
    settings_take(&r);
}

const int video_alone = 1;

int main(void)
{
    enum { DEVICE = TAG_SETTINGS, USER, SAVED };
    alone();
    settings_init(dir);
    assert(!strcmp(settings.quality, "1080p") && settings.watching && setting_now(QUALITY) == 1);
    words_language = 0;

    /* what the cinema keeps isn't known till it answers */
    settings_ask();
    assert(setting_waits(UHD) && setting_waits(SERVER) && !setting_waits(QUALITY) && !account.user[0]);
    answer(DEVICE, 0, "");
    assert(account.failed && setting_waits(UHD));
    settings_ask();
    assert(!account.failed);
    answer(USER, 200, "{\"user\":{\"username\":\"me\",\"subscription\":{\"active\":true}}}");
    assert(!strcmp(account.user, "me") && !strcmp(account.until, "Подписка активна"));
    answer(DEVICE, 200, "{\"device\":{\"id\":77,\"settings\":{\"support4k\":{\"value\":1},\"supportHdr\":{\"value\":0},"
                        "\"serverLocation\":{\"value\":[{\"id\":1,\"label\":\"one\"},{\"id\":2,\"label\":\"two\",\"selected\":1}]}}}}");
    assert(!setting_waits(UHD) && setting_on(UHD) && !setting_on(HDR));
    assert(setting_options(SERVER) == 2 && setting_now(SERVER) == 1 && !strcmp(setting_option(SERVER, 0), "one"));

    /* a switch and a choice go to the cinema; the one that's chosen already doesn't */
    assert(setting_is_switch(HDR) && !setting_is_switch(SERVER) && !setting_is_switch(LEAVE) && !setting_options(LEAVE) && setting_ends(LEAVE, &(const char *){ 0 }) && !setting_ends(HDR, &(const char *){ 0 }));
    setting_switch(HDR);
    assert(setting_on(HDR) && strstr(jobs[jobs_n - 1].post, "\"supportHdr\":1"));
    setting_choose(SERVER, 0);
    assert(setting_now(SERVER) == 0 && strstr(jobs[jobs_n - 1].post, "\"serverLocation\":1"));
    int was = jobs_n;
    setting_choose(SERVER, 0);
    assert(jobs_n == was);
    answer(SAVED, 500, "{}");
    assert(jobs_n == was + 1 && !strncmp(done, "says ", 5)); /* what it does have is asked for */

    /* a film over several connections: off till it's asked for */
    assert(setting_there(AHEAD) && setting_is_switch(AHEAD) && !setting_on(AHEAD));
    setting_switch(AHEAD);

    /* what the app keeps is there the next time */
    setting_choose(QUALITY, 0);
    setting_choose(VOICE, 3);
    setting_choose(VIEW, 2);
    setting_switch(WATCHING);
    assert(settings_touch());
    for (int id = 1; id <= 14; id++) settings_channel(id);
    settings_channel(5);
    memset(&settings, 0, sizeof settings);
    settings_init(dir);
    assert(!strcmp(settings.quality, "2160p") && !strcmp(settings.voice, "eng") && settings.view == 2 && !settings.watching && !setting_on(WATCHING) && settings.ahead && setting_on(AHEAD));
    assert(settings.channel[0] == 5 && settings.channel[1] == 14 && settings.channel[11] == 3);
    /* what's shared: the code for another device is in what's said of the row, once it's there; turning it off is asked about first */
    const char *about;
    assert(!setting_there(SHARED) && !strstr(setting_about(SHARED), "1234"));
    setting_switch(SHARED);
    assert(setting_on(SHARED) && setting_ends(SHARED, &about) && !strstr(setting_about(SHARED), "1234"));
    strcpy(A.code, "1234 5678");
    assert(strstr(setting_about(SHARED), "1234 5678"));
    setting_switch(SHARED);
    assert(!setting_ends(SHARED, &about));
    assert(!setting_on(SHARED));
    disk_clear();
    settings_searched("a");
    settings_searched("б");
    settings_searched("a");
    memset(settings.searched, 0, sizeof settings.searched);
    settings_init(dir);
    assert(!strcmp(settings.searched[0], "a") && !strcmp(settings.searched[1], "б") && !*settings.searched[2]);
    puts("settings: ok");
    return 0;
}
