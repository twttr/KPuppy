/* What the app asks of Android through Java. */
#ifndef KP_ANDROID_H
#define KP_ANDROID_H
/* On the main thread, before the others ask for anything. */
void android_start(void);
/* A picture in RGBA, malloc'd, read at 1/2, 1/4... of its size while it still covers fit_w x fit_h. NULL: it can't be read. */
unsigned char *android_picture(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h);
#endif
