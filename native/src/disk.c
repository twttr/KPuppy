/* See disk.h. */
#include "disk.h"
#include "log.h"

#include <SDL.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { MOST = 32 << 20, ONE = 4 << 20 };

static char dir[560];
static SDL_mutex *lock;
static long long bytes;

static void path_of(const char *key, char *out, size_t cap)
{
    uint64_t h = 14695981039346656037u;
    for (const unsigned char *c = (const unsigned char *)key; *c; c++) h = (h ^ *c) * 1099511628211u;
    snprintf(out, cap, "%s/%016llx", dir, (unsigned long long)h);
}

typedef struct { char name[24]; time_t at; long long size; } Kept;

static int by_age(const void *a, const void *b)
{
    time_t x = ((const Kept *)a)->at, y = ((const Kept *)b)->at;
    return (x > y) - (x < y);
}

/* The files used longest ago go till most bytes are left; counts what stays. */
static void prune(long long most)
{
    Kept *all = NULL;
    int n = 0;
    DIR *d = opendir(dir);
    if (!d) return;
    bytes = 0;
    for (struct dirent *e; (e = readdir(d));) {
        struct stat st;
        if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof all->name || fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode)) continue;
        if (n % 256 == 0) {
            Kept *more = realloc(all, (size_t)(n + 256) * sizeof *all);
            if (!more) break;
            all = more;
        }
        strcpy(all[n].name, e->d_name);
        all[n].at = st.st_mtime;
        bytes += all[n++].size = st.st_size;
    }
    if (n && bytes > most) {
        qsort(all, (size_t)n, sizeof *all, by_age);
        for (int i = 0; i < n && bytes > most; i++) if (!unlinkat(dirfd(d), all[i].name, 0)) bytes -= all[i].size;
    }
    closedir(d);
    free(all);
}

void disk_init(const char *data_dir)
{
    struct stat st;
    lock = SDL_CreateMutex();
    if (!strcmp(data_dir, "/tmp")) return; /* (shared by all apps) */
    snprintf(dir, sizeof dir, "%s/cache", data_dir);
    mkdir(dir, 0700);
    if (lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid()) {
        dir[0] = 0;
        return;
    }
    prune(MOST);
    say("kept from before: %lld KB", bytes / 1024);
}

char *disk_get(const char *key, size_t *len, int days)
{
    char path[600], *body = NULL;
    struct stat st;
    *len = 0;
    if (!dir[0]) return NULL;
    path_of(key, path, sizeof path);
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return NULL;
    time_t now = time(NULL);
    if (!fstat(fd, &st) && st.st_size > 0 && st.st_size <= ONE && now - st.st_mtime < (long long)days * 86400 && (body = malloc((size_t)st.st_size + 1))) {
        size_t n = 0;
        for (ssize_t k; n < (size_t)st.st_size && (k = read(fd, body + n, (size_t)st.st_size - n)) > 0;) n += (size_t)k;
        body[n] = 0;
        *len = n;
        if (n < (size_t)st.st_size) free(body), body = NULL;
    }
    if (body && days == FOR_GOOD && now - st.st_mtime > 86400) futimens(fd, NULL); /* in use, so it stays */
    close(fd);
    return body;
}

int disk_put(const char *key, const char *body, size_t len)
{
    char path[600], fresh[640];
    size_t had;
    if (!dir[0] || !len || len > ONE) return 1;
    path_of(key, path, sizeof path);
    char *old = disk_get(key, &had, FOR_GOOD);
    int same = old && had == len && !memcmp(old, body, len);
    free(old);
    if (same) {
        utimensat(AT_FDCWD, path, NULL, 0); /* it's of now */
        return 0;
    }
    snprintf(fresh, sizeof fresh, "%s.%lx", path, (unsigned long)SDL_ThreadID() & 0xffffff);
    int fd = open(fresh, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return 1;
    /* no fsync: a file cut short by the power is only asked for anew */
    int ok = write(fd, body, len) == (ssize_t)len;
    close(fd);
    if (!ok || rename(fresh, path)) {
        unlink(fresh);
        return 1;
    }
    SDL_LockMutex(lock);
    bytes += (long long)len - (long long)had;
    if (bytes > MOST) prune(MOST / 4 * 3);
    SDL_UnlockMutex(lock);
    return 1;
}

void disk_drop(const char *key)
{
    char path[600];
    path_of(key, path, sizeof path);
    if (dir[0]) unlink(path);
}

void disk_clear(void)
{
    if (!dir[0]) return;
    SDL_LockMutex(lock);
    prune(-1);
    SDL_UnlockMutex(lock);
}
