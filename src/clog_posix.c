/*
 * clog_posix.c — POSIX implementation (stdio)
 *
 * Output: fprintf to stderr (default) or file
 * Timestamp: gettimeofday() delta from init
 */

/* POSIX feature test for vsnprintf and gettimeofday.  Darwin declares both
   anyway, and asking for POSIX there hides fsync. */
#ifndef __APPLE__
#define _POSIX_C_SOURCE 200112L
#endif

#include "clog_common.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/time.h>

#define CLOG_BUF_SIZE 256

static struct {
    struct timeval     start_time;
    FILE              *fp;
} clog_state;

int clog_init(const char *app_name, ClogLevel level)
{
    if (clog_cfg.initialized)
        clog_shutdown();

    if (app_name == NULL)
        return -1;

    clog_cfg.min_level = level;

    gettimeofday(&clog_state.start_time, NULL);

    if (clog_cfg.custom_file != NULL) {
        clog_state.fp = fopen(clog_cfg.custom_file,
                              clog_cfg.append ? "a" : "w");
        if (clog_state.fp == NULL)
            return -1;
        if (clog_cfg.append &&
            (fprintf(clog_state.fp, CLOG_RUN_MARK "\n", app_name) < 0 ||
             fflush(clog_state.fp) != 0)) {
            fclose(clog_state.fp);
            clog_state.fp = NULL;
            return -1;
        }
    } else {
        clog_state.fp = stderr;
    }

    clog_cfg.lost = 0;
    clog_cfg.initialized = 1;
    return 0;
}

void clog_shutdown(void)
{
    if (!clog_cfg.initialized)
        return;

    if (clog_state.fp != NULL && clog_state.fp != stderr)
        fclose(clog_state.fp);

    clog_state.fp = NULL;
    clog_cfg.initialized = 0;
}

/* Say how many lines were lost; keep the count if that fails too */
static void report_lost(unsigned long ms)
{
    if (fprintf(clog_state.fp, CLOG_LOST_LINE "\n", ms, clog_cfg.lost) >= 0 &&
        fflush(clog_state.fp) == 0)
        clog_cfg.lost = 0;
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    static char buf[CLOG_BUF_SIZE];
    struct timeval now;
    unsigned long ms;
    int msg_len;
    int failed;

    if (CLOG_SKIP(level))
        return;

    clog_in_write = 1;

    gettimeofday(&now, NULL);
    {
        long sec_delta = now.tv_sec - clog_state.start_time.tv_sec;
        long usec_delta = now.tv_usec - clog_state.start_time.tv_usec;
        if (usec_delta < 0) {
            sec_delta -= 1;
            usec_delta += 1000000;
        }
        ms = (unsigned long)sec_delta * 1000
           + (unsigned long)usec_delta / 1000;
        if (sec_delta < 0)          /* the clock was set back */
            ms = 0;
    }

    CLOG_FORMAT_LINE(buf, CLOG_BUF_SIZE, ms, level, fmt, msg_len);
    /* the sink may have shut the log down */
    if (!clog_cfg.initialized) {
        clog_in_write = 0;
        return;
    }

    if (clog_cfg.lost)
        report_lost(ms);
    failed = fprintf(clog_state.fp, "%s\n", buf) < 0;

    /* fflush pushes stdio buffers to the kernel; fsync forces kernel
     * buffers to disk.  Both are skipped in FLUSH_NONE mode for maximum
     * throughput — stderr is unbuffered by default so it still appears
     * promptly.  FLUSH_ERRORS only flushes for ERR/WARN. */
    if (CLOG_WANTS_FLUSH(level)) {
        if (fflush(clog_state.fp) != 0)
            failed = 1;
        if (clog_state.fp != stderr) {
            fsync(fileno(clog_state.fp));
        }
    }

    if (failed)
        clog_cfg.lost++;
    clog_in_write = 0;
}
