/* clog.h — C89 logging to a file (Classic Mac) or stdio; see docs/usage.md */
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
#define CLOG_FLUSH_NONE   0  /* No flush after write (fastest, default) */
#define CLOG_FLUSH_ALL    1  /* Flush to disk after every write */
#define CLOG_FLUSH_ERRORS 2  /* Flush to disk for ERR and WARN only */

/* Drops lines less severe than level.  -1: the file cannot be opened or set up
 * (check: log calls then do nothing) or app_name is NULL; an open log is shut
 * anyway.  Replaces the last log.  Mac: "<app_name> Log"; non-TEXT refused. */
int         clog_init(const char *app_name, ClogLevel level);
/* Call before you quit.  POSIX: stderr says if the file's end may be missing */
void        clog_shutdown(void);

/* -1 with a log open, or for an unknown flush mode.  The filename is not copied:
 * keep it valid for every later clog_init.  NULL: default (POSIX: stderr). */
int         clog_set_file(const char *filename);
int         clog_set_append(int enable);  /* 1: keep the log, add a run mark */
int         clog_set_flush(int mode);
int         clog_set_level(ClogLevel level);  /* -1 before clog_init */
/* Network sink: fn gets each line (not run marks or lost reports), no ending,
 * before the file does; msg, NUL ended, lasts for the call.  Log calls in fn are
 * dropped, as is the line if fn shuts down.  fn must return (no longjmp or
 * throw).  clog_shutdown keeps fn: set NULL before its data goes. */
typedef void (*ClogNetworkSink)(const char *msg, int len, void *user_data);
void        clog_set_network_sink(ClogNetworkSink fn, void *user_data);
/* Text before each line but the run mark: at most 31 characters, read at every
 * line, so keep it valid.  NULL removes it. */
void        clog_set_stamp(const char *stamp);

/* NOT interrupt-safe (no MacTCP ASR or Open Transport notifier), one thread.
 * Dropped before clog_init.  The line ending is added.  A line, prefix and all,
 * is cut, with no mark, at 255 characters (POSIX) or 383 (Classic Mac).  One
 * whose write or flush fails is lost: a later "clog: lines lost: N" counts. */
void        clog_write(ClogLevel level, const char *fmt, ...)
#if defined(__GNUC__)
                __attribute__((__format__(__printf__, 2, 3)))
#endif
                ;
/* CLOG_STRIP (which wins) empties all four macros, CLOG_MIN_LEVEL=N those less
 * severe than N.  Variadic: quiet -pedantic (GCC 3.0 to 4.5: a system header) */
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
