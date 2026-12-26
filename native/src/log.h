/* The app's log: /tmp/<the app's id>.log (every app has the same /tmp), and the last lines for the screen (on the remote: the yellow button, or 0). */
#ifndef KP_LOG_H
#define KP_LOG_H
#define LOG_LINES 24
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* The i-th of the last lines, oldest first, copied to out. 0 when there's none. */
int log_line(int i, char *out, int cap);
#endif
