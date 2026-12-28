/* What plays with no screen, no network and no video: film.c alone, told by this what the TV would tell. */
#include "alone.h"
#include "film.h"

static int stale, screen = -1, refreshed;
void rows_stale(void) { stale++; }
void title_refresh(void) { refreshed++; }
void player_screen(int on, int told) { (void)told; screen = on; }
void job_call(void (*fn)(Result *r), const char *about, int tag, int b) { (void)fn; job_api(about, NULL, tag, 0, b); }
void job_file(const char *url, int tag, int a, int b) { job_api(url, NULL, tag, a, b); }
void stream_look(Result *r) { (void)r; }
void settings_save(void) { }

static VideoInfo tv;
static char playing[300];
static int from, sought = -1, plays;
void video_play(const char *url, int from_ms, int voice) { (void)voice; snprintf(playing, sizeof playing, "%s", url); from = from_ms; plays++; tv = (VideoInfo){ .state = VIDEO_LOADING }; }
void video_pause(int paused) { tv.state = paused ? VIDEO_PAUSED : VIDEO_PLAYING; }
void video_seek(int ms) { sought = ms; }
void video_voice(int k) { (void)k; }
void video_stop(void) { tv = (VideoInfo){ 0 }; }
VideoInfo video_info(void) { return tv; }

static void answer(int tag, int a, int status, const char *body)
{
    Result r = answer_of(tag, a, status, body);
    r.body = strdup(body);
    film_take(&r);
    free(r.body);
}

static void at(int ms) { tv = (VideoInfo){ .state = VIDEO_PLAYING, .shown = 1, .position = ms, .duration = 3000000, .at = SDL_GetTicks() }; }
static void tick(Uint32 now) { film_tick(now, &(VideoInfo){ tv.state, tv.shown, tv.buffering, tv.position, tv.duration, tv.at }); }

#define FILES(e) "\"files\":[{\"quality\":\"1080p\",\"url\":{\"hls\":\"http://a/" e "-1080\"}},{\"quality\":\"720p\",\"url\":{\"hls\":\"http://a/" e "-720\"}}]"
#define SERIAL "{\"item\":{\"id\":7,\"title\":\"s\",\"type\":\"serial\",\"seasons\":[{\"number\":1,\"episodes\":[" \
    "{\"number\":1,\"duration\":3000,\"watching\":{\"status\":0,\"time\":600}," FILES("e1") "}," \
    "{\"number\":2,\"duration\":3000,\"watching\":{\"status\":-1,\"time\":0}," FILES("e2") "}]}]}}"

int main(void)
{
    alone();
    player_init(dir);
    SDL_GetTicks();
    SDL_Delay(5); /* (0 is no time) */

    /* it goes on from where it was left, and offers to begin anew */
    play_title(&(Item){ .id = 7, .title = "s", .serial = 1 }, 0, 0);
    assert(F.asked == 7 && player_asked() && !F.starts);
    answer(TAG_PLAY, 7, 200, SERIAL);
    assert(F.starts == 1 && screen == 1 && F.p.video == 1 && from == 600000 && F.p.next_video == 2 && !F.asked);
    int start = plays;
    at(601000);
    Uint32 now = SDL_GetTicks();
    tick(now);
    assert(film_offers() && F.offer == SKIPS && !strcmp(film_offer_says(), "Смотреть с начала"));
    film_pass_over();
    assert(!film_offers() && F.seek_to == 0);
    tick(now + 10);
    assert(sought == 0 && F.seeks == 1);

    /* jumps add up, and it goes there when no more come */
    at(0);
    tick(now + 20);
    assert(F.seek_to < 0);
    at(100000);
    film_jump(&tv, 15000);
    film_jump(&tv, 15000);
    sought = -1;
    tick(SDL_GetTicks() + 100);
    assert(sought < 0 && film_at(&tv) == 130000);
    tick(SDL_GetTicks() + 600);
    assert(sought == 130000);
    at(130000);
    tick(SDL_GetTicks() + 700);
    assert(F.seek_to < 0);

    /* another quality from the same place, kept for the title */
    assert(film_has(QUALITY) && film_rows(QUALITY) == 2 && !film_has(VOICE) && film_has(EPISODES) && film_row(EPISODES) == 0);
    int other = !film_row(QUALITY);
    film_choose(QUALITY, other);
    assert(plays == start + 1 && from == 130000 && film_row(QUALITY) == other && F.c.quality[0]);
    film_choose(QUALITY, other);
    assert(plays == start + 1); /* it's what's chosen already */
    char quality[8];
    strcpy(quality, F.c.quality);

    /* it broke off: asked for anew, and on from the same place */
    at(200000);
    tick(SDL_GetTicks());
    int closes = F.closes;
    tv.state = VIDEO_FAILED;
    tick(SDL_GetTicks());
    assert(F.back_at && F.closes > closes && F.place == 200);
    tick(F.back_at);
    assert(!F.back_at && F.asked == 7 && F.again);
    answer(TAG_PLAY, 7, 200, SERIAL);
    assert(from == 200000 && F.p.video == 1 && !F.failed && !strcmp(F.c.quality, quality));

    /* the end: the next one after a while */
    at(3000000);
    tv.state = VIDEO_ENDED;
    tick(SDL_GetTicks());
    assert(F.next_at && !F.asked);
    tick(F.next_at);
    assert(!F.next_at && (F.asked == 7 || F.starts == 3));
    if (F.asked) answer(TAG_PLAY, 7, 200, SERIAL);
    assert(F.p.video == 2 && !F.p.next_video && strstr(playing, "e2"));

    /* left: the place is told, and the home screen and the page hear of it once that's there */
    at(50000);
    player_leave();
    assert(!screen && !F.on && player_saving());
    int before = stale;
    while (player_saving()) answer(TAG_MARK, 0, 200, "{}");
    assert(stale > before && refreshed);

    /* what was chosen is there the next time */
    play_title(&(Item){ .id = 7, .title = "s", .serial = 1 }, 1, 2);
    assert(!strcmp(F.c.quality, quality));
    player_forget();
    assert(!player_asked());

    /* no video, and the screen goes again */
    play_title(&(Item){ .id = 9, .title = "f" }, 0, 0);
    answer(TAG_PLAY, 9, 200, "{\"item\":{\"id\":9,\"videos\":[]}}");
    assert(!F.asked && !strncmp(done, "says ", 5));

    /* a channel has no place to go to */
    play_channel("c", "http://a/live");
    assert(F.live && screen == 1);
    at(1000);
    film_jump(&tv, 15000);
    assert(F.seek_to < 0);
    player_leave();
    subs_free(F.cue, F.cues);
    free(F.t.ep);
    free(F.t.it.plot);
    puts("what plays: ok");
    return 0;
}
