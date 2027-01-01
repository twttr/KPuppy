/* HTTPS requests on worker threads. A finished one is taken by the main thread with net_poll(). */
#ifndef KP_NET_H
#define KP_NET_H
#include <SDL.h>
#include <stddef.h>

typedef struct {
    int status; /* 0: no answer */
    char *body; /* NUL-terminated, malloc'd */
    size_t len;
    struct Part *part; /* http_part's; else NULL */
} Reply;

/* Blocking. post NULL: GET; a form, or JSON when it begins with a brace. bearer may be NULL. A url that's a path: the file on the disk (404: there's none). */
Reply http(const char *url, const char *post, const char *bearer);
void net_beside(const char *playlist, const char *name, size_t n, char *out, size_t cap); /* the address a playlist names, whole */
Reply http_piece(const char *url, int n); /* only the first n bytes of a file: status 200, or a mistake's */

/* A part of a file, as it comes: into `to`, which has room for `cap` bytes and one more. came() is told each time how much is there, and gives 0 to break off. */
typedef struct Part {
    char *to;
    size_t cap;
    long long from, whole; /* whole: the file's length, once the server has told it */
    int (*came)(struct Part *p, size_t len);
    void *of;
} Part;
/* The status, 200 if the server gave what was asked for; 0: not all of it came; -1: it gives whole files only. */
int http_part(const char *url, Part *p);
void net_leave(void); /* a thread that isn't net.c's own closes its connections before it ends */

typedef struct Result {
    int tag, a, b;   /* the caller's own */
    int status;
    char *body;      /* job_api */
    unsigned char *rgba; /* job_image */
    int w, h;
    const struct Cinema *from; /* the one the app was at */
    struct Result *next;
} Result;
typedef struct Cinema Cinema;

extern Uint32 net_event; /* pushed when a result is ready */

void net_start(const char *ca_file);
/* Set before net_start(): called on the worker with each picture once it's decoded. */
extern void (*net_decoded)(Result *r);
/* An API call of the cinema the app is at, with its token; post as http() takes it. */
void job_api(const char *path, const char *post, int tag, int a, int b);
/* Jobs added between net_hold(1) and net_hold(0) are begun only after it, so that the last asked does go first. Not for long. */
void net_hold(int on);
/* Any blocking work: fn fills r. about: a word for it, in r->body; may be NULL. */
void job_call(void (*fn)(Result *r), const char *about, int tag, int b);
/* Why a stream may not play: fetches the playlist at r->body, one of those it names and a piece of the film. status: of the last one
 * fetched; the log has the rest. */
void stream_look(Result *r);
int stream_status(const char *url); /* the same, blocking */
/* A picture, shrunk to cover fit_w x fit_h. rank: the lower goes first; 1 the screen's own, 2 and on its distance from the focus. */
void job_image(const char *url, int tag, int a, int b, int fit_w, int fit_h, int rank);
/* Takes a job back. 0: a worker has it already, or it's done. */
int job_drop(int tag, int a, int b);
/* A file from anywhere, without the token. */
void job_file(const char *url, int tag, int a, int b);
Result *net_poll(void);
void result_free(Result *r);
#include <sys/socket.h>
#ifndef MSG_NOSIGNAL /* Apple's systems have only the one of late, and never the other: SIGPIPE is ignored (net_start), and nothing is ever run from here */
#define MSG_NOSIGNAL 0
#endif
#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC 0
#endif
#endif
