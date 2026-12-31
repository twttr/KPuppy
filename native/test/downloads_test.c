/* What's kept on the device with no network and no screen: downloads.c alone, told by this what KinoPub and the loader would tell. */
#define ITS_OWN_HTTP
#define ITS_OWN_DOWNLOADS
#include "alone.h"
#include "downloads.h"
#include "film.h"
#include "loader.h"
#include <sys/stat.h>

static char going[300], listing[3000];
static void (*lists)(Result *r);
static int stale;
static long long room = 1LL << 40;
void rows_stale(void) { stale++; }
void loader_go(const char *folder) { snprintf(going, sizeof going, "%s", folder); }
void loader_drop(const char *folder) { if (!strcmp(going, folder)) *going = 0; }
int loader_waits(void) { return 0; }
long long loader_room(const char *folder) { (void)folder; return room; }
int film_voice(int id, const char *key, const Play *p) { (void)id; return !strncmp(key, "Two", 3) && p->voices > 1; }
void job_call(void (*fn)(Result *r), const char *about, int tag, int b) { lists = fn; snprintf(listing, sizeof listing, "%s", about); job_api("lists", NULL, tag, 0, b); }

/* The disk, and a server with one stream of three pieces and a key. */
static int pieces = 3;
static Reply its_http(const char *url)
{
    Reply r = { .status = 404 };
    char all[600];
    if (*url == '/') {
        FILE *f = fopen(url, "rb");
        if (!f) return r;
        r = (Reply){ 200, calloc(1, 100001), 0 };
        r.len = fread(r.body, 1, 100000, f);
        fclose(f);
        return r;
    }
    if (strstr(url, "master")) snprintf(all, sizeof all, "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\nlist.m3u8?t=1\n");
    else if (strstr(url, "list")) {
        int n = snprintf(all, sizeof all, "#EXTM3U\r\n#EXT-X-KEY:METHOD=AES-128,URI=\"/key\",IV=0x1\r\n");
        for (int k = 0; k < pieces; k++) n += snprintf(all + n, sizeof all - (size_t)n, "#EXTINF:9,\r\nseg-%d.ts\r\n", k);
        snprintf(all + n, sizeof all - (size_t)n, "#EXT-X-ENDLIST\r\n");
    } else if (strstr(url, "rus.srt")) snprintf(all, sizeof all, "1\n");
    else return r;
    return (Reply){ 200, strdup(all), strlen(all) };
}
Reply http(const char *url, const char *post, const char *bearer) { (void)post; (void)bearer; return its_http(url); }

void net_beside(const char *playlist, const char *name, size_t n, char *out, size_t cap)
{
    const char *end = *name == '/' ? strchr(strstr(playlist, "//") + 2, '/') : strrchr(playlist, '/') + 1;
    snprintf(out, cap, "%.*s%.*s", (int)(end - playlist), playlist, (int)n, name);
}

static void answer(int tag, int a, int status, const char *body)
{
    Result r = answer_of(tag, a, status, body);
    downloads_take(&r);
}

/* The worker's part, at once. */
static void list_them(void)
{
    Result r = answer_of(TAG_LISTED, 0, 0, listing);
    lists(&r);
    downloads_take(&r);
}

static const char *in(const Download *d, const char *name)
{
    static char s[4000];
    Reply r = its_http(download_file(d, name));
    snprintf(s, sizeof s, "%s", r.body ? r.body : "");
    free(r.body);
    return s;
}

static void put_there(const Download *d, const char *name, const char *text)
{
    FILE *f = fopen(download_file(d, name), "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}

static int times(int tag) { int n = 0; for (int i = 0; i < jobs_n; i++) n += jobs[i].tag == tag; return n; }

#define FILM(watching) "{\"item\":{\"id\":9,\"title\":\"f\",\"type\":\"movie\",\"posters\":{\"big\":\"http://a/none.jpg\"},\"videos\":[{\"id\":5,\"number\":1,\"duration\":6000,\"watching\":{" watching "}," \
    "\"audios\":[{\"lang\":\"rus\",\"type\":{\"title\":\"One\"}},{\"lang\":\"eng\",\"type\":{\"title\":\"Two\"}}]," \
    "\"subtitles\":[{\"lang\":\"eng\",\"url\":\"http://a/eng.srt\"},{\"lang\":\"rus\",\"url\":\"http://a/rus.srt\"}]," \
    "\"files\":[{\"quality\":\"720p\",\"url\":{\"hls4\":\"http://a/4\",\"hls\":\"http://a/x/master-v1a1.m3u8\"}}]}]}}"
#define LEFT_AT(s) FILM("\"status\":0,\"time\":" #s)

int main(void)
{
    alone();
    setenv("KPUPPY_LOADS", "1", 1); /* (this computer keeps films) */
    cinema = &kinopub;
    downloads_init(dir);
    assert(downloads_there() && !downloads_any());

    /* its addresses, then its pieces under names of their own; the voice that was chosen */
    downloads_add(&(Download){ .id = 9, .video = 1, .title = "f", .quality = "720p", .voice = "Two||eng", .seconds = 6000, .place = 600 });
    downloads_add(&(Download){ .id = 9, .video = 1, .title = "f", .quality = "720p" });
    assert(downloads_n == 1);
    Download *d = downloads;
    Uint32 now = 5000;
    downloads_tick(now, 0);
    downloads_tick(now, 0);
    assert(times(TAG_FILES) == 1);
    answer(TAG_FILES, 9, 200, LEFT_AT(600));
    assert(strstr(listing, "http://a/x/master-v1a2.m3u8"));
    list_them();
    assert(d->state == D_COMES && d->pieces == 4 && !strcmp(going, download_file(d, "")));
    assert(!strcmp(in(d, "pieces"), "http://a/key\nhttp://a/x/seg-0.ts\nhttp://a/x/seg-1.ts\nhttp://a/x/seg-2.ts\n"));
    assert(strstr(in(d, "film.m3u8"), "URI=\"0.ts\",IV=0x1\n#EXTINF:9,\n1.ts\n") && !strstr(in(d, "film.m3u8"), "seg"));

    /* the addresses are too old: they're asked for anew, and what has come stays */
    put_there(d, "0.ts", "k");
    put_there(d, "1.ts", "12345");
    put_there(d, "stopped", "403");
    assert(downloads_tick(now += 1000, 0) && d->got == 2 && d->bytes == 6 && d->state == D_WAITS);
    downloads_tick(SDL_GetTicks() + 4000, 0);
    assert(times(TAG_FILES) == 2);
    answer(TAG_FILES, 9, 200, LEFT_AT(600));
    list_them();
    assert(d->state == D_COMES && *in(d, "1.ts") && !*in(d, "stopped"));

    /* no room: it waits for some */
    put_there(d, "stopped", "0");
    room = 0;
    *going = 0;
    assert(downloads_tick(now += 1000, 0) && d->full && !*going);
    room = 1LL << 40;
    downloads_tick(now += 1000, 0);
    assert(!d->full && *going);

    /* paused by hand it stays so, also when there's something to begin it anew for */
    downloads_pause(d, 1);
    assert(!*going && strstr(in(d, "../list.json"), "\"paused\":1"));
    put_there(d, "stopped", "403");
    downloads_tick(now += 1000, 0);
    downloads_tick(SDL_GetTicks() + 70000, 0);
    assert(d->state == D_WAITS && times(TAG_FILES) == 2);
    downloads_pause(d, 0);
    downloads_tick(SDL_GetTicks() + 70000, 0);
    assert(times(TAG_FILES) == 3);
    answer(TAG_FILES, 9, 200, LEFT_AT(600));
    list_them();
    assert(d->state == D_COMES && *going);

    /* all is there: also after the app was begun anew */
    put_there(d, "2.ts", "1");
    put_there(d, "3.ts", "1");
    assert(downloads_tick(now += 1000, 0) && d->state == D_THERE && downloads_any() && !*going);
    mkdir(download_file(&(Download){ .id = 77 }, ""), 0700); /* nobody's */
    downloads_n = 0;
    downloads_init(dir);
    d = downloads;
    assert(downloads_n == 1 && d->state == D_THERE && d->place == 600 && d->bytes == 8 && !strcmp(d->voice, "Two||eng"));
    struct stat st;
    assert(stat(download_file(&(Download){ .id = 77 }, ""), &st));

    /* it plays from the disk, with its own voice and the subtitles that came */
    static Play p;
    assert(kp_play(LEFT_AT(0), 0, 1, &p));
    downloads_play(9, &p);
    assert(p.n == 1 && p.from == 600 && !strcmp(p.from_where[0].url, download_file(d, "film.m3u8")) && p.voices == 1 && !strcmp(p.voice[0].name, "Two"));
    assert(p.subs == 1 && !strcmp(p.sub[0].url, download_file(d, "sub1.srt")));

    /* watched without a network: the place goes to KinoPub once it can, */
    downloads_place(9, 0, 1, 900, 6000);
    assert(d->unsent && d->place == 900);
    downloads_tick(now, 1);
    assert(!times(TAG_PLACE)); /* (not while a film plays) */
    downloads_tick(now, 0);
    answer(TAG_PLACE, 0, 0, NULL);
    assert(d->unsent && !times(TAG_PLACE_TOLD));
    downloads_tick(SDL_GetTicks() + 21000, 0);
    answer(TAG_PLACE, 0, 200, LEFT_AT(600));
    assert(strstr(jobs[jobs_n - 1].path, "time=900"));
    answer(TAG_PLACE_TOLD, 900, 200, "{}");
    assert(!d->unsent && d->known == 900 && stale == 1);
    /* but not over a later one from elsewhere, */
    downloads_place(9, 0, 1, 1000, 6000);
    downloads_tick(now, 0);
    answer(TAG_PLACE, 0, 200, LEFT_AT(2000));
    assert(!d->unsent && d->place == 2000 && times(TAG_PLACE_TOLD) == 1);
    /* nor when it was watched to the end there */
    downloads_place(9, 0, 1, 2100, 6000);
    downloads_tick(now, 0);
    answer(TAG_PLACE, 0, 200, FILM("\"status\":1,\"time\":0"));
    assert(!d->unsent && d->place == 6000);
    assert(kp_play(LEFT_AT(0), 0, 1, &p));
    downloads_play(9, &p);
    assert(!p.from);

    /* a title's page has the later place, whichever side it's on */
    Title t = { 0 };
    assert(kp_title(LEFT_AT(50), &t));
    downloads_learn(&t, 1);
    assert(d->place == 50);
    downloads_place(9, 0, 1, 70, 6000);
    downloads_learn(&t, 1);
    assert(t.ep[0].time == 70 && d->unsent);
    kp_item_free(&t.it);
    free(t.ep);

    /* KinoPub hasn't got it in that quality; it goes, with its files */
    downloads_add(&(Download){ .id = 9, .season = 1, .video = 1, .title = "f", .quality = "480p" });
    char folder[700];
    snprintf(folder, sizeof folder, "%s", download_file(&downloads[1], ""));
    downloads_tick(now, 1);
    answer(TAG_FILES, 9, 200, LEFT_AT(600));
    assert(downloads[1].state == D_GONE);
    downloads_remove(&downloads[1]);
    assert(downloads_n == 1 && stat(folder, &st) && downloads[0].state == D_THERE);
    downloads_remove(downloads);
    assert(!downloads_n && !downloads_any());

    /* removed while its pieces are listed: the folder doesn't stay */
    downloads_add(&(Download){ .id = 9, .video = 1, .title = "f", .quality = "720p", .voice = "" });
    snprintf(folder, sizeof folder, "%s", download_file(downloads, ""));
    downloads_tick(now, 1);
    answer(TAG_FILES, 9, 200, LEFT_AT(600));
    downloads_remove(downloads);
    mkdir(folder, 0700);
    list_them();
    assert(stat(folder, &st) && !downloads_n);
    unsetenv("KPUPPY_LOADS");
    assert(!downloads_there());
    free(downloads);
    puts("what's kept on the device: ok");
    return 0;
}
