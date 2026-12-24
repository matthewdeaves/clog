/*
 * clog.h — Minimal C89 logging: clog_posix.c (stdio) or clog_mac.c (Classic
 * Mac File Manager).  -DCLOG_STRIP removes the CLOG_ macros' calls, not
 * clog_init (guard it with #ifndef CLOG_STRIP to make no file), and
 * -DCLOG_MIN_LEVEL=N keeps only levels <= N, a number from 1 to 4.
 */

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

/* Returns 0, or -1 if the file cannot be opened or set up: check, as then every
 * log call does nothing.  An open log is shut down first, even when app_name
 * is NULL (-1).  The last run's file is replaced unless clog_set_append(1):
 * then a run starts with the mark "--- new run: <app_name> ---" on its own line
 * (after an empty one if a POSIX file may be written but not read).
 * The Classic Mac default is "<app_name> Log" (name cut to 27); an existing
 * file not of type TEXT is refused. */
int         clog_init(const char *app_name, ClogLevel level);
/* Tries once more to report lost lines.  If a named POSIX file still lacks
 * them, or cannot be closed, stderr says so; a Mac shows nothing. */
void        clog_shutdown(void);

/* Output control: call before clog_init; afterwards they return -1, as does
 * clog_set_flush for an unknown mode.  clog_set_file keeps the pointer, not a
 * copy: it must stay valid for every later clog_init.  NULL returns to the
 * default file (POSIX: stderr). */
int         clog_set_file(const char *filename);
int         clog_set_append(int enable);
int         clog_set_flush(int mode);

/* Change the level while running: 0, or -1 and no effect before clog_init */
int         clog_set_level(ClogLevel level);

/* Network sink: fn gets each logged line, without a line ending, before it is
 * written to the file; the run mark and lost-line reports go to the file only.
 * msg is NUL-terminated, len long, and valid only during the call.  Log calls
 * made inside fn are dropped; it may call clog_shutdown (the line is then not
 * written) or clog_init.  NULL removes it.  It outlives clog_shutdown: remove
 * it before the socket or data it uses goes away. */
typedef void (*ClogNetworkSink)(const char *msg, int len, void *user_data);
void        clog_set_network_sink(ClogNetworkSink fn, void *user_data);

/* Text before each line but the run mark, say a shared time and the machine's
 * name, to sort several logs together: at most 31 characters.  It is read at
 * every line, so keep it valid; change it as you like.  NULL removes it. */
void        clog_set_stamp(const char *stamp);

/* NOT interrupt-safe: never call this, or a CLOG_ macro, from a MacTCP ASR or
 * an Open Transport notifier (which run at interrupt time).  Set a flag there
 * and log from the main loop.  Single thread only.  A call before clog_init is
 * dropped.  The line ending is added.  A line, stamp and prefix
 * (usually 16 characters) included, is cut without any mark at 255 (POSIX) or 383 (Classic Mac).
 * A line whose write (full disk) or requested flush fails is counted as lost,
 * though it may still reach the file; a later "clog: lines lost: N" line says
 * how many.  On POSIX without flushing, stdio buffers, so N can be low. */
void        clog_write(ClogLevel level, const char *fmt, ...)
#if defined(__GNUC__)
                __attribute__((__format__(__printf__, 2, 3)))
#endif
                ;

/* Convenience macros.  CLOG_STRIP (which wins) makes all four ((void)0);
 * CLOG_MIN_LEVEL=N does so for the levels above N.
 * They need C99 or GNU variadic macros: quiet the -pedantic warning.  GCC 3.0
 * to 4.5 cannot push and pop it, so there this header is a system header. */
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
