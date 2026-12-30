/* For the systems on which every screen is drawn. See views.h. */
#include "views.h"

int views_there(void) { return 0; }
int views_beside(void) { return 0; }
void views_show(const Scene *s, int bar, const char *said, int busy) { (void)s; (void)bar; (void)said; (void)busy; }
void views_wait(int ms) { (void)ms; }
void views_take(Result *r) { (void)r; }
