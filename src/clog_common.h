/* clog_common.h — private, both backends' (a header: builds may name one) */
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
/* Backend: 0 or -1, setting clog_cfg.torn if part of a line is out */
static int clog_port_open(const char *app_name);
static unsigned long clog_port_ms(void);
static int clog_port_put(const char *line, int len, int how);
static int clog_port_drain(void);
static void clog_port_close(void);
#define CLOG_RUN_MARK "%s--- new run: %.31s ---" CLOG_EOL /* %s: ending or "" */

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

/* n in decimal, ending before end: returns where it starts */
static char *clog_digits(char *end, unsigned long n)
{
    do {        /* 16 bits a 68000 divides itself, sooner than the library 32 */
        unsigned long tenth = n < 0x10000UL
            ? (unsigned long)((unsigned short)n / 10u) : n / 10UL;
        *--end = (char)('0' + (n - tenth * 10UL));
        n = tenth;
    } while (n != 0);
    return end;
}

/* "stamp[%8lu][TAG] ", tag being "][TAG] ".  No NUL: returns how many. */
static int clog_prefix(char *to, unsigned long ms, const char *tag)
{
    char digits[DIGITS];                /* a 64-bit long's */
    char *d = digits + sizeof(digits), *p = to;
    const char *s;
    for (s = clog_stamp; *s != '\0' && p < to + STAMP_MAX; s++)
        *p++ = *s;
    d = clog_digits(d, ms);
    while (d > digits + sizeof(digits) - 8)
        *--d = ' ';
    *p++ = '[';
    memcpy(p, d, (size_t)(digits + sizeof(digits) - d));
    p += digits + sizeof(digits) - d;
    memcpy(p, tag, TAG_LEN);
    return (int)(p + TAG_LEN - to);
}

/* Own buffer: a sink that shuts the log down still reads the line's.  It takes
   an ending, the prefix, the words and the count's 11 */
static void clog_report_lost(unsigned long ms)
{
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
    clog_shutdown();            /* does nothing with no log open */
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

/* Copies up to the end of *from, or to stop, while there is room */
static char *clog_copy(char *p, const char *end, const char **from, char stop)
{
    const char *s = *from;
    while (p < end && *s != '\0' && *s != stop)
        *p++ = *s++;
    *from = s;
    return p;
}

/* %s %d %u %ld %lu by hand, the rest by vsnprintf.  Inlined, costs drops. */
#if defined(__GNUC__) && __GNUC__ >= 3
__attribute__((__noinline__))
#endif  /* flat: NOLINTNEXTLINE(readability-function-cognitive-complexity) */
static char *clog_format(char *p, const char *end, const char *fmt, va_list ap)
{
    char digits[DIGITS + 2], *num = digits + sizeof(digits) - 1;  /* sign, NUL */
    const char *s;
    *num = '\0';
    while ((p = clog_copy(p, end, &fmt, '%')) < end && *fmt != '\0') {
        int wide = fmt[1] == 'l';
        if (fmt[1] == 's') {
            s = va_arg(ap, const char *);
            s = s != NULL ? s : "(null)";   /* as the libraries show it */
        } else if (fmt[1 + wide] == 'd') {      /* mull-ignore: cxx_add_to_sub */
            long v = wide ? va_arg(ap, long) : va_arg(ap, int);
            char *d = clog_digits(num, v < 0 ?  /* mull-ignore: cxx_lt_to_le */
                    0UL - (unsigned long)v : (unsigned long)v);
            if (v < 0)
                *--d = '-';
            s = d;
        } else if (fmt[1 + wide] == 'u') {      /* mull-ignore: cxx_add_to_sub */
            s = clog_digits(num, wide ? va_arg(ap, unsigned long)
                                      : va_arg(ap, unsigned));
        } else {
            int rest = vsnprintf(p, (size_t)(end - p) + 1, fmt, ap);
            if (rest > 0)                       /* mull-ignore: cxx_gt_to_ge */
                p += rest < end - p ? rest : end - p;  /* mull-ignore: cxx_lt_to_le, same */
            return p;
        }
        fmt += 2 + wide;
        p = clog_copy(p, end, &s, '\0');
    }
    return p;
}

static int clog_body(char *to, int room, const char *fmt, va_list ap)
{
    const char *end = to + room - 1;
    char *p = clog_copy(to, end, &fmt, '%');
    if (*fmt == '%' && p < end)             /* mull-ignore: cxx_lt_to_le */
        p = clog_format(p, end, fmt, ap);
    return (int)(p - to);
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
