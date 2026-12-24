/*
 * test_strip.c -- built once with CLOG_STRIP and once for each
 * CLOG_MIN_LEVEL, and by tests/consumer: a macro above the level must not
 * even evaluate its arguments.
 */

#include "clog.h"

#include <stdio.h>

#ifdef CLOG_STRIP
#define KEPT 0
#elif !defined(CLOG_MIN_LEVEL)
#define KEPT 4            /* nothing set: all four */
#else
#define KEPT CLOG_MIN_LEVEL
#endif

int main(void)
{
    int evaluated = 0;           /* a bit for each level's macro */

    clog_init("StripTest", CLOG_LVL_DBG);
    CLOG_ERR("%d", evaluated |= 1);
    CLOG_WARN("%d", evaluated |= 2);
    CLOG_INFO("%d", evaluated |= 4);
    CLOG_DEBUG("%d", evaluated |= 8);
    clog_shutdown();

    printf("levels kept up to %d, evaluated mask %d\n", KEPT, evaluated);
    return evaluated == (1 << KEPT) - 1 ? 0 : 1;
}
