/* clog_posix.c — POSIX: stdio to stderr or a file, ms from gettimeofday() */

/* For vsnprintf, gettimeofday and fsync on old C libraries.  Darwin declares
   them anyway, and asking for a standard there hides fsync. */
#if !defined(__APPLE__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 600
#endif

#include "clog_common.h"

#include <errno.h>
#include <unistd.h>
#include <sys/time.h>

#define CLOG_BUF_SIZE 256

static struct {
    struct timeval     start_time;
    FILE              *fp;
    int                torn;            /* a lost line may be partly written */
} clog_state;

/* "\n" if a crash or a full disk cut the file's last line.  Only a file with
   a length is opened to read it, so that no pipe or terminal can block. */
static const char *cut_line(FILE *fp, const char *path)
{
    int last = '\n';
    FILE *in;

    if (fseek(fp, 0L, SEEK_END) == 0 && ftell(fp) > 0 &&
        (in = fopen(path, "r")) != NULL) {
        if (fseek(in, -1L, SEEK_END) == 0)
            last = getc(in);
        fclose(in);
    }
    return last == '\n' ? "" : "\n";
}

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
            (fprintf(clog_state.fp, CLOG_RUN_MARK "\n",
                     cut_line(clog_state.fp, clog_cfg.custom_file),
                     app_name) < 0 ||
             fflush(clog_state.fp) != 0)) {
            fclose(clog_state.fp);
            clog_state.fp = NULL;
            return -1;
        }
    } else {
        clog_state.fp = stderr;
    }

    clog_cfg.lost = 0;
    clog_state.torn = 0;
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

/* Say how many lines were lost.  After a failed write it starts a new line:
   stdio cannot say whether part of one got out, so it may be an empty one. */
static void report_lost(unsigned long ms)
{
    if (fprintf(clog_state.fp, "%s" CLOG_LOST_LINE "\n",
                clog_state.torn ? "\n" : "", ms, clog_cfg.lost) >= 0 &&
        fflush(clog_state.fp) == 0) {
        clog_cfg.lost = 0;
        clog_state.torn = 0;
    } else {
        clog_state.torn = 1;
    }
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    static char buf[CLOG_BUF_SIZE];
    struct timeval now;
    long sec_delta, usec_delta;
    unsigned long ms;
    int msg_len;
    int failed;

    if (CLOG_SKIP(level))
        return;

    clog_in_write = 1;

    gettimeofday(&now, NULL);
    sec_delta = now.tv_sec - clog_state.start_time.tv_sec;
    usec_delta = now.tv_usec - clog_state.start_time.tv_usec;
    if (usec_delta < 0) {
        sec_delta -= 1;
        usec_delta += 1000000;
    }
    ms = (unsigned long)sec_delta * 1000 + (unsigned long)usec_delta / 1000;
    if (sec_delta < 0)          /* the clock was set back */
        ms = 0;

    CLOG_FORMAT_LINE(buf, CLOG_BUF_SIZE, ms, level, fmt, msg_len);
    /* the sink may have shut the log down */
    if (!clog_cfg.initialized) {
        clog_in_write = 0;
        return;
    }

    if (clog_cfg.lost)
        report_lost(ms);
    failed = 0;
    if (fprintf(clog_state.fp, "%s\n", buf) < 0)
        failed = clog_state.torn = 1;

    /* stdio's buffer to the kernel, then the kernel's to disk */
    if (CLOG_WANTS_FLUSH(level)) {
        if (fflush(clog_state.fp) != 0)
            failed = clog_state.torn = 1;
        /* a pipe or a terminal cannot be synced: that loses nothing */
        if (clog_state.fp != stderr && fsync(fileno(clog_state.fp)) != 0 &&
            errno != EINVAL && errno != ENOTSUP)
            failed = 1;
    }

    if (failed)
        clog_cfg.lost++;
    clog_in_write = 0;
}
