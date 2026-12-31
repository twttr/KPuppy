/* src/ahead.c for test/ahead_test.py: plays the addresses it's given on its input, one at a time, and says where each is to be found. */
#include "ahead.h"
#include "cinema.h"
#include "net.h"
#include <stdio.h>
#include <string.h>

const Cinema *cinema; /* (net.c marks what's asked for with it) */

int main(void)
{
    char url[500];
    net_start("assets/cacert.pem");
    while (fgets(url, sizeof url, stdin)) {
        url[strcspn(url, "\n")] = 0;
        if (*url == '?') printf("%d\n", ahead_till());
        else if (*url) puts(ahead_url(url));
        else ahead_stop(), puts("stopped");
        fflush(stdout);
    }
}
