/* clog_common.h — private.  It defines public functions, so one backend
   includes it: a header, so that builds which name one backend keep working. */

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
/* Set while a line is being handled, so that a sink cannot recurse */
static volatile int clog_in_write;

/* Macros, here and below, so that the 68000 pays for no extra call */
#define CLOG_SKIP(level)                                                    \
    (clog_in_write || !clog_cfg.initialized || (level) > clog_cfg.min_level)

#define CLOG_WANTS_FLUSH(level)                                             \
    (clog_cfg.flush_mode == CLOG_FLUSH_ALL ||                               \
     (clog_cfg.flush_mode == CLOG_FLUSH_ERRORS && (level) <= CLOG_LVL_WARN))

/* The three-letter tag in a line */
#define CLOG_TAG(level)                                                     \
    ((level) == CLOG_LVL_ERR  ? "ERR" : (level) == CLOG_LVL_WARN ? "WRN" :  \
     (level) == CLOG_LVL_INFO ? "INF" :                                     \
     (level) == CLOG_LVL_DBG  ? "DBG" : "???")

/* Appending: between runs, after a line ending if the file needs one */
#define CLOG_RUN_MARK "%s--- new run: %.31s ---"

/* Written before the next line once writing works again */
#define CLOG_LOST_LINE "[%8lu][WRN] clog: lines lost: %d"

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

void clog_set_network_sink(ClogNetworkSink fn, void *user_data)
{
    clog_cfg.net_sink = fn;
    clog_cfg.net_sink_data = user_data;
}

/* For clog_write only (it reads the arguments after fmt): build the line in
 * buf, cut to fit, and hand it to the sink before the file write, to survive
 * a crash.  Then check clog_cfg.initialized: the sink may shut down. */
#define CLOG_FORMAT_LINE(buf, size, ms, level, fmt, msg_len)                \
    do {                                                                    \
        va_list ap;                                                         \
        int body_len, avail;                                                \
                                                                            \
        /* at most 28 characters, so it always fits */                      \
        msg_len = snprintf(buf, size, "[%8lu][%s] ", ms,                    \
                           CLOG_TAG(level));                         \
        avail = (size) - msg_len;                                           \
        va_start(ap, fmt);                                                  \
        body_len = vsnprintf(buf + msg_len, (size_t)avail, fmt, ap);        \
        va_end(ap);                                                         \
        if (body_len < 0) body_len = 0;                                     \
        if (body_len >= avail) body_len = avail - 1;                        \
        msg_len += body_len;                                                \
        buf[msg_len] = '\0';                                                \
        if (clog_cfg.net_sink)                                              \
            clog_cfg.net_sink(buf, msg_len, clog_cfg.net_sink_data);        \
    } while (0)

#endif /* CLOG_COMMON_H */
