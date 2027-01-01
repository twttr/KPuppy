/* A film as on webOS 5 and later, where the TV makes a window for it: platform/webos/video.c on a made-up media server (fake_bus.c). */
#include "video.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

void ahead_stop(void) { }

static int placed, gone;
const char *SDL_webOSCreateExportedWindow(int type) { return type ? NULL : "_Window_Id_7"; }
SDL_bool SDL_webOSSetExportedWindow(const char *id, SDL_Rect *from, SDL_Rect *to) { return placed = !strcmp(id, "_Window_Id_7") && from->w == 1920 && to->h == 1080; }
void SDL_webOSDestroyExportedWindow(const char *id) { gone = !strcmp(id, "_Window_Id_7"); }

static void till(VideoState s)
{
    for (int i = 0; i < 300 && video_info().state != s; i++) usleep(10000);
    assert(video_info().state == s);
}

int main(void)
{
    video_start();
    assert(placed);
    video_play("http://x/a.m3u8", 60000, -1);
    till(VIDEO_PLAYING);
    for (int i = 0; i < 100 && !video_info().shown; i++) usleep(10000);
    assert(video_info().shown && video_info().duration == 634000 && video_info().voices == 1 && !video_info().error[0]);
    video_pause(1);
    till(VIDEO_PAUSED);
    video_stop();
    till(VIDEO_OFF);
    video_quit();
    assert(gone);
    const char *log = dlsym(dlopen("libluna-service2.so.3", RTLD_NOW), "fake_log");
    assert(strstr(log, "\"windowId\":\"_Window_Id_7\"") && strstr(log, "\"mediaTransportType\":\"HLS\""));
    assert(strstr(log, "seek {\"mediaId\":\"_1\",\"position\":60000}") && strstr(log, "unload {\"mediaId\":\"_1\"}"));
    assert(strstr(log, "load {") == log && !strstr(log + 1, "\nload {")); /* asked for once */
    puts("video: ok");
}
