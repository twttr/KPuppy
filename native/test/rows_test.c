/* What the rows of the home screen hold and what's done with them, with no screen, no network and no focus: rows.c alone. */
#undef NDEBUG
#include "disk.h"
#include "grid.h"
#include "rows.h"
#include "settings.h"
#include "title.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What the rows ask of others: kept, to be looked at. */
static struct { char path[300], post[100]; int tag, a, b; } jobs[60];
static int jobs_n;
static char done[200];
Settings settings = { .watching = 1 };
void job_api(const char *path, const char *post, int tag, int a, int b)
{
    snprintf(jobs[jobs_n].path, sizeof jobs->path, "%s", path);
    snprintf(jobs[jobs_n].post, sizeof jobs->post, "%s", post ? post : "");
    jobs[jobs_n].tag = tag, jobs[jobs_n].a = a, jobs[jobs_n++].b = b;
}
void net_hold(int on) { (void)on; }
Reply http(const char *url, const char *post, const char *bearer) { (void)url; (void)post; (void)bearer; return (Reply){ 0 }; }
Reply http_piece(const char *url, int n) { (void)url; (void)n; return (Reply){ 0 }; }
int stream_status(const char *url) { (void)url; return 0; }
void message(const char *s, Uint32 ms) { (void)ms; snprintf(done, sizeof done, "says %s", s); }
void title_open(const Item *it) { snprintf(done, sizeof done, "title %d", it->id); }
void grid_open(const char *type, const char *name, int genre) { snprintf(done, sizeof done, "catalogue %s %s %d", type, name, genre); }
void grid_list(int what, int id, const char *name) { snprintf(done, sizeof done, "list %d %d %s", what, id, name); }
void grid_name(void) { snprintf(done, sizeof done, "new folder"); }

/* The cinema answers the last question about a row. */
static unsigned answer(int tag, int a, int status, const char *body)
{
    for (int i = jobs_n - 1; i >= 0; i--) {
        if (jobs[i].tag != tag || jobs[i].a != a) continue;
        Result r = { .tag = tag, .a = a, .b = jobs[i].b, .status = status, .body = (char *)body };
        return rows_take(&r);
    }
    assert(!"it wasn't asked for");
    return 0;
}

int main(void)
{
    char dir[] = "/tmp/kpuppy-rows-XXXXXX";
    assert(mkdtemp(dir));
    disk_init(dir);

    /* one answer makes two rows: series with new episodes, and the others */
    rows_open(HOME_ROWS, "Главная");
    assert(rows_n == 7 && jobs_n == 6 && !rows_known());
    assert(answer(TAG_ROW, 0, 200, "{\"items\":[]}") == 1 && rows[0].state == 2);
    assert(answer(TAG_ROW, 1, 200, "{\"items\":[{\"id\":1,\"title\":\"a\",\"new\":0},{\"id\":2,\"title\":\"b\",\"new\":3}]}") == 6);
    assert(rows[1].n == 1 && rows[1].items[0].id == 2 && rows[1].items[0].fresh == 3 && rows[2].n == 1 && rows[2].items[0].id == 1);
    assert(rows_known() == 1);
    rows_choose(1, 0);
    assert(!strcmp(done, "title 2"));
    assert(!rows_can_remove(1, 0));

    /* details are asked for once; those of a title that is in the row's newer list stay, and an answer to an older list is dropped */
    int was = jobs_n;
    assert(!rows_details(1, 0) && !rows_details(1, 0) && jobs_n == was + 1);
    int about = jobs[was].a;
    assert(!answer(TAG_DETAILS, about, 200, "{\"item\":{\"id\":2,\"plot\":\"words\",\"posters\":{\"wide\":\"w\"}}}") && !strcmp(rows[1].items[0].plot, "words"));
    rows_tick();
    assert(jobs_n == was + 1);
    rows_stale();
    rows_tick();
    assert(jobs_n == was + 3); /* the account's own only */
    assert(answer(TAG_ROW, 1, 200, "{\"items\":[{\"id\":3,\"title\":\"c\",\"new\":1},{\"id\":2,\"title\":\"b\",\"new\":4}]}") == 6);
    assert(rows[1].n == 2 && rows[1].items[1].fresh == 4 && !strcmp(rows[1].items[1].plot, "words") && rows[2].state == 2);
    assert(!answer(TAG_DETAILS, about, 200, "{\"item\":{\"id\":2,\"plot\":\"late\"}}") && !rows[1].items[0].plot);
    assert(!answer(TAG_ROW, 1, 200, "{\"items\":[{\"id\":3,\"title\":\"c\",\"new\":1},{\"id\":2,\"title\":\"b\",\"new\":4}]}")); /* the same as on the disk */

    /* the next time it's there at once; when nothing answers, too */
    rows_open(HOME_ROWS, "Главная");
    assert(rows[1].n == 2 && rows_known() == 1);
    assert(!answer(TAG_ROW, 1, 0, "") && rows[1].n == 2 && !strncmp(done, "says ", 5));

    /* folders: tiles, the last one makes a new folder and can't go */
    rows_open(MY_ROWS, "Моё");
    assert(answer(TAG_ROW, 2, 200, "{\"items\":[{\"id\":5,\"title\":\"f\",\"count\":2}]}") == 4 && rows[2].n == 2);
    rows_choose(2, 1);
    assert(!strcmp(done, "new folder") && !rows_can_remove(2, 1) && rows_can_remove(2, 0));
    rows_remove(2, 0);
    assert(jobs[jobs_n - 1].tag == TAG_CHANGED && strstr(jobs[jobs_n - 1].post, "5"));
    was = jobs_n;
    answer(TAG_CHANGED, 0, 200, "{}");
    rows_tick();
    assert(jobs_n > was);

    /* what's asked for no longer matters */
    rows_forget();
    assert(!answer(TAG_ROW, 0, 200, "{\"items\":[{\"id\":1,\"title\":\"a\"}]}") && !rows[0].n);
    rows_open(NO_ROWS, "");
    disk_clear();
    puts("rows: ok");
    return 0;
}
