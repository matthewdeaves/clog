/*
 * clog.h — Minimal C89 logging library.  One header, two implementations:
 * clog_posix.c (stdio) and clog_mac.c (Classic Mac File Manager).
 *
 * Compile-time control:
 *   -DCLOG_STRIP          Remove the CLOG_ macros' calls, not clog_init:
 *                         guard it with #ifndef CLOG_STRIP to make no file
 *   -DCLOG_MIN_LEVEL=N    Keep only levels <= N: a number from 1 to 4
 */

#ifndef CLOG_H
#define CLOG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Log severity levels (lower value = higher severity) */
typedef enum {
    CLOG_LVL_ERR   = 1,
    CLOG_LVL_WARN  = 2,
    CLOG_LVL_INFO  = 3,
    CLOG_LVL_DEBUG = 4,
    CLOG_LVL_DBG   = CLOG_LVL_DEBUG     /* older name, same level */
} ClogLevel;

/* Flush modes for clog_set_flush() */
#define CLOG_FLUSH_NONE   0  /* No flush after write (fastest, default) */
#define CLOG_FLUSH_ALL    1  /* Flush to disk after every write */
#define CLOG_FLUSH_ERRORS 2  /* Flush to disk for ERR and WARN only */

/* Lifecycle.
 * clog_init returns 0, or -1 if the file cannot be opened: check it, because
 * after -1 every log call does nothing.  An open log is shut down first, even
 * when app_name is NULL (-1).  The last run's file is replaced unless
 * clog_set_append(1).  The default Classic Mac file is "<app_name> Log" (name
 * cut to 27); an existing file not of type TEXT is refused. */
int         clog_init(const char *app_name, ClogLevel level);
void        clog_shutdown(void);

/* Output control: call before clog_init; afterwards they return -1 and do
 * nothing, as does clog_set_flush for an unknown mode.  clog_set_file keeps
 * the pointer, not a copy: the string must stay valid for every later
 * clog_init (settings survive clog_shutdown). */
int         clog_set_file(const char *filename);
int         clog_set_append(int enable);
int         clog_set_flush(int mode);

/* Change the level while running: returns 0, or -1 and does nothing before
 * clog_init, which sets the level from its own argument. */
int         clog_set_level(ClogLevel level);

/* Network sink: fn gets each line, with no line ending, before it is written
 * to the file.  msg is NUL-terminated, len long, and valid only during the
 * call.  Log calls made inside fn are dropped.  fn may call clog_shutdown
 * (the line is then not written) or clog_init.
 * Set it at any time; NULL removes it.  fn and user_data stay in use after
 * clog_shutdown, for the next log: remove the sink before the socket or data
 * they use goes away. */
typedef void (*ClogNetworkSink)(const char *msg, int len, void *user_data);
void        clog_set_network_sink(ClogNetworkSink fn, void *user_data);

/* Logging.
 * NOT interrupt-safe: never call this, or a CLOG_ macro, from a MacTCP ASR
 * or an Open Transport notifier (the functions the network code calls back at
 * interrupt time).  Set a flag there and log from the main loop.
 * Single thread only.  A call before clog_init is dropped.  The line ending
 * is added for you.
 * A line, prefix included, is cut without any mark at 255 characters (POSIX)
 * or 383 (Classic Mac); the prefix is usually 16 of them.
 * A line whose write (full disk) or requested flush fails is counted as lost,
 * though after a failed flush it may be in the file after all; a later
 * "clog: lines lost: N" line says how many.  On POSIX without flushing, stdio
 * buffers lines, so the count can be low. */
void        clog_write(ClogLevel level, const char *fmt, ...)
#if defined(__GNUC__)
                __attribute__((format(printf, 2, 3)))
#endif
                ;

/* Convenience macros.  CLOG_STRIP (which wins) makes all four ((void)0);
 * CLOG_MIN_LEVEL=N does so for the levels above N. */

/* They need C99 or GNU variadic macros: quiet the -pedantic warning.  GCC 3.0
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
#define CLOG_ERR(fmt, ...)   clog_write(CLOG_LVL_ERR, fmt, ##__VA_ARGS__)
#else
#define CLOG_ERR(fmt, ...)   ((void)0)
#endif

#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 2)
#define CLOG_WARN(fmt, ...)  clog_write(CLOG_LVL_WARN, fmt, ##__VA_ARGS__)
#else
#define CLOG_WARN(fmt, ...)  ((void)0)
#endif

#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 3)
#define CLOG_INFO(fmt, ...)  clog_write(CLOG_LVL_INFO, fmt, ##__VA_ARGS__)
#else
#define CLOG_INFO(fmt, ...)  ((void)0)
#endif

#if !defined(CLOG_STRIP) && (!defined(CLOG_MIN_LEVEL) || CLOG_MIN_LEVEL >= 4)
#define CLOG_DEBUG(fmt, ...) clog_write(CLOG_LVL_DEBUG, fmt, ##__VA_ARGS__)
#else
#define CLOG_DEBUG(fmt, ...) ((void)0)
#endif

#ifdef CLOG_HAS_DIAG_PUSH
#pragma GCC diagnostic pop
#endif

#ifdef __cplusplus
}
#endif

#endif /* CLOG_H */
