/* See loader.h: on threads of the app's own, for a system that lets it go on behind another app. */
#include "loader.h"
#include "log.h"
#include "net.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <unistd.h>

enum { THREADS = 3 };
typedef struct Film {
    char folder[700], **url;
    int n, left;             /* pieces, and those that aren't there */
    char *is;                /* of each: 0 to be fetched, 1 it's on its way, 2 there */
    int gone, users;         /* gone: nobody wants it, and the last to use it frees it */
    struct Film *next;
} Film;
static Film *films; /* in the order they were asked for */
static SDL_mutex *lock;
static SDL_cond *wake;
static int waits;
static Uint32 rests_till, rest; /* after a refusal, for all of them: 4 s, then twice as long each time, 60 at most */

static void film_free(Film *f)
{
    if (f->n) free(f->url[0]);
    free(f->url);
    free(f->is);
    free(f);
}

/* Out of the list; under lock. */
static void leave(Film *f)
{
    Film **at = &films;
    while (*at && *at != f) at = &(*at)->next;
    if (*at) *at = f->next;
    f->gone = 1;
    if (!f->users) film_free(f);
    if (!films) loader_busy(0);
}

static void stop(Film *f, int status)
{
    char path[720], s[12];
    snprintf(path, sizeof path, "%s/stopped", f->folder);
    snprintf(s, sizeof s, "%d", status);
    FILE *to = fopen(path, "w"); /* (there's room for that much in most file systems even then; else it's found out again at the next start) */
    if (to) fputs(s, to), fclose(to);
    say("loader: stopped, status %d", status);
}

/* 0: it's there; -1: there's no room; else the server's status, or -2 for none. */
static int fetch(const Film *f, int k)
{
    char path[720], fresh[730];
    if (loader_room(f->folder) < LOADER_SPARE) return -1;
    Reply r = http(f->url[k], NULL, NULL);
    int is = r.status == 200 && r.len ? 0 : r.status && r.status != 200 ? r.status : -2;
    snprintf(path, sizeof path, "%s/%d.ts", f->folder, k);
    snprintf(fresh, sizeof fresh, "%s.new", path);
    if (!is) {
        errno = 0;
        FILE *to = fopen(fresh, "wb");
        int bad = !to || fwrite(r.body, 1, r.len, to) != r.len;
        if (to) bad |= fclose(to) != 0;
        bad = bad || rename(fresh, path);
        if (bad) is = errno == ENOSPC ? -1 : -2, unlink(fresh);
    }
    free(r.body);
    return is;
}

static int worker(void *arg)
{
    (void)arg;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    SDL_LockMutex(lock);
    for (;;) {
        Film *f = films;
        int k = 0, may = films && loader_may();
        waits = films && !may;
        if (!may || (Sint32)(SDL_GetTicks() - rests_till) < 0) {
            if (films) SDL_CondWaitTimeout(wake, lock, 1000);
            else SDL_CondWait(wake, lock);
            continue;
        }
        for (; f; f = f->next) {
            for (k = 0; k < f->n && f->is[k]; k++) { }
            if (k < f->n) break;
        }
        if (!f) {
            SDL_CondWait(wake, lock);
            continue;
        }
        f->is[k] = 1;
        f->users++;
        SDL_UnlockMutex(lock);
        int is = fetch(f, k);
        SDL_LockMutex(lock);
        f->users--;
        f->is[k] = is ? 0 : 2;
        if (f->gone) {
            if (!f->users) film_free(f);
            continue;
        }
        if (!is) {
            rest = 0;
            if (!--f->left) leave(f);
        } else if (is == -1 || is == 403 || is == 404 || is == 410) {
            stop(f, is < 0 ? 0 : is);
            leave(f);
        } else if ((Sint32)(SDL_GetTicks() - rests_till) >= 0) {
            rest = rest ? rest < 30000 ? rest * 2 : 60000 : 4000;
            rests_till = SDL_GetTicks() + rest;
            say("loader: status %d, rests for %u s", is, rest / 1000);
        }
    }
    return 0;
}

void loader_go(const char *folder)
{
    char path[760];
    if (!lock) {
        lock = SDL_CreateMutex();
        wake = SDL_CreateCond();
        for (int i = 0; i < THREADS; i++) SDL_DetachThread(SDL_CreateThread(worker, "kpuppy-films", NULL));
    }
    loader_drop(folder);
    snprintf(path, sizeof path, "%s/pieces", folder);
    Reply r = http(path, NULL, NULL);
    Film *f = calloc(1, sizeof *f);
    if (!f || r.status != 200 || !r.len) {
        free(f);
        free(r.body);
        return;
    }
    snprintf(f->folder, sizeof f->folder, "%s", folder);
    for (const char *s = r.body; *s; s++) f->n += *s == '\n';
    f->url = calloc((size_t)f->n + 1, sizeof *f->url);
    f->is = calloc((size_t)f->n + 1, 1);
    char *s = f->url[0] = r.body; /* its memory is the film's now */
    for (int k = 0; k < f->n; k++) {
        f->url[k] = strsep(&s, "\n");
        snprintf(path, sizeof path, "%s/%d.ts", folder, k);
        f->is[k] = access(path, R_OK) ? 0 : 2;
        f->left += !f->is[k];
    }
    if (!f->n) free(r.body);
    if (!f->left) {
        film_free(f);
        return;
    }
    SDL_LockMutex(lock);
    Film **end = &films;
    while (*end) end = &(*end)->next;
    *end = f;
    loader_busy(1);
    SDL_CondBroadcast(wake);
    SDL_UnlockMutex(lock);
}

/* (a piece that's on its way may still come once the folder is gone, and then can't be written) */
void loader_drop(const char *folder)
{
    if (!lock) return;
    SDL_LockMutex(lock);
    for (Film *f = films, *next; f; f = next) {
        next = f->next;
        if (!strcmp(f->folder, folder)) leave(f);
    }
    SDL_UnlockMutex(lock);
}

int loader_waits(void) { return waits; }

long long loader_room(const char *folder)
{
    struct statvfs s;
    return statvfs(folder, &s) ? 0 : (long long)s.f_bavail * (long long)s.f_frsize;
}
