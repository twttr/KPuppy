/* Stands for libluna-service2 and GLib on a computer: a media server that names a stream, says it's loaded and plays it. What it
 * was asked for is kept for test/video_test.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*Heard)(void *, void *, void *);
static struct { Heard heard; void *of; char text[200]; } answers[32];
static int asked, told;
static Heard follower;
static void *followed;
char fake_log[8000];

static void answer(Heard h, void *of, const char *text)
{
    if (asked == 32) abort();
    answers[asked].heard = h;
    answers[asked].of = of;
    snprintf(answers[asked++].text, sizeof answers->text, "%s", text);
}

int LSCall(void *sh, const char *uri, const char *payload, Heard h, void *of, unsigned long *token, void *e)
{
    const char *method = strrchr(uri, '/') + 1;
    size_t n = strlen(fake_log);
    snprintf(fake_log + n, sizeof fake_log - n, "%s %s\n", method, payload);
    *token = 1;
    if (!strcmp(method, "load")) answer(h, of, "{\"returnValue\":true,\"mediaId\":\"_1\"}");
    else answer(h, of, "{\"returnValue\":true}");
    if (!strcmp(method, "subscribe")) {
        follower = h;
        followed = of;
        answer(h, of, "{\"error\":{\"errorCode\":200,\"errorText\":\"Audio Codec Not Supported\"}}"); /* one of the tracks */
        answer(h, of, "{\"sourceInfo\":{\"programInfo\":[{\"duration\":634000,\"audioTrackInfo\":[{\"language\":\"ru\",\"channels\":6}]}]}}");
        answer(h, of, "{\"videoInfo\":{\"width\":1920,\"height\":1080,\"frameRate\":25,\"hdrType\":\"none\"}}");
        answer(h, of, "{\"loadCompleted\":{}}");
    }
    if (!strcmp(method, "play")) answer(follower, followed, "{\"playing\":{}}");
    if (!strcmp(method, "pause")) answer(follower, followed, "{\"paused\":{}}");
    return 1;
}
int LSCallOneReply(void *sh, const char *uri, const char *payload, Heard h, void *of, unsigned long *token, void *e) { return LSCall(sh, uri, payload, h, of, token, e); }
int LSCallCancel(void *sh, unsigned long token, void *e) { return 1; }
int LSErrorInit(void *e) { return 1; }
void LSErrorFree(void *e) { }
int LSRegister(const char *name, void **sh, void *e) { *sh = answers; return 1; }
int LSGmainContextAttach(void *sh, void *ctx, void *e) { return 1; }
const char *LSMessageGetPayload(void *m) { return m; }
void *g_main_context_new(void) { return answers; }
int g_main_context_iteration(void *ctx, int wait)
{
    if (told == asked) return asked = told = 0;
    answers[told].heard(NULL, answers[told].text, answers[told].of);
    told++;
    return 1;
}
