/* clog_common.h — private: the settings, the public functions and the five
   calls a backend gives them.  One backend includes it, after defining
   CLOG_BUF_SIZE and CLOG_EOL: a header, so that builds which name one
   backend keep working. */

#ifndef CLOG_COMMON_H
#define CLOG_COMMON_H

#include "clog.h"

#include <stdarg.h>
#include <stdio.h>

static struct {
    ClogLevel         min_level;
    int               initialized;
    const char       *custom_file;
    int               append;
    int               flush_mode;
    int               lost;             /* lines the file did not take */
    int               torn;             /* and one may be partly written */
    ClogNetworkSink   net_sink;
    void             *net_sink_data;
} clog_cfg;

static const char *clog_stamp = "";     /* before each line */

/* How far a put line must get: handed over, known to have left the library's
   buffer, or on disk */
enum { CLOG_PUT_PLAIN, CLOG_PUT_CHECK, CLOG_PUT_DISK };

/* The backend.  port_open opens the log, marks a new run and starts the
   clock: 0, or -1 with nothing left open.  port_put appends len bytes: 0, or
   -1 if the line is lost, setting clog_cfg.torn if part may be out.
   port_drain hands over what is buffered, the same way. */
static int clog_port_open(const char *app_name);
static unsigned long clog_port_ms(void);
static int clog_port_put(const char *line, int len, int how);
static int clog_port_drain(void);
static void clog_port_close(void);

/* Appending: between runs, after a line ending if the file needs one */
#define CLOG_RUN_MARK "%s--- new run: %.31s ---" CLOG_EOL

int clog_set_append(int enable)
{
    if (clog_cfg.initialized)
        return -1;
    clog_cfg.append = enable;
    return 0;
}

int clog_set_level(ClogLevel level)
{
    if (!clog_cfg.initialized)
        return -1;
    clog_cfg.min_level = level;
    return 0;
}

int clog_set_file(const char *filename)
{
    if (clog_cfg.initialized)
        return -1;
    clog_cfg.custom_file = filename;
    return 0;
}

int clog_set_flush(int mode)
{
    if (clog_cfg.initialized ||
        mode < CLOG_FLUSH_NONE || mode > CLOG_FLUSH_ERRORS)
        return -1;
    clog_cfg.flush_mode = mode;
    return 0;
}

void clog_set_stamp(const char *stamp)
{
    clog_stamp = stamp != NULL ? stamp : "";
}

void clog_set_network_sink(ClogNetworkSink fn, void *user_data)
{
    clog_cfg.net_sink = fn;
    clog_cfg.net_sink_data = user_data;
}

#define CLOG_LOST "][WRN] clog: lines lost: "

/* Said before the next line once writing works again.  Its own buffer: a sink
   that shuts the log down is still reading the line's. */
static void clog_report_lost(unsigned long ms)
{
    /* the longest: stamp, 20 digits of a long, 11 of an int, the NUL */
    char line[sizeof(CLOG_EOL "[" CLOG_LOST CLOG_EOL) + 31 + 20 + 11];
    int len;

    len = snprintf(line, sizeof(line),
                   "%s%.31s[%8lu" CLOG_LOST "%d" CLOG_EOL,
                   clog_cfg.torn ? CLOG_EOL : "", clog_stamp,
                   ms, clog_cfg.lost);
    if (clog_port_put(line, len, CLOG_PUT_CHECK) == 0)
        clog_cfg.lost = clog_cfg.torn = 0;
}

int clog_init(const char *app_name, ClogLevel level)
{
    if (clog_cfg.initialized)
        clog_shutdown();

    if (app_name == NULL)
        return -1;

    clog_cfg.min_level = level;
    if (clog_port_open(app_name) != 0)
        return -1;
    clog_cfg.lost = clog_cfg.torn = 0;
    clog_cfg.initialized = 1;
    return 0;
}

void clog_shutdown(void)
{
    if (!clog_cfg.initialized)
        return;

    /* a full disk may show only as a buffer is written */
    /* cppcheck-suppress knownConditionTrueFalse ; the Mac has no drain */
    if (clog_port_drain() != 0)
        clog_cfg.lost++;
    if (clog_cfg.lost)
        clog_report_lost(clog_port_ms());
    clog_port_close();
    clog_cfg.initialized = 0;
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    static const char tags[CLOG_LVL_DEBUG + 1][4] =
        { "???", "ERR", "WRN", "INF", "DBG" };
    /* set while a line is being handled, so that a sink cannot recurse */
    static int in_write;
    static char buf[CLOG_BUF_SIZE];
    unsigned long ms;
    va_list ap;
    int len, room, body;

    if (in_write || !clog_cfg.initialized || level > clog_cfg.min_level)
        return;

    in_write = 1;
    ms = clog_port_ms();

    /* the prefix is at most 59 characters, so it always fits */
    len = snprintf(buf, sizeof(buf), "%.31s[%8lu][%s] ", clog_stamp, ms,
                   tags[(unsigned)level <= CLOG_LVL_DEBUG ? level : 0]);
    va_start(ap, fmt);
    room = (int)sizeof(buf) - len;
    body = vsnprintf(buf + len, (size_t)room, fmt, ap);
    va_end(ap);
    if (body >= room)
        body = room - 1;
    if (body > 0)
        len += body;
    buf[len] = '\0';

    /* the sink comes before the file write, to survive a crash */
    if (clog_cfg.net_sink)
        clog_cfg.net_sink(buf, len, clog_cfg.net_sink_data);

    /* and it may have shut the log down */
    if (clog_cfg.initialized) {
        int how;

        if (clog_cfg.lost)
            clog_report_lost(ms);
        buf[len++] = CLOG_EOL[0];       /* where the NUL was */
        how = clog_cfg.flush_mode == CLOG_FLUSH_ALL ||
              (clog_cfg.flush_mode == CLOG_FLUSH_ERRORS &&
               level <= CLOG_LVL_WARN) ? CLOG_PUT_DISK : CLOG_PUT_PLAIN;
        if (clog_port_put(buf, len, how) != 0)
            clog_cfg.lost++;
    }
    in_write = 0;
}

#endif /* CLOG_COMMON_H */
