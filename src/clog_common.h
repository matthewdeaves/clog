/* clog_common.h — private: what both backends share.  A header, so that builds
   which name one backend keep working. */

#ifndef CLOG_COMMON_H
#define CLOG_COMMON_H

#include "clog.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static struct {
    ClogLevel         min_level;
    int               initialized;      /* 2: a sink has had a line */
    const char       *custom_file;
    int               append;
    int               flush_mode;
    unsigned          lost;             /* lines the file did not take */
    int               torn;             /* and one may be partly written */
    ClogNetworkSink   net_sink;
    void             *net_sink_data;
} clog_cfg;
static const char *clog_stamp = "";     /* before each line */

/* How far a line must get: handed over, out of the library's buffer, on disk */
enum { CLOG_PUT_PLAIN, CLOG_PUT_CHECK, CLOG_PUT_DISK };
enum { STAMP_MAX = 31, DIGITS = 20, TAG_LEN = 7,       /* of clog_prefix */
       PREFIX_MAX = STAMP_MAX + 1 + DIGITS + TAG_LEN };

/* The backend: open marks a new run and starts the clock.  All that can fail
   return 0 or -1, setting clog_cfg.torn if part of a line is out */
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

static const char tags[CLOG_LVL_DEBUG + 1][8] =
    { "][???] ", "][ERR] ", "][WRN] ", "][INF] ", "][DBG] " };
/* "stamp[%8lu][TAG] " by hand (snprintf cost a 68000 more than the line), tag
   being "][TAG] ".  No NUL: returns how many. */
static int clog_prefix(char *to, unsigned long ms, const char *tag)
{
    char digits[DIGITS];                /* a 64-bit long's */
    char *d = digits + sizeof(digits), *p = to;
    const char *s;

    for (s = clog_stamp; *s != '\0' && p < to + STAMP_MAX; s++)
        *p++ = *s;
    do {
        /* 16 bits a 68000 divides itself, far sooner than the library 32 */
        unsigned long tenth = ms < 0x10000UL
            ? (unsigned long)((unsigned short)ms / 10u) : ms / 10UL;
        *--d = (char)('0' + (ms - tenth * 10UL));
        ms = tenth;
    } while (ms != 0);
    while (d > digits + sizeof(digits) - 8)
        *--d = ' ';
    *p++ = '[';
    memcpy(p, d, (size_t)(digits + sizeof(digits) - d));
    p += digits + sizeof(digits) - d;
    memcpy(p, tag, TAG_LEN);
    return (int)(p + TAG_LEN - to);
}

/* Own buffer: a sink that shuts the log down is still reading the line's */
static void clog_report_lost(unsigned long ms)
{
    /* a line ending, the prefix, the words and the count's 11 */
    char line[1 + PREFIX_MAX + sizeof("clog: lines lost: " CLOG_EOL) + 11];
    int len = 0;

    if (clog_cfg.torn)                  /* end the line that was cut */
        line[len++] = CLOG_EOL[0];
    len += clog_prefix(line + len, ms, tags[CLOG_LVL_WARN]);
    len += snprintf(line + len, sizeof(line) - (size_t)len,  /* mull-ignore: cxx_sub_to_add, fits */
                    "clog: lines lost: %u" CLOG_EOL, clog_cfg.lost);
    if (clog_port_put(line, len, clog_cfg.flush_mode ? CLOG_PUT_DISK
                      : CLOG_PUT_CHECK) == 0)   /* on disk, as a warning is */
        clog_cfg.lost = clog_cfg.torn = 0;
    else if (clog_cfg.torn && clog_port_put(CLOG_EOL, 1, CLOG_PUT_PLAIN) == 0)
        clog_cfg.torn = 0;
}

int clog_init(const char *app_name, ClogLevel level)
{
    if (clog_cfg.initialized)
        clog_shutdown();

    clog_cfg.min_level = level;
    if (app_name == NULL || clog_port_open(app_name) != 0)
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

/* The message, cut to room - 1: returns its length.  The text before the first
   % is copied, as vsnprintf is dear on a 68000, and stays if that fails. */
static int clog_body(char *to, int room, const char *fmt, va_list ap)
{
    const char *s;
    int body, rest;

    for (s = fmt; room > 1 && *s != '\0' && *s != '%'; s++, room--)
        *to++ = *s;
    body = (int)(s - fmt);
    if (*s != '%' || room <= 1)
        return body;
    rest = vsnprintf(to, (size_t)room, s, ap);
    return rest < 0 ? body : body + (rest < room ? rest : room - 1);  /* mull-ignore: cxx_lt_to_le, same */
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    static int in_write;        /* so that a sink cannot recurse */
    static char buf[CLOG_BUF_SIZE];
    unsigned long ms;
    va_list ap;
    int len, how;

    if (level > clog_cfg.min_level || !clog_cfg.initialized || in_write || !fmt)
        return;
    in_write = 1;
    ms = clog_port_ms();
    /* the prefix is at most PREFIX_MAX, so it always fits */
    len = clog_prefix(buf, ms,
                      tags[(unsigned)level <= CLOG_LVL_DEBUG ? level : 0]);
    va_start(ap, fmt);
    len += clog_body(buf + len, (int)sizeof(buf) - len, fmt, ap);
    va_end(ap);
    buf[len] = '\0';

    /* the sink comes before the file write, to survive a crash */
    if (clog_cfg.net_sink) {
        clog_cfg.initialized = 2;       /* a shutdown or an init changes it */
        clog_cfg.net_sink(buf, len, clog_cfg.net_sink_data);
        if (clog_cfg.initialized != 2) {    /* the line's run is over */
            in_write = 0;
            return;
        }
    }
    how = clog_cfg.flush_mode == CLOG_FLUSH_ALL ||
          (clog_cfg.flush_mode == CLOG_FLUSH_ERRORS &&
           level <= CLOG_LVL_WARN) ? CLOG_PUT_DISK : CLOG_PUT_PLAIN;
    if (clog_cfg.lost)
        clog_report_lost(ms);
    buf[len++] = CLOG_EOL[0];           /* where the NUL was */
    if (clog_port_put(buf, len, how) != 0)
        clog_cfg.lost++;
    in_write = 0;
}

#endif /* CLOG_COMMON_H */
