/*
 * clog.h — Minimal C89 logging library
 *
 * One header, two implementations:
 *   clog_posix.c  — stderr/file output via stdio
 *   clog_mac.c    — Classic Mac File Manager output
 *
 * Usage:
 *   clog_init("MyApp", CLOG_LVL_INFO);
 *   CLOG_INFO("Connected to %s", peer_name);
 *   clog_shutdown();
 *
 * Call from one thread, and never from interrupt code (see clog_write).
 *
 * Compile-time control:
 *   -DCLOG_STRIP          Remove all logging (zero overhead)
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
 * after -1 every log call does nothing.  Any log already open is shut down
 * first, even when app_name is NULL (which returns -1).  It replaces the last run's file
 * unless clog_set_append(1) was called.  On a Classic Mac the default file is
 * "<app_name> Log" (app_name cut to 27 characters), and init refuses to open
 * an existing file that is not type TEXT. */
int         clog_init(const char *app_name, ClogLevel level);
void        clog_shutdown(void);

/* Output control: call before clog_init; afterwards they return -1 and do
 * nothing.  clog_set_file keeps the pointer, not a copy, so the string must
 * stay valid for every later clog_init (settings survive clog_shutdown). */
int         clog_set_file(const char *filename);
int         clog_set_append(int enable);
int         clog_set_flush(int mode);

/* Change the level while running: returns 0, or -1 and does nothing before
 * clog_init, which sets the level from its own argument. */
int         clog_set_level(ClogLevel level);

/* Network sink: fn gets each line, with no line ending, before it is written
 * to the file.  msg is NUL-terminated, len long, and valid only during the
 * call.  Log calls made inside fn are dropped.  fn may call clog_shutdown
 * (the line is then not written) or clog_init. */
typedef void (*ClogNetworkSink)(const char *msg, int len, void *user_data);
void        clog_set_network_sink(ClogNetworkSink fn, void *user_data);

/* Logging.
 * NOT interrupt-safe: never call this, or a CLOG_ macro, from a MacTCP ASR
 * or an Open Transport notifier (the functions the network code calls back at
 * interrupt time).  Set a flag there and log from the main loop.
 * Single thread only.
 * A line, prefix included, is cut without any mark at 255 characters (POSIX)
 * or 383 (Classic Mac); the prefix is usually 16 of them.
 * A line the file does not take (full disk) is counted, and a later
 * "clog: lines lost: N" line says how many.  On POSIX without flushing, stdio
 * buffers lines, so the count can be low. */
#if defined(__GNUC__)
void        clog_write(ClogLevel level, const char *fmt, ...)
                __attribute__((format(printf, 2, 3)));
#else
void        clog_write(ClogLevel level, const char *fmt, ...);
#endif

/* The three-letter tag used in a line: "ERR", "WRN", "INF" or "DBG" */
const char *clog_level_name(ClogLevel level);

/*
 * Convenience macros
 *
 * CLOG_STRIP        — all macros expand to ((void)0)
 * CLOG_MIN_LEVEL=N  — macros for levels > N expand to ((void)0)
 * CLOG_STRIP takes precedence over CLOG_MIN_LEVEL.
 * CLOG_DEBUG logs at level CLOG_LVL_DEBUG.
 */

/* The macros are variadic, which C89 lacks: quiet the -pedantic warning */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wvariadic-macros"
#endif

#ifdef CLOG_STRIP

#define CLOG_ERR(fmt, ...)   ((void)0)
#define CLOG_WARN(fmt, ...)  ((void)0)
#define CLOG_INFO(fmt, ...)  ((void)0)
#define CLOG_DEBUG(fmt, ...) ((void)0)

#elif defined(CLOG_MIN_LEVEL)

/* The preprocessor reads an enum name as 0, which would remove every call */
#if CLOG_MIN_LEVEL < 1 || CLOG_MIN_LEVEL > 4
#error "CLOG_MIN_LEVEL must be a number from 1 to 4 (CLOG_STRIP removes all)"
#endif

#define CLOG_ERR(fmt, ...)   clog_write(CLOG_LVL_ERR, fmt, ##__VA_ARGS__)

#if CLOG_MIN_LEVEL >= 2
#define CLOG_WARN(fmt, ...)  clog_write(CLOG_LVL_WARN, fmt, ##__VA_ARGS__)
#else
#define CLOG_WARN(fmt, ...)  ((void)0)
#endif

#if CLOG_MIN_LEVEL >= 3
#define CLOG_INFO(fmt, ...)  clog_write(CLOG_LVL_INFO, fmt, ##__VA_ARGS__)
#else
#define CLOG_INFO(fmt, ...)  ((void)0)
#endif

#if CLOG_MIN_LEVEL >= 4
#define CLOG_DEBUG(fmt, ...) clog_write(CLOG_LVL_DEBUG, fmt, ##__VA_ARGS__)
#else
#define CLOG_DEBUG(fmt, ...) ((void)0)
#endif

#else /* No stripping — all macros active */

#define CLOG_ERR(fmt, ...)   clog_write(CLOG_LVL_ERR, fmt, ##__VA_ARGS__)
#define CLOG_WARN(fmt, ...)  clog_write(CLOG_LVL_WARN, fmt, ##__VA_ARGS__)
#define CLOG_INFO(fmt, ...)  clog_write(CLOG_LVL_INFO, fmt, ##__VA_ARGS__)
#define CLOG_DEBUG(fmt, ...) clog_write(CLOG_LVL_DEBUG, fmt, ##__VA_ARGS__)

#endif /* CLOG_STRIP / CLOG_MIN_LEVEL */

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#ifdef __cplusplus
}
#endif

#endif /* CLOG_H */
