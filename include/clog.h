/* clog.h — Minimal C89 logging to a file (Classic Mac) or stdio (POSIX);
 * docs/usage.md has the detail. */

#ifndef CLOG_H
#define CLOG_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CLOG_LVL_ERR   = 1,                 /* the lower, the more severe */
    CLOG_LVL_WARN  = 2,
    CLOG_LVL_INFO  = 3,
    CLOG_LVL_DEBUG = 4,
    CLOG_LVL_DBG   = CLOG_LVL_DEBUG     /* older name, same level */
} ClogLevel;

/* Flush modes for clog_set_flush() */
#define CLOG_FLUSH_NONE   0  /* No flush after write (fastest, default) */
#define CLOG_FLUSH_ALL    1  /* Flush to disk after every write */
#define CLOG_FLUSH_ERRORS 2  /* Flush to disk for ERR and WARN only */

/* Drops lines less severe than level.  Returns 0, or -1 if the file cannot be
 * opened or set up: check, as log calls then do nothing.  Shuts down an open
 * log first, even if app_name is NULL (-1).  Replaces the last log.
 * Classic Mac: default "<app_name> Log"; a file not TEXT is refused. */
int         clog_init(const char *app_name, ClogLevel level);
/* Closes the file: call before you quit.  On POSIX, stderr says if its end may
 * be missing; a Classic Mac cannot. */
void        clog_shutdown(void);

/* Call before clog_init: while a log is open they return -1, as clog_set_flush
 * does for an unknown mode.  clog_set_file keeps the pointer, which must stay
 * valid for every later clog_init; NULL is the default (POSIX: stderr). */
int         clog_set_file(const char *filename);
int         clog_set_append(int enable);  /* 1: keep the log, add a run mark */
int         clog_set_flush(int mode);

/* Change the level while running: 0, or -1 and no effect before clog_init */
int         clog_set_level(ClogLevel level);

/* Network sink: fn gets each logged line, without its ending, before the file
 * does (run mark and lost-line reports are not sent).  msg, len long and NUL
 * terminated, is valid during the call.  Log calls inside fn are dropped; after
 * clog_shutdown or clog_init inside it, the line is not written.  NULL removes
 * fn, which clog_shutdown does not: do so before its socket or data goes away. */
typedef void (*ClogNetworkSink)(const char *msg, int len, void *user_data);
void        clog_set_network_sink(ClogNetworkSink fn, void *user_data);

/* Text before each line but the run mark, to sort logs together: at most 31
 * characters, read at every line, so keep it valid.  NULL removes it. */
void        clog_set_stamp(const char *stamp);

/* NOT interrupt-safe: never log from a MacTCP ASR or an Open Transport
 * notifier.  Single thread only.  A call before clog_init is dropped.  The line
 * ending is added.  A line, stamp and prefix included, is cut with no mark at
 * 255 (POSIX) or 383 (Classic Mac).  A line whose write or requested flush
 * fails counts as lost; a later "clog: lines lost: N" says how many. */
void        clog_write(ClogLevel level, const char *fmt, ...)
#if defined(__GNUC__)
                __attribute__((__format__(__printf__, 2, 3)))
#endif
                ;

/* CLOG_STRIP (which wins) empties all four macros, CLOG_MIN_LEVEL=N those less
 * severe than N.  They are variadic: quiet -pedantic, on GCC 3.0 to 4.5 (no
 * push and pop) by making this a system header. */
#if defined(__clang__) || (defined(__GNUC__) && \
    (__GNUC__ > 4 || (__GNUC__ == 4 && __GNUC_MINOR__ >= 6)))
#define CLOG_HAS_DIAG_PUSH
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wvariadic-macros"
#elif defined(__GNUC__) && __GNUC__ >= 3
#pragma GCC system_header
#endif

/* The preprocessor reads an enum name as 0, which would remove every call */
#if !defined(CLOG_STRIP) && defined(CLOG_MIN_LEVEL)
#if CLOG_MIN_LEVEL < 1 || CLOG_MIN_LEVEL > 4
#error "CLOG_MIN_LEVEL must be a number from 1 to 4 (CLOG_STRIP removes all)"
#endif
#endif
#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 1)
#define CLOG_ERR(...)   clog_write(CLOG_LVL_ERR, __VA_ARGS__)
#else
#define CLOG_ERR(...)   ((void)0)
#endif
#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 2)
#define CLOG_WARN(...)  clog_write(CLOG_LVL_WARN, __VA_ARGS__)
#else
#define CLOG_WARN(...)  ((void)0)
#endif
#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 3)
#define CLOG_INFO(...)  clog_write(CLOG_LVL_INFO, __VA_ARGS__)
#else
#define CLOG_INFO(...)  ((void)0)
#endif
#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 4)
#define CLOG_DEBUG(...) clog_write(CLOG_LVL_DEBUG, __VA_ARGS__)
#else
#define CLOG_DEBUG(...) ((void)0)
#endif

#ifdef CLOG_HAS_DIAG_PUSH
#pragma GCC diagnostic pop
#undef CLOG_HAS_DIAG_PUSH
#endif

#ifdef __cplusplus
}
#endif

#endif /* CLOG_H */
