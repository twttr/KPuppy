/* Fetches a film's pieces into a folder, also while another app is in front. Each system has its own; downloads.h leads it.
 * It takes a folder's "pieces", an address a line, and puts the first there as "0.ts", the next as "1.ts"..., each only once it's whole. What's there
 * already is left. When it can't go on it says why in a file "stopped" and leaves the folder alone till it's told of it again: the server's status
 * (403, 404 or 410: the addresses are too old), or 0: there's no room. All else it tries again by itself, later. */
#ifndef KP_LOADER_H
#define KP_LOADER_H

int loader_there(void);               /* films can be kept here */
void loader_go(const char *folder);   /* also the next time the app is started, if it isn't done */
void loader_drop(const char *folder); /* nothing is put there any more */
int loader_waits(void);               /* there's no network it may use for that */
long long loader_room(const char *folder); /* free bytes */
#define LOADER_SPARE (200LL << 20) /* it leaves so many to the system, and stops: there's no room */

/* What platform/loader.c, which works on threads of the app's own, asks of a system that uses it. */
int loader_may(void);                 /* the network that's there may be used for films */
void loader_busy(int on);             /* there's something to fetch: the app isn't to be stopped */
#endif
