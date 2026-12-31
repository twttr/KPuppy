/* The catalogue, the search, the channels and the folders with no screen, no network and no focus: catalogue.c alone. */
#include "alone.h"
#include "catalogue.h"
#include "player.h"

static int stale;
void rows_stale(void) { stale++; }
void play_channel(const char *name, const char *address) { snprintf(done, sizeof done, "plays %s %s", name, address); }

static void answer(int tag, int a, int status, const char *body)
{
    Result r = answer_of(tag, a, status, body);
    catalogue_take(&r);
}

static const char *last(void) { return jobs[jobs_n - 1].path; }

int main(void)
{
    alone();

    /* the catalogue: pages one after another, a filter begins anew and what comes late for the old choice is dropped */
    catalogue_open("movie", "Фильмы", 0);
    assert(G.open == CATALOGUE && G.asked && strstr(last(), "type=movie") && strstr(last(), "page=1"));
    answer(TAG_GENRES, 0, 200, "{\"items\":[{\"id\":4,\"title\":\"Драма\",\"type\":\"movie\"},{\"id\":9,\"title\":\"Триллер\",\"type\":\"movie\"}]}");
    assert(filter_options(GENRE) == 3 && !strcmp(option_name(GENRE, 2), "Триллер") && !strcmp(filter_name(RATING), "Оценка") && !filter_there(STATUS));
    answer(TAG_TITLES, 1, 200, "{\"items\":[{\"id\":1,\"title\":\"a\"},{\"id\":2,\"title\":\"b\"}],\"pagination\":{\"current\":1,\"total\":3}}");
    assert(G.n == 2 && G.more && !G.asked);
    catalogue_choose(1);
    assert(!strcmp(done, "title 2"));
    catalogue_more();
    assert(strstr(last(), "page=2"));
    Result late = answer_of(TAG_TITLES, 2, 200, "{\"items\":[{\"id\":3,\"title\":\"c\"}]}");
    int times = G.times;
    filter_choose(GENRE, 0);
    assert(G.times == times); /* it's what's chosen already */
    filter_choose(GENRE, 2);
    assert(G.times > times && !G.n && filter_now(GENRE) == 2 && !strcmp(filter_name(GENRE), "Триллер") && strstr(last(), "genre=9"));
    assert(!catalogue_asked(&late));
    catalogue_take(&late);
    assert(!G.n && G.asked);

    /* a part of the menu is there again as it was left, but at another cinema */
    catalogue_part("serial", "Сериалы");
    filter_choose(SORT, 1);
    answer(TAG_TITLES, 1, 200, "{\"items\":[{\"id\":5,\"title\":\"e\"}],\"pagination\":{\"current\":1,\"total\":3}}");
    catalogue_part("movie", "Фильмы");
    assert(!G.n && G.asked);
    catalogue_part("serial", "Сериалы");
    assert(G.n == 1 && G.items[0].id == 5 && G.more && !G.asked && filter_now(SORT) == 1);
    catalogue_close();
    cinema = &vokino;
    catalogue_part("serial", "Сериалы");
    assert(!G.n && G.asked && !filter_now(SORT));
    catalogue_close();
    cinema = &kinopub;
    catalogue_open("movie", "Фильмы", 0);

    /* no answer: the same page can be asked for once more */
    answer(TAG_TITLES, 1, 0, "");
    assert(G.failed && !G.more);
    catalogue_more();
    assert(!G.failed && strstr(last(), "page=1"));

    /* the search waits till the typing rests, wants two letters, and goes on among people, where nothing comes twice */
    catalogue_search();
    catalogue_type("т");
    Uint32 now = G.typed;
    assert(!catalogue_tick(now + 499) && catalogue_tick(now + 500) && !G.looked_for && !G.asked);
    catalogue_type("ь");
    catalogue_type("м");
    catalogue_type(NULL);
    assert(!strcmp(G.q, "ть") && catalogue_tick(G.typed + 500) && G.looked_for && G.asked);
    answer(TAG_TITLES, 1, 200, "{\"items\":[{\"id\":7,\"title\":\"Тьма\"}]}");
    assert(G.n == 1 && G.more);
    catalogue_more();
    assert(strstr(last(), "field=director"));
    answer(TAG_TITLES, 1, 200, "{\"items\":[{\"id\":7,\"title\":\"Тьма\"},{\"id\":8,\"title\":\"d\"}]}");
    assert(G.n == 2 && G.items[1].id == 8);

    /* a folder: a title goes, and the list is asked for anew */
    catalogue_list(LIST, (List){ KP_FOLDER, .id = 5 }, "Папка");
    assert(catalogue_folder() == 5);
    answer(TAG_TITLES, 1, 200, "{\"items\":[{\"id\":1,\"title\":\"a\"}]}");
    catalogue_remove(0);
    int was = jobs_n;
    catalogue_remove(0);
    assert(G.changing && jobs_n == was); /* one at a time */
    answer(TAG_CHANGE, 0, 200, "{}");
    assert(stale == 1 && !G.n && G.asked);

    /* a new folder needs a name */
    catalogue_name();
    assert(!G.q[0]);
    catalogue_type(" ");
    was = jobs_n;
    catalogue_create();
    assert(jobs_n == was && !strncmp(done, "says ", 5));
    catalogue_type("Аб");
    catalogue_create();
    assert(G.changing && strstr(jobs[jobs_n - 1].post, "Аб"));
    answer(TAG_CHANGE, 0, 200, "{}");
    assert(stale == 2 && !G.open && !G.q[0]);

    /* the channel watched last goes first */
    settings.channel[0] = 13; /* (they are kept as the ids here are, one more than the cinema's) */
    catalogue_list(CHANNELS, (List){ KP_CHANNELS }, "");
    answer(TAG_TITLES, 1, 200, "{\"channels\":[{\"id\":11,\"title\":\"one\",\"stream\":\"s1\"},{\"id\":12,\"title\":\"two\",\"stream\":\"s2\"}]}");
    assert(G.n == 2 && G.items[0].id == -13);
    catalogue_choose(0);
    assert(!strcmp(done, "plays two s2"));

    catalogue_close();
    disk_clear();
    puts("catalogue: ok");
    return 0;
}
