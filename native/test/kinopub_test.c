/* What reads KinoPub's answers and keeps the sign-in, with the network made up. */
#undef NDEBUG
#include "kinopub.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static struct { int status; const char *body; } next[4];
static int asked;

/* net.c's, as kinopub.c calls it */
Reply http(const char *url, const char *post, const char *bearer)
{
    Reply r = { .status = next[asked].status, .body = strdup(next[asked].body ? next[asked].body : "") };
    r.len = strlen(r.body);
    asked++;
    return r;
}

int main(void)
{
    int n = 0;
    Item *l = kp_items("{\"items\":[{\"id\":7,\"type\":\"serial\",\"title\":\"Тьма / Dark\",\"year\":2017,\"imdb_rating\":\"8.7\","
                       "\"kinopoisk_rating\":null,\"duration\":{\"average\":3420.5},\"genres\":[{\"title\":\"Драма\"},{\"title\":\"Детектив\"}],"
                       "\"posters\":{\"medium\":\"http://a/m.jpg\",\"big\":\"http://a/b.jpg\"}},null,{\"title\":\"no id\"}]}", &n);
    assert(n == 1 && l[0].id == 7 && l[0].serial && !strcmp(l[0].title, "Тьма") && !strcmp(l[0].original, "Dark"));
    assert(l[0].minutes == 57 && l[0].imdb > 8.6f && l[0].kinopoisk == 0 && !strcmp(l[0].genres, "Драма, Детектив"));
    assert(kp_details("{\"item\":{\"id\":7,\"plot\":\"О времени\",\"posters\":{\"wide\":\"http://a/w.jpg\"}}}", &l[0]));
    assert(l[0].detailed && !strcmp(l[0].plot, "О времени") && !strcmp(l[0].wide, "http://a/w.jpg"));
    assert(!kp_details("<html>", &l[0]) && !strcmp(l[0].title, "Тьма"));
    kp_item_free(&l[0]);
    free(l);
    l = kp_items("not json", &n);
    assert(n == 0);
    free(l);

    Play p;
    /* the first episode not watched, at its place, in 1080p */
    assert(kp_play("{\"item\":{\"id\":7,\"seasons\":[{\"number\":1,\"episodes\":[{\"number\":1,\"watching\":{\"status\":1,\"time\":9}},"
                   "{\"number\":2,\"title\":\"Ложь\",\"watching\":{\"status\":0,\"time\":61},\"files\":["
                   "{\"quality\":\"2160p\",\"url\":{\"hls4\":\"http://a/4k\"}},{\"quality\":\"1080p\",\"url\":{\"hls4\":\"http://a/hd\"}}]}]}]}}", 0, 0, &p));
    assert(p.n == 2 && !strcmp(p.from_where[0].url, "http://a/hd") && !strcmp(p.from_where[1].kind, "2160p hls4") && p.season == 1 && p.video == 2 && p.from == 61 && strstr(p.label, "Ложь"));
    /* a film seen to its end starts over */
    assert(kp_play("{\"item\":{\"id\":8,\"videos\":[{\"number\":1,\"watching\":{\"status\":1,\"time\":5000},"
                   "\"files\":[{\"quality\":\"720p\",\"url\":{\"http\":\"http://a/f.mp4\"}}]}]}}", 0, 0, &p));
    assert(p.n == 1 && !strcmp(p.from_where[0].url, "http://a/f.mp4") && p.season == 0 && p.from == 0);
    assert(!kp_play("{\"item\":{\"id\":9,\"videos\":[]}}", 0, 0, &p) && !kp_play("", 0, 0, &p));

    /* a title's page: two seasons, a trailer that is only YouTube's page; and one episode of it chosen */
    const char *series = "{\"item\":{\"id\":7,\"director\":\"Баран бо Одар\",\"cast\":\"Луис Хофманн\",\"trailer\":{\"url\":\"https://youtu.be/x\"},\"seasons\":["
        "{\"number\":1,\"episodes\":[{\"number\":1,\"watched\":1,\"duration\":3000},{\"number\":2,\"title\":\"Ложь\",\"watching\":{\"status\":0,\"time\":61}}]},"
        "{\"number\":2,\"episodes\":[{\"number\":1,\"watching\":{\"status\":-1},\"files\":[{\"quality\":\"720p\",\"url\":{\"hls\":\"http://a/s2e1\"}}]}]}]}}";
    Title t = { 0 };
    assert(kp_title(series, &t) && t.n == 3 && t.ep[0].seen && t.ep[1].time == 61 && !t.ep[1].seen && t.ep[2].season == 2 && kp_next(&t) == 1);
    assert(!t.trailer[0] && !strcmp(t.director, "Баран бо Одар") && t.ep[0].seconds == 3000);
    assert(!kp_title("<html>", &t) && t.n == 3);
    assert(kp_play(series, 2, 1, &p) && !strcmp(p.from_where[0].url, "http://a/s2e1") && p.season == 2 && p.video == 1);
    assert(!kp_play(series, 2, 9, &p) && !kp_play(series, 1, 2, &p));
    assert(kp_title("{\"item\":{\"id\":8,\"videos\":[]}}", &t) && t.n == 0 && kp_next(&t) == -1);
    kp_item_free(&t.it);
    free(t.ep);
    Folder *f = kp_folders("{\"items\":[{\"id\":3,\"title\":\"Вечером\",\"count\":\"4\"},{\"title\":\"no id\"}]}", "items", &n);
    assert(n == 1 && f[0].id == 3 && f[0].count == 4 && !strcmp(f[0].title, "Вечером"));
    free(f);
    assert(!kp_folders("{\"items\":{}}", "folders", &n) && n == 0);

    char dir[] = "/tmp/kpuppy-test-XXXXXX", file[100];
    assert(mkdtemp(dir));
    kp_init(dir);
    assert(!kp_signed_in());
    Result r = { 0 };
    next[0].status = 200, next[0].body = "{\"access_token\":\"a\",\"refresh_token\":\"r\",\"expires_in\":3600}";
    kp_poll_code(&r);
    assert(r.status == 200 && kp_signed_in());
    /* a renewal the network lost leaves the sign-in; one KinoPub refuses ends it */
    asked = 0;
    next[0].status = 401, next[1].status = 0, next[1].body = NULL;
    Reply a = kp_call("/v1/items", NULL);
    assert(a.status == 0 && kp_signed_in());
    free(a.body);
    asked = 0;
    next[1].status = 400;
    a = kp_call("/v1/items", NULL);
    assert(a.status == 401);
    free(a.body);
    kp_sign_out();
    assert(!kp_signed_in());
    snprintf(file, sizeof file, "rm -r %s", dir);
    assert(system(file) == 0);
    puts("kinopub: ok");
    return 0;
}
