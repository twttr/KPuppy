/* For a test of what a screen holds without the screen, the network or the other screens: what it asks of them is kept, to be looked at. */
#undef NDEBUG
#include "disk.h"
#include "settings.h"
#include "title.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ITS_OWN_DOWNLOADS /* nothing is kept */
#include "downloads.h"
int downloads_there(void) { return 0; }
Download *downloads_find(int id, int season, int video) { (void)id; (void)season; (void)video; return NULL; }
void downloads_add(const Download *d) { (void)d; }
void downloads_remove(Download *d) { (void)d; }
const char *download_file(const Download *d, const char *name) { (void)d; return name; }
void downloads_play(int id, Play *p) { (void)id; (void)p; }
void downloads_place(int id, int season, int video, int seconds, int length) { (void)id; (void)season; (void)video; (void)seconds; (void)length; }
void downloads_told(int id, int season, int video, int seconds) { (void)id; (void)season; (void)video; (void)seconds; }
Reply downloads_title(int id) { (void)id; return (Reply){ 0 }; }
void downloads_learn(Title *t, int fresh) { (void)t; (void)fresh; }
#endif

static struct { char path[300], post[100]; int tag, a, b; } jobs[60];
static int jobs_n;
static char done[200];
#ifndef ITS_OWN_SETTINGS
Settings settings = { .watching = 1 };
#endif
int job_drop(int tag, int a, int b) { return 1; }
void job_api(const char *path, const char *post, int tag, int a, int b)
{
    snprintf(jobs[jobs_n].path, sizeof jobs->path, "%s", path);
    snprintf(jobs[jobs_n].post, sizeof jobs->post, "%s", post ? post : "");
    jobs[jobs_n].tag = tag, jobs[jobs_n].a = a, jobs[jobs_n++].b = b;
}
void net_hold(int on) { (void)on; }
#ifndef ITS_OWN_HTTP
Reply http(const char *url, const char *post, const char *bearer) { (void)url; (void)post; (void)bearer; return (Reply){ 0 }; }
#endif
Reply http_piece(const char *url, int n) { (void)url; (void)n; return (Reply){ 0 }; }
int stream_status(const char *url) { (void)url; return 0; }
void message(const char *s, Uint32 ms) { (void)ms; snprintf(done, sizeof done, "says %s", s); }
void title_open(const Item *it) { snprintf(done, sizeof done, "title %d", it->id); }

/* The last question with such a tag, by its number. */
static int asked(int tag, int a)
{
    for (int i = jobs_n - 1; i >= 0; i--) if (jobs[i].tag == tag && jobs[i].a == a) return i;
    assert(!"it wasn't asked for");
    return -1;
}

static Result answer_of(int tag, int a, int status, const char *body)
{
    return (Result){ .tag = tag, .a = a, .b = jobs[asked(tag, a)].b, .status = status, .body = (char *)body };
}

static char dir[] = "/tmp/kpuppy-test-XXXXXX";
/* The disk begins empty. */
static void alone(void)
{
    assert(mkdtemp(dir));
    disk_init(dir);
}
