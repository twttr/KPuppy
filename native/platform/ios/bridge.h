/* Between the C of the app and the views' Swift, which all run on the main thread. */
#ifndef KP_BRIDGE_H
#define KP_BRIDGE_H
#include "app.h"
#include "tell.h"

/* Swift's (Overlay.swift) */
void look_show(const char *json);           /* tell()'s */
void look_picture(int n, const void *image); /* a CGImage, or NULL: it hasn't come */

/* views.m's: a picture is wanted, by a number of its own, and no longer. 0: it's on its way already */
void bridge_want(int n, const char *url, int w, int h);
int bridge_unwant(int n);
#endif
