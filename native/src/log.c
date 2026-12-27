#include "log.h"
#include "platform.h"
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static char lines[LOG_LINES][200];
static int count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void say(const char *fmt, ...)
{
    static int fd = -2;
    static struct timespec t0;
    char text[480], out[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&lock);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (fd == -2) {
        t0 = t;
        char path[300];
        snprintf(path, sizeof path, "%s/" KPUPPY_ID ".log", platform_tmp ? platform_tmp : "");
        fd = platform_tmp ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600) : -1;
    }
    double s = (double)(t.tv_sec - t0.tv_sec) + (double)(t.tv_nsec - t0.tv_nsec) / 1e9;
    int n = snprintf(out, sizeof out, "%.2f %s\n", s, text);
    if (n > (int)sizeof out - 1) n = sizeof out - 1;
    if (fd >= 0 && write(fd, out, (size_t)n) < 0) { /* the disk is full: the screen still has it */ }
    fputs(out, stderr);
    platform_log(text);
    snprintf(lines[count++ % LOG_LINES], sizeof lines[0], "%.1f %.180s", s, text);
    pthread_mutex_unlock(&lock);
}

int log_line(int i, char *out, int cap)
{
    pthread_mutex_lock(&lock);
    int have = count < LOG_LINES ? count : LOG_LINES, ok = i < have;
    if (ok) snprintf(out, (size_t)cap, "%s", lines[(count - have + i) % LOG_LINES]);
    pthread_mutex_unlock(&lock);
    return ok;
}
