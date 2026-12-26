/* What the last run had: the cinema's answers and pictures, in files, so that the screen is there before the network answers. */
#ifndef KP_DISK_H
#define KP_DISK_H
#include <stddef.h>

void disk_init(const char *data_dir);
/* What was kept under a key (an address), malloc'd, NUL-terminated; NULL: nothing, or it's older than days (FOR_GOOD: however old). */
enum { FOR_GOOD = 100000 };
char *disk_get(const char *key, size_t *len, int days);
/* 0: just that is there already. */
int disk_put(const char *key, const char *body, size_t len);
void disk_drop(const char *key);
void disk_clear(void);
#endif
