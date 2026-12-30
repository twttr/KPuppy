/* See loader.h: for a system that keeps no films. */
#include "loader.h"

int loader_there(void) { return 0; }
void loader_go(const char *folder) { (void)folder; }
void loader_drop(const char *folder) { (void)folder; }
int loader_waits(void) { return 0; }
long long loader_room(const char *folder) { (void)folder; return 0; }
