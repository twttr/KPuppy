/* What reads KinoPub's answers and keeps its sign-in, with the network made up. */
#undef NDEBUG
#include "mkv.h"
#include "disk.h"
#include "cinema.h"
#include "subs.h"
#include "words.h"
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

static char said_path[900], said_post[400];
void job_api(const char *path, const char *post, int tag, int a, int b)
{
    snprintf(said_path, sizeof said_path, "%s", path);
    snprintf(said_post, sizeof said_post, "%s", post ? post : "none");
}

Reply http_piece(const char *url, int n) { return (Reply){ 0 }; }
int stream_status(const char *url) { return 0; }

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

    assert(words_of_locale("en-GB") == 1 && words_of_locale("de") == 2 && words_of_locale("uk-UA") == 0 && words_of_locale("") == 0 && words_of_locale("fil-PH") == 1);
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

    /* voices, subtitles, the next episode */
    assert(kp_play("{\"item\":{\"id\":7,\"seasons\":[{\"number\":1,\"episodes\":[{\"number\":4,\"files\":[{\"quality\":\"720p\",\"url\":{\"hls\":\"http://a/master-v1a1.m3u8\"}}],"
                   "\"audios\":[{\"lang\":\"rus\",\"channels\":6,\"type\":{\"title\":\"Многоголосый\"},\"author\":{\"title\":\"LostFilm\"}},{\"lang\":\"eng\",\"type\":{\"title\":\"Оригинал\"},\"author\":null},{}],"
                   "\"subtitles\":[{\"lang\":\"rus\",\"url\":\"http://a/1\",\"shift\":1.5,\"forced\":true},{\"lang\":\"rus\",\"url\":\"http://a/2\"},{\"lang\":\"rus\",\"url\":\"http://a/3\"},{\"lang\":\"eng\",\"url\":\"\"}]}]},"
                   "{\"number\":2,\"episodes\":[{\"number\":1}]}]}}", 1, 4, &p));
    assert(p.voices == 3 && !strcmp(p.voice[0].name, "LostFilm") && !strcmp(p.voice[0].more, "Многоголосый, русский, 5.1") && !strcmp(p.voice[1].name, "Оригинал"));
    assert(p.subs == 3 && p.sub[0].shift == 1500 && !strcmp(p.sub[0].more, "только надписи") && strcmp(p.sub[1].more, p.sub[2].more));
    assert(p.next_season == 2 && p.next_video == 1 && !p.before_video);
    /* another cinema's: its sources, and voices that are asked for one by one */
    assert(kp_play("{\"item\":{\"id\":8,\"sources\":[\"Vokino\",\"Zetflix\"],\"source\":\"Zetflix\",\"voices\":[{\"title\":\"Дубляж\"},{\"title\":\"LostFilm\"}],\"voice\":\"LostFilm\","
                   "\"videos\":[{\"files\":[{\"quality\":\"720p\",\"url\":{\"hls\":\"http://a/1.m3u8\"}}]}]}}", 0, 0, &p));
    assert(p.sources == 2 && p.source_now == 1 && p.apart && p.voices == 2 && p.voice_now == 1 && !strcmp(p.voice[0].name, "Дубляж"));
    char url[100];
    assert(kp_voice_address("http://a/master-v1a1.m3u8?t=1", 11, url, sizeof url) && !strcmp(url, "http://a/master-v1a12.m3u8?t=1"));
    assert(!kp_voice_address("http://a/4.m3u8", 2, url, sizeof url) && !strcmp(url, "http://a/4.m3u8"));
    Cue *c = subs_read("\xef\xbb\xbf" "1\r\n00:00:01,000 --> 00:00:04,000\r\n<i>Привет</i>, мир\r\nВторая &amp; строка\r\n\r\n3\r\n00:00:08,000 --> 00:00:07,000\r\nнет\r\n\r\n"
                       "2\r\n00:00:03,500 --> 00:00:07,000\r\n{\\an8}Сверху", &n);
    char said[80];
    assert(n == 2 && !strcmp(c[0].text, "Привет, мир\nВторая & строка"));
    subs_at(c, n, 3600, said, sizeof said);
    assert(!strcmp(said, "Привет, мир\nВторая & строка\nСверху"));
    subs_at(c, n, 7000, said, sizeof said);
    assert(!*said);
    subs_free(c, n);
    c = subs_read("WEBVTT\n\n01:00.000 --> 01:02.500 line:90%\nHello\n\nx --> y\n<b\n00:01.000 --> 00:02.000", &n);
    assert(n == 1 && c[0].from == 60000 && c[0].to == 62500);
    subs_free(c, n);
    assert(!subs_read("<html>", &n) && n == 0 && !subs_read(NULL, &n));

    /* votes: the likes less the dislikes, and all of them; a vote's answer has its numbers in quotes */
    Item it = { 0 };
    assert(kp_details("{\"item\":{\"id\":96,\"rating\":2282,\"rating_votes\":2448}}", &it) && it.likes == 2365 && it.dislikes == 83);
    assert(kp_details("{\"item\":{\"id\":96,\"rating\":3429,\"rating_votes\":3740}}", &it) && it.likes == 3585 && it.dislikes == 156);
    assert(kp_vote("{\"voted\":true,\"total\":\"5\",\"positive\":\"4\",\"negative\":\"1\",\"rating\":3}", &it) && it.likes == 4 && it.dislikes == 1);
    assert(!kp_vote("{\"voted\":false}", &it) && !kp_vote("<html>", &it) && !kp_vote(NULL, &it) && it.likes == 4);

    /* a title's page: two seasons, a trailer that is only YouTube's page; and one episode of it chosen */
    const char *series = "{\"item\":{\"id\":7,\"imdb\":944947,\"director\":\"Баран бо Одар\",\"cast\":\"Луис Хофманн\",\"trailer\":{\"url\":\"https://youtu.be/x\"},\"seasons\":["
        "{\"number\":1,\"episodes\":[{\"number\":1,\"watched\":1,\"duration\":3000},{\"number\":2,\"title\":\"Ложь\",\"watching\":{\"status\":0,\"time\":61}}]},"
        "{\"number\":2,\"episodes\":[{\"number\":1,\"watching\":{\"status\":-1},\"files\":[{\"quality\":\"720p\",\"url\":{\"hls\":\"http://a/s2e1\"}}]}]}]}}";
    Title t = { 0 };
    assert(kp_title(series, &t) && t.n == 3 && t.ep[0].seen && t.ep[1].time == 61 && !t.ep[1].seen && t.ep[2].season == 2 && kp_next(&t) == 1);
    assert(!t.trailer[0] && !strcmp(t.director, "Баран бо Одар") && t.ep[0].seconds == 3000);
    /* what's next: on from where the watching has got to, whatever was never marked before it */
    Episode five[5] = { { 0 } };
    Title w = { .ep = five, .n = 5 };
    assert(kp_next(&w) == 0);
    five[3].time = 700, five[3].seconds = 3000;
    assert(kp_next(&w) == 3);          /* begun, and nothing before it marked */
    five[3].time = 2990;
    assert(kp_next(&w) == 4);          /* left in its last seconds: it's over */
    five[3].time = 0, five[2].seen = 1, five[0].time = 50;
    assert(kp_next(&w) == 3);          /* after the last one watched, not the one given up long ago */
    five[4].seen = 1;
    assert(kp_next(&w) == 0);          /* the last is watched: the first that isn't */
    for (int i = 0; i < 5; i++) five[i].seen = 1;
    assert(kp_next(&w) == 0);
    assert(!kp_title("<html>", &t) && t.n == 3);
    assert(kp_play(series, 2, 1, &p) && !strcmp(p.from_where[0].url, "http://a/s2e1") && p.season == 2 && p.video == 1 && !strcmp(p.imdb, "tt0944947"));
    assert(!kp_play(series, 2, 9, &p) && !kp_play(series, 1, 2, &p));
    assert(kp_title("{\"item\":{\"id\":8,\"videos\":[]}}", &t) && t.n == 0 && kp_next(&t) == -1);
    kp_item_free(&t.it);
    free(t.ep);
    /* the history: a title once, however many of its episodes there are */
    assert(kp_more("{\"items\":[{\"title\":\"\\\"pagination\\\"\"}],\"pagination\":{\"total\":3,\"current\":2}}"));
    assert(!kp_more("{\"pagination\":{\"total\":3,\"current\":3}}") && !kp_more("{\"items\":[]}") && !kp_more(NULL));
    l = kp_items("{\"history\":[{\"item\":{\"id\":5,\"title\":\"A\",\"new\":2}},{\"item\":{\"id\":5,\"title\":\"A\",\"plot\":\"p\"}},{\"item\":{\"id\":6,\"title\":\"B\"}}]}", &n);
    assert(n == 2 && l[0].fresh == 2 && l[1].id == 6 && !l[1].plot);
    free(l);
    l = kp_channels("{\"channels\":[{\"id\":3,\"title\":\"One\",\"logos\":{\"s\":\"http://l\"},\"stream\":\"http://s\"},{\"id\":4,\"title\":\"no stream\"}]}", &n);
    assert(n == 1 && l[0].id == -4 && !strcmp(l[0].plot, "http://s") && !strcmp(l[0].poster, "http://l"));
    kp_item_free(&l[0]);
    free(l);
    Option *g = kp_options("{\"items\":[{\"id\":1,\"title\":\"Комедия\",\"type\":\"movie\"},{\"id\":2,\"title\":\"Рок\",\"type\":\"music\"}]}", "concert", &n);
    assert(n == 1 && g[0].id == 2);
    free(g);
    Folder *f = kp_folders("{\"items\":[{\"id\":3,\"title\":\"Вечером\",\"count\":\"4\"},{\"title\":\"no id\"}]}", "items", &n);
    assert(n == 1 && f[0].id == 3 && f[0].count == 4 && !strcmp(f[0].title, "Вечером"));
    free(f);
    assert(!kp_folders("{\"items\":{}}", "folders", &n) && n == 0);

    Skip skip[SKIPS];
    kp_skips("{\"intro\":{\"start_ms\":6000,\"end_ms\":105000},\"recap\":null,\"outro\":{\"start_ms\":9000,\"end_ms\":8000}}", skip);
    assert(skip[INTRO].from == 6000 && skip[INTRO].to == 105000 && !skip[RECAP].to && !skip[CREDITS].to);
    kp_skips("<html>", skip);
    assert(!skip[INTRO].to);
    char number[16], where[540];
    Item show = { .year = 2008, .original = "Breaking Bad", .title = "Во все тяжкие" }, ours = { .year = 2023, .title = "Слово пацана" };
    const char *found = "{\"metas\":[{\"id\":\"tt2387761\",\"name\":\"Breaking Bad: Minisodes\",\"releaseInfo\":\"2008\"},{\"id\":\"tt1\",\"name\":\"Breaking Bad\",\"releaseInfo\":\"2009\"},"
        "{\"id\":\"kitsu:5\",\"name\":\"Breaking Bad\",\"releaseInfo\":\"2008\"},{\"id\":\"tt0903747\",\"name\":\"Breaking bad\",\"releaseInfo\":\"2008-2013\"}]}";
    kp_imdb(found, &show, number);
    assert(!strcmp(number, "tt0903747"));
    kp_imdb("{\"metas\":[{\"id\":\"tt28429213\",\"name\":\"The Boy's Word\",\"releaseInfo\":\"2023-\"}]}", &ours, number);
    assert(!strcmp(number, "tt28429213"));
    kp_imdb(found, &ours, number);
    assert(!*number);
    kp_imdb_address(&show, where, sizeof where);
    assert(!strcmp(where, "/catalog/series/top/search=Breaking%20Bad.json"));
    assert(kp_same_language("ger", "deu") && !kp_same_language("rus", "ukr") && !kp_same_language("", ""));

    char dir[] = "/tmp/kpuppy-test-XXXXXX", file[100];
    assert(mkdtemp(dir));
    kinopub.init(dir);
    assert(!kinopub.signed_in());
    Result r = { 0 };
    next[0].status = 200, next[0].body = "{\"access_token\":\"a\",\"refresh_token\":\"r\",\"expires_in\":3600}";
    kinopub.poll_code(&r);
    assert(r.status == 200 && kinopub.signed_in());
    /* a renewal the network lost leaves the sign-in; one KinoPub refuses ends it */
    asked = 0;
    next[0].status = 401, next[1].status = 0, next[1].body = NULL;
    Reply a = kinopub.call("/v1/items", NULL);
    assert(a.status == 0 && kinopub.signed_in());
    free(a.body);
    /* a 400 that isn't KinoPub's own, of something on the way, leaves it too */
    asked = 0;
    next[1].status = 400, next[1].body = "<html>Bad Request</html>";
    a = kinopub.call("/v1/items", NULL);
    assert(a.status == 0 && kinopub.signed_in());
    free(a.body);
    /* renewed, and 401 again: it isn't the sign-in that's refused */
    asked = 0;
    next[1].status = 200, next[1].body = "{\"access_token\":\"b\",\"refresh_token\":\"r\",\"expires_in\":3600}", next[2].status = 401, next[2].body = NULL;
    a = kinopub.call("/v1/items", NULL);
    assert(a.status == 403 && kinopub.signed_in());
    free(a.body);
    asked = 0;
    next[1].status = 400, next[1].body = "{\"error\":\"invalid_grant\"}";
    a = kinopub.call("/v1/items", NULL);
    assert(a.status == 401);
    free(a.body);
    kinopub.sign_out();
    assert(!kinopub.signed_in());

    /* what KinoPub is asked for */
    assert(!strcmp(kinopub.list_address(&(List){ KP_BY_IMDB, "serial", 48, .genre = 3, .country = 5, .from = 1990, .to = 1999, .kinopoisk = 7, .uhd = 1, .finished = 1 }, 2),
                   "/v1/items?type=serial&sort=imdb_rating-&perpage=48&page=2&genre=3&country=5&year=1990-1999&conditions%5B0%5D=kinopoisk_rating%3E%3D7&quality=4&finished=1"));
    assert(!strcmp(kinopub.list_address(&(List){ KP_NEW, "movie", .from = 2020, .to = 2020 }, 0), "/v1/items?type=movie&sort=created-&year=2020"));
    assert(!strcmp(kinopub.list_address(&(List){ KP_COLLECTION, .many = 48, .id = 7 }, 1), "/v1/collections/view?id=7&perpage=48&page=1"));
    assert(!strcmp(kinopub.list_address(&(List){ KP_FOLDER, .many = 48, .id = 7 }, 1), "/v1/bookmarks/7?perpage=48&page=1"));
    assert(!strcmp(kinopub.list_address(&(List){ KP_HISTORY, .many = 40 }, 0), "/v1/history?perpage=40") && !strcmp(kinopub.list_address(&(List){ KP_FOLLOWED }, 0), "/v1/watching/serials?subscribed=1"));
    kinopub.ask_search("a b&", IN_CAST, 48, 1, 0, 0, 0);
    assert(!strcmp(said_path, "/v1/items/search?perpage=48&page=1&field=cast&q=a%20b%26"));
    kinopub.tell_season(7, 2, 0, 0, 0);
    assert(!strcmp(said_path, "/v1/watching/toggle?id=7&season=2") && !strcmp(said_post, "none"));
    kinopub.tell_seen(7, 0, 1, 1, 0, 0, 0);
    assert(!strcmp(said_path, "/v1/watching/toggle?id=7&video=1"));
    kinopub.tell_new_folder("Моё \"1\\2\"\n", 0, 0, 0);
    assert(!strcmp(said_post, "{\"title\":\"Моё \\\"1\\\\2\\\"\"}"));

    /* a voice's key, whose name may have a bar in it */
    assert(kp_key_name("MVO | Jaskier|русский, 5.1|rus") == strlen("MVO | Jaskier") && kp_key_name("A||") == 1 && !kp_key_name(""));

    /* the names of a Matroska file's voices: a picture, two voices and an unknown element, in a segment of unknown size */
    static const unsigned char mkv[] = "\x1A\x45\xDF\xA3\x80" "\x18\x53\x80\x67\x01\xFF\xFF\xFF\xFF\xFF\xFF\xFF" "\xEC\x82\0\0"
        "\x16\x54\xAE\x6B\xA8" "\xAE\x83\x83\x81\x01" "\xAE\x92\x83\x81\x02\x53\x6E\x84" "Dub\n" "\x86\x86" "A_EAC3" "\xAE\x8A\x83\x81\x02\x86\x85" "A_AAC" "\x1F\x43\xB6\x75";
    MkvVoice name[4];
    assert(mkv_voices(mkv, sizeof mkv - 1, name, 4) == 2 && !strcmp(name[0].name, "Dub ") && !strcmp(name[0].codec, "A_EAC3") && !name[1].name[0] && !strcmp(name[1].codec, "A_AAC"));
    for (size_t n = 0; n < sizeof mkv - 5; n++) { /* what's cut off anywhere: none, and nothing is read past it */
        unsigned char *cut = malloc(n + !n);
        memcpy(cut, mkv, n);
        assert(!mkv_voices(cut, n, name, 4));
        free(cut);
    }

    /* what VoKino is told */
    int id = kp_id("64a1b2c3d4e5f60718290011");
    assert(id > 0 && kp_id("64a1b2c3d4e5f60718290011") == id && kp_id("64a1b2c3d4e5f60718290012") != id && !strcmp(kp_key(id), "64a1b2c3d4e5f60718290011"));
    vokino.tell_time(id, 2, 5, 61, 3000, 0, 0, 0);
    assert(!strcmp(said_path, "/v2/timeline/watch?ident=64a1b2c3d4e5f60718290011_2_5&current=61&time=3000&webplayer=true"));
    vokino.tell_time(id, 0, 1, 61, 0, 0, 0, 0); /* its length isn't known: that place would mean nothing */
    assert(!strcmp(said_path, "nothing"));
    vokino.tell_seen(id, 0, 1, 0, 0, 0, 0);
    assert(!strcmp(said_path, "/v2/timeline/unwatch?ident=64a1b2c3d4e5f60718290011"));
    assert(!vokino.list_address(&(List){ KP_FOLDERS }, 0) && !kinopub.list_address(&(List){ KP_FOLDER }, 0));

    /* what's kept for the next run */
    size_t len;
    disk_init(dir);
    assert(!disk_get("/v1/a", &len, 1) && disk_put("/v1/a", "one", 3) && !disk_put("/v1/a", "one", 3) && disk_put("/v1/a", "two!", 4));
    char *kept = disk_get("/v1/a", &len, 1);
    assert(kept && len == 4 && !strcmp(kept, "two!") && !disk_get("/v1/b", &len, 1) && !disk_get("/v1/a", &len, 0));
    free(kept);
    char *much = calloc(1, 4 << 20);
    for (int i = 0; i < 9; i++) snprintf(file, sizeof file, "big %d", i), assert(disk_put(file, much, 4 << 20)); /* more than there's room for */
    free(much);
    int left = 0;
    for (int i = 0; i < 9; i++) snprintf(file, sizeof file, "big %d", i), kept = disk_get(file, &len, 1), left += kept != NULL, free(kept);
    assert(left >= 5 && left < 8);
    disk_clear();
    assert(!disk_get("/v1/a", &len, 1) && !disk_get("big 8", &len, 1));
    snprintf(file, sizeof file, "rm -r %s", dir);
    assert(system(file) == 0);
    puts("kinopub: ok");
    return 0;
}
