/*
 * test_strip.c -- built once with CLOG_STRIP and once for each
 * CLOG_MIN_LEVEL: a macro above the level must not even evaluate its
 * arguments.
 */

#include "clog.h"

#include <stdio.h>

#ifdef CLOG_STRIP
#define KEPT 0
#else
#define KEPT CLOG_MIN_LEVEL
#endif

int main(void)
{
    int evaluated = 0;

    clog_init("StripTest", CLOG_LVL_DBG);
    CLOG_ERR("%d", ++evaluated);
    CLOG_WARN("%d", ++evaluated);
    CLOG_INFO("%d", ++evaluated);
    CLOG_DEBUG("%d", ++evaluated);
    clog_shutdown();

    printf("%d of %d arguments evaluated\n", evaluated, KEPT);
    return evaluated == KEPT ? 0 : 1;
}
