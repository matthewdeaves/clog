/* clog_posix.c — POSIX: stdio to stderr or a file, ms from gettimeofday() */

/* For vsnprintf, gettimeofday, fsync on old libraries; on Darwin it hides fsync */
#if !defined(__APPLE__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 600
#endif

#define CLOG_BUF_SIZE 256
#define CLOG_EOL "\n"

#include "clog_common.h"
#include <errno.h>
#include <unistd.h>
#include <sys/time.h>

static struct {
    struct timeval     last;            /* the clock when it was last read */
    unsigned long      ms;              /* and the time since clog_init */
    FILE              *fp;
} clog_state;

/* "\n" if the last line was cut.  Only a file with a length is opened. */
static const char *cut_line(FILE *fp, const char *path)
{
    int last = '\n';

    /* some libraries open "a" at the start; glibc, at the end, needs no seek */
    if (fseek(fp, 0L, SEEK_END) == 0 &&  /* mull-ignore: cxx_replace_scalar_call_zr */
        /* so that no pipe or terminal, whose seek succeeds, can block */
        ftell(fp) > 0) {  /* mull-ignore: cxx_gt_to_ge,cxx_replace_scalar_call_nz */
        FILE *in = fopen(path, "r");

        last = 0;       /* mull-ignore: cxx_assign_const, unread: as cut */
        if (in != NULL) {
            if (fseek(in, -1L, SEEK_END) == 0)
                last = getc(in);
            (void)fclose(in);       /* only read from */
        }
    }
    return last == '\n' ? "" : "\n";
}

static int clog_port_open(const char *app_name)
{
    FILE *fp = stderr;

    gettimeofday(&clog_state.last, NULL);
    clog_state.ms = 0;
    if (clog_cfg.custom_file != NULL) {
        fp = fopen(clog_cfg.custom_file, clog_cfg.append ? "a" : "w");
        if (fp == NULL)
            return -1;
        if (clog_cfg.append &&
            (fprintf(fp, CLOG_RUN_MARK,
                     cut_line(fp, clog_cfg.custom_file), app_name) < 0 ||  /* mull-ignore: cxx_lt_to_le, never 0 */
             fflush(fp) != 0)) {
            (void)fclose(fp);       /* already failing */
            return -1;
        }
    }
    clog_state.fp = fp;
    return 0;
}

/* Milliseconds since clog_init, added up: a clock set back costs only one gap */
static unsigned long clog_port_ms(void)
{
    struct timeval now;
    long sec, ms;

    gettimeofday(&now, NULL);
    sec = now.tv_sec - clog_state.last.tv_sec;
    ms = now.tv_usec / 1000 - clog_state.last.tv_usec / 1000;
    clog_state.last = now;
    return clog_state.ms += sec < 0 ? 0 : (unsigned long)sec * 1000 +
        (unsigned long)(sec == 0 && ms < 0 ? 0 : ms);  /* mull-ignore: cxx_lt_to_le, 0 either way */
}

static int clog_port_drain(void)
{
    if (fflush(clog_state.fp) == 0)
        return 0;
    clog_cfg.torn = 1;
    return -1;
}

static int clog_port_put(const char *line, int len, int how)
{
    /* without this, macOS lets nothing more be written after a failure */
    clearerr(clog_state.fp);  /* mull-ignore: cxx_remove_void_call */
    if (fwrite(line, 1, (size_t)len, clog_state.fp) != (size_t)len) {
        clog_cfg.torn = 1;
        return -1;
    }
    /* stdio's buffer to the kernel, then the kernel's to disk */
    if (how == CLOG_PUT_PLAIN)
        return 0;
    if (clog_port_drain() != 0)
        return -1;
    /* a pipe or a terminal cannot be synced: that loses nothing */
    if (how == CLOG_PUT_DISK && clog_state.fp != stderr &&
        fsync(fileno(clog_state.fp)) != 0 &&
        errno != EINVAL && errno != ENOTSUP)
        return -1;
    return 0;
}

static void clog_port_close(void)
{
    /* nothing to return an error with: say it where it can still be seen */
    if (clog_state.fp != stderr &&
        (fclose(clog_state.fp) != 0 || clog_cfg.lost))
        (void)fputs("clog: the end of the log may be missing\n", stderr);
}
