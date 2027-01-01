/* Two devices, a process each, with one sign-in: over the real server/worker.js and a KinoPub that, as the real one, forgets the old tokens when it gives new ones (shared_test.mjs has both). */
#undef NDEBUG
#include "cinema.h"
#include "shared.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int in, out; /* from the other device, to it */
static char who;
static void tell_it(const char *s) { assert(write(out, s, 9) == 9); }
static const char *hear(void)
{
    static char s[10];
    for (int n = 0, k; n < 9; n += k) assert((k = (int)read(in, s + n, (size_t)(9 - n))) > 0);
    return s;
}
static void meet(void) { tell_it("here     "); hear(); }
static int has(const Cinema *c, const char *what)
{
    char *s = c->keep();
    int there = s && strstr(s, what);
    free(s);
    return there;
}
static int call(void)
{
    Reply a = kinopub.call("/v1/user", NULL);
    free(a.body);
    return a.status;
}
static int join(const char *code)
{
    Result r = { .body = (char *)code };
    shared_join(&r);
    return r.status;
}

static void first(void)
{
    kinopub.take("{\"access\":\"a1\",\"refresh\":\"r1\",\"expires\":9999999999}");
    vokino.take("{\"token\":\"v0kin0-t0ken\",\"email\":\"me\"}");
    for (int i = 0; i < 2; i++) {
        Result r = { 0 }, m;
        shared_begin(&r);
        assert(r.status == 200 && strlen(r.body) == 8);
        char said[10];
        snprintf(said, sizeof said, "%s ", r.body);
        if (!i) said[7] = said[7] == '9' ? '0' : said[7] + 1; /* mistyped */
        tell_it(said);
        do SDL_Delay(100), m = (Result){ 0 }, shared_meet(&m); while (m.status == 202);
        assert(m.status == (i ? 200 : 403));
        meet();
        free(r.body);
    }
}

static void second(void)
{
    kinopub.take("{\"access\":\"own\",\"refresh\":\"own\",\"expires\":9999999999}"); /* a sign-in of its own, which goes */
    assert(join("0000") == 404);
    char code[10];
    snprintf(code, sizeof code, "%.8s", hear());
    assert(join(code) == 403 && !shared_on() && has(&kinopub, "own"));
    meet();
    snprintf(code, sizeof code, "%.8s", hear());
    assert(join(code) == 200 && shared_on());
    meet();
    assert(join(code) == 404); /* it's good once */
    assert(has(&kinopub, "\"r1\"") && has(&vokino, "v0kin0-t0ken") && has(&vokino, "me"));
}

int main(int argc, char **argv)
{
    int a[2], b[2];
    char dir[] = "/tmp/kpuppy-shared-XXXXXX";
    assert(!pipe(a) && !pipe(b));
    pid_t other = fork();
    who = other ? 'A' : 'B';
    in = other ? a[0] : b[0];
    out = other ? b[1] : a[1];
    close(other ? a[1] : b[1]);
    assert(mkdtemp(dir));
    net_start("");
    kinopub.init(dir);
    vokino.init(dir);
    shared_init(dir);
    assert(shared_there() && !shared_on());
    if (other) first();
    else second();
    meet();
    assert(call() == 200);
    meet();
    /* one renews; the other, whose token is refused then, finds the new one */
    if (other) kinopub.take("{\"access\":\"a1\",\"refresh\":\"r1\",\"expires\":1}"), assert(call() == 200);
    meet();
    assert(call() == 200 && has(&kinopub, "\"r2\""));
    meet();
    /* both at once: only one gets it */
    kinopub.take("{\"access\":\"a2\",\"refresh\":\"r2\",\"expires\":1}");
    meet();
    assert(call() == 200 && has(&kinopub, "\"r3\""));
    meet();
    /* it's kept over a restart; who leaves takes nothing from the other */
    shared_init(dir);
    assert(shared_on() && !shared_newer(&kinopub));
    if (!other) {
        shared_off();
        vokino.sign_out();
        shared_tell(&vokino);
    }
    meet();
    if (other) {
        vokino.take("{\"token\":\"an0ther\",\"email\":\"me\"}");
        shared_tell(&vokino);
        assert(call() == 200);
    }
    meet();
    shared_init(dir);
    assert(shared_on() == (other != 0) && !shared_newer(&vokino));
    /* deleted by one: that one stays signed in and shares anew; the other is signed out, and doesn't renew what it still has */
    if (other) {
        Result r = { 0 }, m;
        shared_begin(&r);
        char said[10];
        snprintf(said, sizeof said, "%s ", r.body);
        tell_it(said);
        do SDL_Delay(100), m = (Result){ 0 }, shared_meet(&m); while (m.status == 202);
        assert(m.status == 200);
        meet();
        shared_remove(&m);
        assert(m.status == 200 && !shared_on() && has(&vokino, "an0ther") && call() == 200);
        r.status = 0;
        shared_begin(&r);
        assert(r.status == 200 && shared_on());
        free(r.body);
        meet();
    } else {
        Result r = { 0 };
        kinopub.sign_out();
        char code[10];
        snprintf(code, sizeof code, "%.8s", hear());
        assert(join(code) == 200 && has(&vokino, "an0ther"));
        meet();
        meet();
        kinopub.take("{\"access\":\"a3\",\"refresh\":\"r3\",\"expires\":1}");
        assert(call() != 200 && !shared_on() && !vokino.signed_in() && !kinopub.signed_in());
        shared_refresh(&r);
        assert(r.status == 204);
    }
    printf("shared sign-in, device %c: ok\n", who);
    fflush(stdout);
    int status = 0;
    if (other) assert(wait(&status) == other && !status);
    _exit(0); /* (the workers) */
}
