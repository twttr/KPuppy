/* One sign-in for all of somebody's devices. What the cinemas gave to sign in with is kept encrypted on a server (server/worker.js), which
 * has neither the key nor a way to get it: the key is made on the first device and goes to another one under a code of 8 digits, good
 * once and for 5 minutes. Nothing is on the server till the first code is asked for. All but shared_there(), shared_on() and shared_off() block, on a worker. */
#ifndef KP_SHARED_H
#define KP_SHARED_H
#include "net.h"

void shared_init(const char *data_dir);
int shared_there(void); /* the app knows a server */
int shared_on(void);
void shared_off(void);  /* on this device alone; before its cinemas' sign_out() */

int shared_newer(const Cinema *c);  /* 1: another device had a newer sign-in, and now it's here too */
void shared_tell(const Cinema *c);  /* this one's is new: the others are to have it */

/* For job_call(). */
void shared_refresh(Result *r); /* both cinemas'; status 200: one was newer; 410: another device has deleted it all, and both are signed out here */
void shared_begin(Result *r);   /* status 200: the code for another device is in body; 410: as above */
void shared_remove(Result *r);  /* off the server and off the other devices, which sign out as they learn of it; this one stays signed in. 200: done; 0: no answer */
void shared_meet(Result *r);    /* after it, again and again. 202: nobody came yet; 200: the other device is in; 403: with a wrong code; 410: too late; 0: no answer */
void shared_join(Result *r);    /* with the code in body. 200: signed in; 404: there's no such code; 403: it's wrong; 0: no answer */
#endif
