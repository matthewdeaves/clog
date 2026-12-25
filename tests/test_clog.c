/* NOLINTBEGIN(cert-err33-c): a test whose own printing, seeking or removing
   fails shows it in the checks that follow */
/*
 * test_clog.c — Basic tests for clog POSIX implementation
 *
 * Returns 0 on success, 1 on any failure.
 */

/* For SIGXFSZ; Darwin declares it without being asked */
#ifndef __APPLE__
#define _XOPEN_SOURCE 600
#endif

#include "clog.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <sys/stat.h>

static int failures = 0;

/* The library under test calls these (see CMakeLists.txt) */
static int fsyncs = 0;
static int fsync_fd = -1;     /* what was last synced */
static long fsync_len = 0;    /* and how much it held by then */
static int fsync_errno = 0;   /* fsync fails with this */
static int fflush_fails = 0;  /* this many calls report failure */
static int fclose_fails = 0;  /* the next close reports failure */
static int fwrite_fails = 0;  /* the next write takes nothing */
static int ftell_fails = 0;   /* the next ftell reports EOVERFLOW */
static int fopen_r_fails = 0; /* the next fopen to read is refused */
static int vsnprintf_calls = 0;
/* non-zero: the clock stands at this, so that a test's times are its own */
static long fixed_sec = 0;
static long fixed_usec = 0;

/* used under their real names, which the build maps to these */
/* cppcheck-suppress unusedFunction */
int fake_gettimeofday(struct timeval *tv, void *tz);
/* cppcheck-suppress unusedFunction */
int fake_fsync(int fd);
/* cppcheck-suppress unusedFunction */
int fake_fflush(FILE *fp);
/* cppcheck-suppress unusedFunction */
int fake_fclose(FILE *fp);
/* cppcheck-suppress unusedFunction */
size_t fake_fwrite(const void *data, size_t size, size_t n, FILE *fp);
/* cppcheck-suppress unusedFunction */
long fake_ftell(FILE *fp);
/* cppcheck-suppress unusedFunction */
FILE *fake_fopen(const char *path, const char *mode);
/* cppcheck-suppress unusedFunction */
int fake_vsnprintf(char *to, size_t room, const char *fmt, va_list ap);

int fake_gettimeofday(struct timeval *tv, void *tz)
{
    int rc = gettimeofday(tv, NULL);
    (void)tz;
    if (fixed_sec) {
        tv->tv_sec = fixed_sec;
        tv->tv_usec = fixed_usec;
    }
    return rc;
}

int fake_fsync(int fd)
{
    struct stat held;

    fsync_fd = fd;
    fsync_len = fstat(fd, &held) == 0 ? (long)held.st_size : -1;
    fsyncs++;
    if (fsync_errno) {
        errno = fsync_errno;
        if (errno == EINTR)         /* one signal, then it goes through */
            fsync_errno = 0;
        return -1;
    }
    return 0;
}

int fake_fflush(FILE *fp)
{
    int rc = fflush(fp);
    if (fflush_fails) {
        fflush_fails--;
        errno = EIO;
        return EOF;
    }
    return rc;
}

int fake_fclose(FILE *fp)
{
    int rc = fclose(fp);
    if (fclose_fails) {
        fclose_fails = 0;
        errno = EIO;
        return EOF;
    }
    return rc;
}

size_t fake_fwrite(const void *data, size_t size, size_t n, FILE *fp)
{
    if (fwrite_fails) {
        fwrite_fails = 0;
        errno = ENOSPC;
        return 0;
    }
    return fwrite(data, size, n, fp);
}

int fake_vsnprintf(char *to, size_t room, const char *fmt, va_list ap)
{
    vsnprintf_calls++;
    return vsnprintf(to, room, fmt, ap);
}

/* As on a 32-bit system, for a file of 2 GiB or more */
long fake_ftell(FILE *fp)
{
    if (ftell_fails) {
        ftell_fails = 0;
        errno = EOVERFLOW;
        return -1L;
    }
    return ftell(fp);
}

FILE *fake_fopen(const char *path, const char *mode)
{
    if (fopen_r_fails && mode[0] == 'r') {
        fopen_r_fails = 0;
        errno = EACCES;
        return NULL;
    }
    return fopen(path, mode);
}

static void check(int condition, const char *name)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", name);
        failures++;
    } else {
        fprintf(stderr, "PASS: %s\n", name);
    }
}

/* Read entire file into static buffer, return length */
static int read_file(const char *path, char *buf, int bufsize)
{
    FILE *f = fopen(path, "r");
    int n;
    buf[0] = '\0';
    if (f == NULL) return -1;
    n = (int)fread(buf, 1, (size_t)(bufsize - 1), f);
    fclose(f);
    buf[n] = '\0';
    return n;
}

/* How many descriptors are open: it rises if a file is left open */
static int open_fds(void)
{
    int fd, n = 0;

    for (fd = 0; fd < 64; fd++)
        n += fcntl(fd, F_GETFD) != -1;
    return n;
}

/* A second shutdown must not close the descriptor's next owner */
static void test_double_shutdown(void)
{
    FILE *next;
    int ok;

    clog_set_file("test_double.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_shutdown();
    next = fopen("test_double.log", "a");
    clog_shutdown();
    ok = next != NULL && fputs("x", next) >= 0;
    if (next != NULL && fclose(next) != 0)
        ok = 0;
    check(ok, "double shutdown closes nothing more");
    remove("test_double.log");
}

static int early_calls = 0;

static void early_sink(const char *msg, int len, void *user_data)
{
    (void)msg;
    (void)len;
    (void)user_data;
    early_calls++;
}

static void test_write_before_init(void)
{
    clog_set_network_sink(early_sink, NULL);
    CLOG_ERR("dropped");
    check(early_calls == 0 && clog_set_level(CLOG_LVL_ERR) == -1,
          "a line logged before init is dropped");
    clog_set_network_sink(NULL, NULL);
}

static void test_shutdown_before_init(void)
{
    clog_shutdown();
    check(clog_set_file(NULL) == 0, "shutdown before init is a no-op");
}

static void test_set_file_after_init(void)
{
    char buf[2048];
    int len;
    int rc;

    clog_set_file("before_init.log");
    clog_init("TestApp", CLOG_LVL_INFO);

    /* set_file after init should return -1 */
    rc = clog_set_file("after_init.log");
    check(rc == -1, "set_file after init returns -1");
    CLOG_INFO("goes to before_init.log");
    clog_shutdown();

    len = read_file("before_init.log", buf, (int)sizeof(buf));
    check(len > 0, "set_file before init takes effect");
    check(strstr(buf, "goes to before_init.log") != NULL,
          "message in correct file");

    /* after_init.log should not exist */
    {
        FILE *f = fopen("after_init.log", "r");
        check(f == NULL, "set_file after init has no effect");
        if (f != NULL) fclose(f);
    }

    remove("before_init.log");
    remove("after_init.log");
}

static void test_set_file_null_revert(void)
{
    FILE *f;

    remove("temp.log");
    clog_set_file("temp.log");
    clog_set_file(NULL);
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_INFO("to stderr");
    clog_shutdown();

    f = fopen("temp.log", "r");
    check(f == NULL, "set_file(NULL) reverts to stderr");
    if (f != NULL) fclose(f);
    remove("temp.log");
}

static void test_set_append(void)
{
    char buf[2048];
    int len;
    FILE *f;

    /* First: write some content to the file */
    f = fopen("append_test.log", "w");
    if (f != NULL) {
        fprintf(f, "existing content\n");
        fclose(f);
    }

    /* Init with append mode */
    clog_set_file("append_test.log");
    check(clog_set_append(1) == 0, "set_append before init returns 0");
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_INFO("appended line");
    clog_shutdown();

    len = read_file("append_test.log", buf, (int)sizeof(buf));
    check(len > 0, "append test file not empty");
    check(strstr(buf, "existing content") != NULL,
          "append mode preserves existing content");
    check(strstr(buf, "appended line") != NULL,
          "append mode adds new content");
    check(strstr(buf, "existing content\n--- new run: TestApp ---\n[") != NULL,
          "append mode marks the new run");

    /* Reset append flag for other tests */
    clog_set_append(0);
    remove("append_test.log");
}

static void test_set_append_after_init(void)
{
    int rc;
    clog_set_file("append_init.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    rc = clog_set_append(1);
    check(rc == -1, "set_append after init returns -1");
    clog_shutdown();
    clog_set_append(0);
    remove("append_init.log");
}

/* Is text in the file while the log is still open? */
static int on_disk(const char *text)
{
    char buf[2048];
    return read_file("test_flush.log", buf, (int)sizeof(buf)) >= 0 &&
           strstr(buf, text) != NULL;
}

/* Was the last sync of this file, and after all that is in it was written? */
static int synced(const char *path)
{
    struct stat file, fd;

    return stat(path, &file) == 0 && fstat(fsync_fd, &fd) == 0 &&
           file.st_ino == fd.st_ino && file.st_dev == fd.st_dev &&
           file.st_size == fsync_len;
}

static void flush_init(int mode)
{
    clog_set_file("test_flush.log");
    clog_set_flush(mode);
    clog_init("TestApp", CLOG_LVL_INFO);
    fsyncs = 0;
}

static void test_set_flush_modes(void)
{
    flush_init(CLOG_FLUSH_NONE);
    CLOG_ERR("held");
    check(!on_disk("held") && fsyncs == 0, "flush_none does not flush");
    check(clog_set_flush(CLOG_FLUSH_ALL) == -1,
          "set_flush after init returns -1");
    clog_shutdown();

    check(clog_set_flush(CLOG_FLUSH_ALL) == 0 && clog_set_flush(-1) == -1 &&
          clog_set_flush(3) == -1, "set_flush refuses an unknown mode");
    clog_set_file("test_flush.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_INFO("kept mode");
    check(on_disk("kept mode"), "and keeps the mode it had");
    clog_shutdown();

    flush_init(CLOG_FLUSH_ALL);
    CLOG_INFO("finf");
    check(on_disk("finf") && fsyncs == 1 && synced("test_flush.log"),
          "flush_all flushes INFO, and syncs the log");
    clog_shutdown();

    flush_init(CLOG_FLUSH_ERRORS);
    CLOG_INFO("finf");
    check(!on_disk("finf") && fsyncs == 0, "flush_errors holds INFO");
    CLOG_WARN("fwrn");
    check(on_disk("fwrn") && fsyncs == 1, "flush_errors flushes WRN");
    CLOG_ERR("ferr");
    check(on_disk("ferr") && fsyncs == 2, "flush_errors flushes ERR");
    clog_shutdown();

    clog_set_flush(CLOG_FLUSH_NONE);
    remove("test_flush.log");
}

static void line_at(long sec, long usec, const char *what)
{
    fixed_sec = sec;
    fixed_usec = usec;
    CLOG_INFO("%s", what);
}

/* Set back by seconds, or within one: no time passes, then it goes on */
static void test_clock_set_back(void)
{
    char buf[2048];

    clog_set_file("test_clock.log");
    fixed_sec = 100;
    fixed_usec = 500000;
    clog_init("TestApp", CLOG_LVL_INFO);
    line_at(105, 500000, "a");
    line_at(5, 500000, "b");
    line_at(7, 500000, "c");
    line_at(7, 100000, "d");
    line_at(7, 300000, "e");
    fixed_sec = 0;
    clog_shutdown();

    read_file("test_clock.log", buf, (int)sizeof(buf));
    check(strcmp(buf, "[    5000][INF] a\n[    5000][INF] b\n"
                      "[    7000][INF] c\n[    7000][INF] d\n"
                      "[    7200][INF] e\n") == 0,
          "a clock set back does not turn the time back, and it goes on");
    remove("test_clock.log");
}

/* What the sink does while clog_write is calling it */
#define SINK_LOGS     1
#define SINK_SHUTDOWN 2
#define SINK_REINIT   3
static int sink_action = 0;
static int sink_calls = 0;
static void *sink_data = NULL;

static void acting_sink(const char *msg, int len, void *user_data)
{
    (void)msg;
    (void)len;
    sink_data = user_data;
    if (++sink_calls > 3)          /* stop a runaway recursion */
        return;
    if (sink_action == SINK_LOGS)
        CLOG_ERR("from the sink");
    else if (sink_action == SINK_SHUTDOWN)
        clog_shutdown();
    else if (sink_calls == 1)
        clog_init("TestApp", CLOG_LVL_INFO);
}

static void sink_case(int action, char *buf, int size)
{
    static int token;

    sink_action = action;
    sink_calls = 0;
    sink_data = NULL;
    clog_set_file("test_reent.log");
    clog_set_network_sink(acting_sink, &token);
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_ERR("outer");
    check(sink_data == &token, "sink gets its user_data");
    check(sink_calls == 1, "sink is called once");
    CLOG_ERR("next");
    clog_shutdown();
    clog_set_network_sink(NULL, NULL);
    read_file("test_reent.log", buf, size);
    remove("test_reent.log");
}

static void test_sink_reentry(void)
{
    char buf[2048];

    sink_case(SINK_LOGS, buf, (int)sizeof(buf));
    check(strstr(buf, "from the sink") == NULL && strstr(buf, "next") != NULL,
          "log call inside the sink is dropped, later ones are not");

    sink_case(SINK_SHUTDOWN, buf, (int)sizeof(buf));
    check(buf[0] == '\0', "shutdown inside the sink drops the line safely");

    sink_case(SINK_REINIT, buf, (int)sizeof(buf));
    check(strstr(buf, "outer") == NULL && strstr(buf, "][ERR] next\n") != NULL,
          "a log the sink opens gets no line of the run before it, and works");
}

/* The timestamp of a line logged at now_s:now_us, the log begun at 100 s */
static int stamp_is(long start_us, long now_s, long now_us, const char *ms)
{
    char buf[2048], want[64];

    clog_set_file("test_stamp.log");
    fixed_sec = 100;
    fixed_usec = start_us;
    clog_init("TestApp", CLOG_LVL_INFO);
    fixed_sec = now_s;
    fixed_usec = now_us;
    CLOG_INFO("t");
    fixed_sec = 0;
    clog_shutdown();

    read_file("test_stamp.log", buf, (int)sizeof(buf));
    remove("test_stamp.log");
    sprintf(want, "[%8s][INF] t\n", ms);
    return strcmp(buf, want) == 0;
}

static void test_timestamps(void)
{
    char most[32];

    /* the most a long of milliseconds holds: 20 digits where it has 64 bits */
    sprintf(most, "%lu", (unsigned long)ULONG_MAX);
    check(stamp_is(0, 100 + (long)(ULONG_MAX / 1000),
                   (long)(ULONG_MAX % 1000) * 1000, most),
          "the longest time keeps every digit");
    check(stamp_is(200000, 100, 900000, "700"), "milliseconds in a second");
    check(stamp_is(900000, 101, 100000, "200"),
          "timestamp borrows across a second");
    check(stamp_is(500000, 103, 499999, "2999"), "seconds are thousands");
    /* each side of what 16 bits hold, and longer than the padding */
    check(stamp_is(0, 165, 535000, "65535") &&
          stamp_is(0, 165, 536000, "65536") &&
          stamp_is(0, 100100, 0, "100000000"), "long times keep every digit");
}

/* Send stderr to test_stderr.log; returns what stderr_back wants */
static int catch_stderr(void)
{
    int old = dup(2);

    fflush(stderr);
    if (old < 0 || freopen("test_stderr.log", "w", stderr) == NULL)
        exit(1);
    return old;
}

static void stderr_back(int old, char *err, int size)
{
    fflush(stderr);
    dup2(old, 2);
    close(old);
    read_file("test_stderr.log", err, size);
    remove("test_stderr.log");
}

static void test_default_stderr(void)
{
    char out[256], err[256];
    int old_out = dup(1), old_err;

    fflush(stdout);
    if (old_out < 0 || freopen("test_stdout.log", "w", stdout) == NULL)
        exit(1);
    old_err = catch_stderr();
    clog_set_file(NULL);
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_INFO("where");
    clog_shutdown();
    fputs("after\n", stderr);    /* lost if shutdown closed stderr */
    /* a sink that shuts the log down; then a flush of every line */
    sink_action = SINK_SHUTDOWN;
    sink_calls = 0;
    clog_set_network_sink(acting_sink, NULL);
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_INFO("after the sink closed");
    clog_set_network_sink(NULL, NULL);
    clog_set_flush(CLOG_FLUSH_ALL);
    clog_init("TestApp", CLOG_LVL_INFO);
    fsyncs = 0;
    CLOG_INFO("flushed");
    clog_shutdown();
    clog_set_flush(CLOG_FLUSH_NONE);
    stderr_back(old_err, err, (int)sizeof(err));
    fflush(stdout);
    dup2(old_out, 1);
    close(old_out);
    read_file("test_stdout.log", out, (int)sizeof(out));
    check(strstr(err, "][INF] where\n") != NULL && out[0] == '\0',
          "the default destination is stderr, not stdout");
    check(strstr(err, "after the sink closed") == NULL,
          "nothing is written after the sink shuts the log down");
    check(strstr(err, "flushed") != NULL && fsyncs == 0,
          "stderr is flushed but not synced");
    /* check() reports on stderr, so this one cannot use it */
    if (strstr(err, "after\n") == NULL) {
        printf("FAIL: shutdown leaves stderr open\n");
        exit(1);
    }
    remove("test_stdout.log");
}

static char sink_buf[512];
static int sink_len = 0;
static int sink_exact = 0;  /* len was the string's length, with no ending */

static void test_sink(const char *msg, int len, void *user_data)
{
    (void)user_data;
    sink_exact = len == (int)strlen(msg) && len > 0 &&
                 msg[len - 1] != '\n' && msg[len - 1] != '\r';
    if (len > (int)sizeof(sink_buf) - 1)
        len = (int)sizeof(sink_buf) - 1;
    memcpy(sink_buf, msg, (size_t)len);
    sink_buf[len] = '\0';
    sink_len = len;
}

/* The caller's text before each line, read anew at every one */
static void test_stamp(void)
{
    static char stamp[40] = "day 1 Pear ";
    char buf[2048];

    fixed_sec = 100;
    clog_set_file("test_stamp.log");
    clog_set_network_sink(test_sink, NULL);
    clog_set_stamp(stamp);
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_ERR("one");
    check(strcmp(sink_buf, "day 1 Pear [       0][ERR] one") == 0 && sink_exact,
          "the sink gets the stamp, and the exact length");
    clog_set_network_sink(NULL, NULL);
    strcpy(stamp, "0123456789012345678901234567890 cut");
    fwrite_fails = 1;
    CLOG_ERR("lost");
    CLOG_ERR("two");
    clog_set_stamp(NULL);
    CLOG_ERR("three");
    fixed_sec = 0;
    clog_shutdown();

    read_file("test_stamp.log", buf, (int)sizeof(buf));
    check(strcmp(buf, "day 1 Pear [       0][ERR] one\n"
                 "\n0123456789012345678901234567890"
                 "[       0][WRN] clog: lines lost: 1\n"
                 "0123456789012345678901234567890[       0][ERR] two\n"
                 "[       0][ERR] three\n") == 0,
          "lines and reports carry the stamp, cut at 31, until NULL");
    remove("test_stamp.log");
}

static void test_runtime_level_change(void)
{
    char buf[2048];
    int len;

    clog_set_file("test_level_change.log");
    clog_init("TestApp", CLOG_LVL_INFO);

    CLOG_DEBUG("should not appear");

    /* Widen level to include DEBUG */
    clog_set_level(CLOG_LVL_DBG);
    CLOG_DEBUG("should appear");

    /* Narrow level to ERR only */
    clog_set_level(CLOG_LVL_ERR);
    CLOG_INFO("should not appear either");
    CLOG_ERR("err visible");

    clog_shutdown();

    len = read_file("test_level_change.log", buf, (int)sizeof(buf));
    check(len > 0, "level change output not empty");
    check(strstr(buf, "should not appear") == NULL,
          "DEBUG filtered before level change");
    check(strstr(buf, "should appear") != NULL,
          "DEBUG visible after widening to DBG");
    check(strstr(buf, "should not appear either") == NULL,
          "INFO filtered after narrowing to ERR");
    check(strstr(buf, "err visible") != NULL,
          "ERR visible after narrowing to ERR");

    remove("test_level_change.log");
}

static void test_reinit_and_null(void)
{
    char buf[2048];
    int fd = open_fds();

    clog_set_file("test_reinit.log");
    check(clog_set_level(CLOG_LVL_ERR) == -1, "set_level before init is -1");
    clog_init("TestApp", CLOG_LVL_INFO);
    check(clog_init("TestApp", CLOG_LVL_INFO) == 0, "init twice");
    check(clog_set_level(CLOG_LVL_DEBUG) == 0, "set_level after init is 0");
    clog_shutdown();
    check(open_fds() == fd, "init twice leaves no file open");

    clog_init("TestApp", CLOG_LVL_INFO);
    check(clog_init(NULL, CLOG_LVL_INFO) == -1, "init(NULL) returns -1");
    check(open_fds() == fd, "init(NULL) shuts the open log");
    CLOG_ERR("after null");
    read_file("test_reinit.log", buf, (int)sizeof(buf));
    check(buf[0] == '\0', "nothing is logged after init(NULL)");
    remove("test_reinit.log");
}

/* No log at all if the file cannot be opened or written */
static void test_unwritable(void)
{
    int fd = open_fds();

    clog_set_file("no_such_folder/x.log");
    check(clog_init("TestApp", CLOG_LVL_INFO) == -1,
          "init fails when the file cannot be opened");
    CLOG_ERR("dropped");
    check(clog_set_level(CLOG_LVL_ERR) == -1, "and no log is open");

    /* Linux: a file that opens and then refuses every byte */
    if (access("/dev/full", W_OK) == 0) {
        clog_set_file("/dev/full");
        clog_set_append(1);
        check(clog_init("TestApp", CLOG_LVL_INFO) == -1,
              "init fails when the run mark cannot be written");
        check(open_fds() == fd, "and leaves nothing open");
        clog_set_append(0);
    }
}

/* The test log, without its timestamps */
static const char *unstamped(const char *path)
{
    static char text[2048];
    char buf[2048];
    const char *s;
    char *d = text;
    int stamped = 0;

    read_file(path, buf, (int)sizeof(buf));
    for (s = buf; *s != '\0'; s++) {
        if (stamped && *s != ']')
            continue;
        stamped = *s == '[' && (s == buf || s[-1] == '\n');
        *d++ = *s;
    }
    *d = '\0';
    return text;
}

#define LOST1 "[][WRN] clog: lines lost: 1\n"

/* A lost line's report goes to disk as a warning does */
static void test_report_flushed(void)
{
    int mode;

    for (mode = CLOG_FLUSH_NONE; mode <= CLOG_FLUSH_ERRORS; mode++) {
        clog_set_flush(mode);
        clog_set_file("test_flushed.log");
        clog_init("TestApp", CLOG_LVL_INFO);
        fwrite_fails = 1;
        CLOG_INFO("lost");
        fsyncs = 0;
        clog_shutdown();
        check(fsyncs == (mode != CLOG_FLUSH_NONE),
              "the report is flushed under a flush mode only");
    }
    clog_set_flush(CLOG_FLUSH_NONE);
    remove("test_flushed.log");
}

/* Lines and reports of lost ones, with chosen flushes failing */
static void test_lost_report(void)
{
    clog_set_file("test_report.log");
    clog_set_flush(CLOG_FLUSH_ALL);
    clog_init("TestApp", CLOG_LVL_INFO);
    fsync_errno = EIO;
    CLOG_ERR("one");            /* lost, nothing torn */
    fsync_errno = 0;
    fflush_fails = 1;
    CLOG_ERR("two");            /* the report fails */
    CLOG_ERR("three");          /* and is repeated, on a new line */
    fsync_errno = EIO;
    CLOG_ERR("four");
    fsync_errno = 0;
    CLOG_ERR("five");           /* nothing torn any more */
    fflush_fails = 1;
    CLOG_ERR("six");            /* lost and torn */
    CLOG_ERR("seven");          /* reported on a new line */
    fwrite_fails = 1;
    CLOG_ERR("short");          /* lost, perhaps torn */
    CLOG_ERR("next");
    check(strcmp(unstamped("test_report.log"),
                 "[][ERR] one\n" LOST1 "\n[][ERR] two\n"
                 LOST1 "[][ERR] three\n[][ERR] four\n"
                 LOST1 "[][ERR] five\n[][ERR] six\n"
                 "\n" LOST1 "[][ERR] seven\n"
                 "\n" LOST1 "[][ERR] next\n") == 0,
          "a failed report is repeated until one gets through");

    fflush_fails = 1;
    CLOG_ERR("eight");          /* lost and torn, when the log is replaced */
    clog_init("TestApp", CLOG_LVL_INFO);
    fsync_errno = EIO;
    CLOG_ERR("nine");
    fsync_errno = 0;
    CLOG_ERR("ten");
    clog_shutdown();
    clog_set_flush(CLOG_FLUSH_NONE);
    check(strcmp(unstamped("test_report.log"),
                 "[][ERR] nine\n" LOST1 "[][ERR] ten\n") == 0,
          "a new log has nothing lost or torn");
    remove("test_report.log");
}

#define MISSING "clog: the end of the log may be missing\n"

/* One line, then a shutdown with these failures; stderr is returned in err */
static void ending(int flush_mode, int sync_error, int flushes, int closes,
                   char *err, int size)
{
    int old;

    clog_set_file("test_end.log");
    clog_set_flush(flush_mode);
    clog_init("TestApp", CLOG_LVL_INFO);
    fsync_errno = sync_error;
    CLOG_ERR("one");
    fsync_errno = 0;
    fflush_fails = flushes;
    fclose_fails = closes;
    old = catch_stderr();
    clog_shutdown();
    stderr_back(old, err, size);
    fflush_fails = fclose_fails = 0;
    clog_set_flush(CLOG_FLUSH_NONE);
}

/* Lines lost at the end of a run */
static void test_lost_at_end(void)
{
    char err[256];

    ending(CLOG_FLUSH_ALL, EIO, 0, 0, err, (int)sizeof(err));
    check(strcmp(unstamped("test_end.log"), "[][ERR] one\n" LOST1) == 0 &&
          err[0] == '\0', "shutdown reports a lost line");
    ending(CLOG_FLUSH_NONE, 0, 1, 0, err, (int)sizeof(err));
    check(strcmp(unstamped("test_end.log"),
                 "[][ERR] one\n\n" LOST1) == 0 && err[0] == '\0',
          "and a failed last flush");
    ending(CLOG_FLUSH_NONE, 0, 2, 0, err, (int)sizeof(err));
    check(strcmp(err, MISSING) == 0, "a report that fails shows on stderr");
    ending(CLOG_FLUSH_NONE, 0, 0, 1, err, (int)sizeof(err));
    check(strcmp(err, MISSING) == 0, "so does a failed close");
    ending(CLOG_FLUSH_NONE, 0, 0, 0, err, (int)sizeof(err));
    check(err[0] == '\0', "a good ending says nothing");
    remove("test_end.log");

    /* Linux: a full disk that shows only when stdio's buffer is written */
    if (access("/dev/full", W_OK) == 0) {
        int old;

        clog_set_file("/dev/full");
        clog_init("TestApp", CLOG_LVL_INFO);
        CLOG_ERR("one");
        old = catch_stderr();
        clog_shutdown();
        stderr_back(old, err, (int)sizeof(err));
        check(strcmp(err, MISSING) == 0, "a full disk at the end shows too");
    }
}
/* clog_init in append mode over a file holding before, with these rights */
static int appends(const char *before, const char *after, mode_t rights)
{
    char buf[2048];
    FILE *f = fopen("append_end.log", "w");

    if (f == NULL)
        return 0;
    fputs(before, f);
    fclose(f);
    chmod("append_end.log", rights);
    clog_set_file("append_end.log");
    clog_set_append(1);
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_shutdown();
    clog_set_append(0);
    chmod("append_end.log", 0600);
    read_file("append_end.log", buf, (int)sizeof(buf));
    remove("append_end.log");
    return strcmp(buf, after) == 0;
}

static void test_append_line_ends(void)
{
    int fds = open_fds();

    check(appends("", "--- new run: TestApp ---\n", 0600),
          "an empty file gets no empty line");
    check(appends("whole\n", "whole\n--- new run: TestApp ---\n", 0600),
          "nor does a file that ends a line");
    check(appends("cut li", "cut li\n--- new run: TestApp ---\n", 0600),
          "a cut last line is ended before the mark");
    check(appends("x", "x\n--- new run: TestApp ---\n", 0600),
          "even a line of one character");
    /* root reads it all the same, and sees the cut */
    check(appends("cut li", "cut li\n--- new run: TestApp ---\n", 0200),
          "a log that cannot be read is not glued to");
    /* root can read anything, so the refusal is faked too */
    fopen_r_fails = 1;
    check(appends("whole\n", "whole\n\n--- new run: TestApp ---\n", 0600),
          "and gets a line ending, needed or not");
    ftell_fails = 1;
    check(appends("cut li", "cut li\n--- new run: TestApp ---\n", 0600),
          "nor is one whose length does not fit a long");
    check(open_fds() == fds, "reading the last line leaves nothing open");
}

/* A file size limit stands in for a full disk.  It falls inside a line: the
   report must not be glued to the part that got out */
static void test_torn_line(void)
{
    char buf[2048];
    struct rlimit old, cap;
    const char *note;
    int len;

    signal(SIGXFSZ, SIG_IGN);       /* for the tests from here on */
    clog_set_file("test_torn.log");
    clog_set_flush(CLOG_FLUSH_ALL);
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_ERR("first");
    len = read_file("test_torn.log", buf, (int)sizeof(buf));
    getrlimit(RLIMIT_FSIZE, &old);
    cap = old;
    cap.rlim_cur = (rlim_t)len + 10;
    setrlimit(RLIMIT_FSIZE, &cap);
    CLOG_ERR("torn");
    CLOG_ERR("gone");
    setrlimit(RLIMIT_FSIZE, &old);
    CLOG_ERR("kept");
    clog_shutdown();
    clog_set_flush(CLOG_FLUSH_NONE);

    read_file("test_torn.log", buf, (int)sizeof(buf));
    note = strstr(buf, "][WRN] clog: lines lost: 2\n[");
    check(note != NULL && note - buf > len + 10 && note[-9] == '[' &&
          note[-10] == '\n',
          "the report after a torn line starts a line of its own");
    remove("test_torn.log");
}

/* A line stdio cannot write, without a flush asked for, is counted too */
static void test_lost_unflushed(void)
{
    static char buf[32768];
    char line[201];
    struct rlimit old, cap;
    const char *note;
    int i;

    memset(line, 'x', sizeof(line) - 1);
    line[sizeof(line) - 1] = '\0';
    clog_set_file("test_full.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    getrlimit(RLIMIT_FSIZE, &old);
    cap = old;
    cap.rlim_cur = 0;
    setrlimit(RLIMIT_FSIZE, &cap);
    for (i = 0; i < 100; i++)   /* past any stdio buffer */
        CLOG_ERR("%s", line);
    setrlimit(RLIMIT_FSIZE, &old);
    CLOG_ERR("kept");
    clog_shutdown();

    read_file("test_full.log", buf, (int)sizeof(buf));
    note = strstr(buf, "][WRN] clog: lines lost: ");
    check(note != NULL && strstr(note, "][ERR] kept\n") != NULL,
          "a line lost without flushing is reported");
    remove("test_full.log");
}

/* Lines and then a report of how many of them count as lost */
static int lost_after_fsync_error(int error)
{
    char buf[2048];
    const char *note;

    clog_set_file("test_fsync.log");
    clog_set_flush(CLOG_FLUSH_ALL);
    clog_init("TestApp", CLOG_LVL_INFO);
    fsync_errno = error;
    CLOG_ERR("one");
    fsync_errno = 0;
    CLOG_ERR("two");
    clog_shutdown();
    clog_set_flush(CLOG_FLUSH_NONE);

    read_file("test_fsync.log", buf, (int)sizeof(buf));
    remove("test_fsync.log");
    note = strstr(buf, "clog: lines lost: ");
    return note == NULL ? 0 : atoi(note + strlen("clog: lines lost: "));
}

/* A NULL format logs nothing; a conversion with no room is not read (glibc
   stores through %n even when it can write nothing) */
static void test_bad_calls(void)
{
    static char full[242];
    const char *volatile none = NULL; /* cppcheck-suppress unreadVariable */
    char buf[2048];
    volatile int n = -1;

    memset(full, 'x', 239);
    strcpy(full + 239, "%n");
    clog_set_file("test_bad.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_ERR(none, 0);    /* clang warns of a bare one */
    CLOG_ERR(full, &n);
    CLOG_ERR("%s%n", full, &n);     /* nor after a string that fills it */
    clog_shutdown();
    read_file("test_bad.log", buf, (int)sizeof(buf));
    remove("test_bad.log");
    check(n == -1, "a conversion past the line's end is not read");
    check(strlen(buf) == 512, "a NULL format is dropped");
}

/* %s, %d, %u, %ld and %lu are formatted by clog itself: each line must be what
   the library would have made of it */
enum { POSIX_BUF = 256 };       /* CLOG_BUF_SIZE of clog_posix.c */
static char seen[POSIX_BUF];

static void see(const char *msg, int len, void *user_data)
{
    (void)user_data;
    memcpy(seen, msg + 16, (size_t)len - 16 + 1);       /* past the prefix */
}

static void is_line(const char *want)
{
    check(strcmp(seen, want) == 0, "formatted as the library does");
    seen[0] = '\0';
}

static void test_formats(void)
{
    static char pad[300];
    char want[600];
    const char *volatile none = NULL; /* cppcheck-suppress unreadVariable */
    int room = POSIX_BUF - 16, left;
    /* variables: cppcheck 2.13 misreads the types of the limits' macros */
    long low = LONG_MIN, high = LONG_MAX;
    int least = INT_MIN;

    clog_set_file("test_fmt.log");
    clog_set_network_sink(see, NULL);
    clog_init("TestApp", CLOG_LVL_INFO);
    vsnprintf_calls = 0;
    CLOG_ERR("%s=%d, %ld!", "a", -12, -123456789L);
    is_line("a=-12, -123456789!");
    CLOG_ERR("%u %lu %d %d", 4000000000U, 4000000001UL, 0, 70000);
    is_line("4000000000 4000000001 0 70000");
    CLOG_ERR("%ld %ld %d", low, high, least);
    (void)sprintf(want, "%ld %ld %d", low, high, least);
    is_line(want);
    CLOG_ERR("%s|%s", "", none);
    is_line("|(null)");
    check(vsnprintf_calls == 0, "%s %d %u %ld %lu are formatted by hand");
    CLOG_ERR("%d %5d|%-3s|%x %s %%", 1, 2, "b", 255, "c");
    is_line("1     2|b  |ff c %");
    check(vsnprintf_calls == 1, "and the rest by one call of the library");
    CLOG_ERR("%s %lx %c", "d", 255UL, 'e');
    is_line("d ff e");
    /* cut at every place: in a number, a word, text and the library's part */
    for (left = 0; left < 12; left++) {
        memset(pad, 'x', sizeof(pad));
        pad[room - 1 - left] = '\0';
        CLOG_ERR("%s%d.%s", pad, -4567, "word");
        (void)sprintf(want, "%s%d.%s", pad, -4567, "word");
        want[room - 1] = '\0';
        is_line(want);
        CLOG_ERR("%s%5d tail", pad, 42);
        (void)sprintf(want, "%s%5d tail", pad, 42);
        want[room - 1] = '\0';
        is_line(want);
    }
    clog_shutdown();
    clog_set_network_sink(NULL, NULL);
    remove("test_fmt.log");
}

static void test_fsync_errors(void)
{
    check(lost_after_fsync_error(EIO) == 1, "a failed fsync counts the line");
    check(lost_after_fsync_error(EINVAL) == 0 &&
          lost_after_fsync_error(ENOTSUP) == 0,
          "a file that cannot be synced loses nothing");
    check(lost_after_fsync_error(EINTR) == 0, "an interrupted fsync goes on");
}

/* The sink stays set across clog_shutdown and clog_init until NULL */
static void test_sink_lifetime(void)
{
    static int token;

    sink_action = SINK_LOGS;
    sink_calls = 0;
    clog_set_file("test_life.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_set_network_sink(acting_sink, &token);     /* while open */
    CLOG_ERR("a");
    check(sink_calls == 1, "a sink set while the log is open is called");
    clog_shutdown();
    CLOG_ERR("closed");
    clog_init("TestApp", CLOG_LVL_INFO);
    sink_data = NULL;
    CLOG_ERR("b");
    check(sink_calls == 2 && sink_data == &token,
          "it and its user_data stay for the next log");
    clog_set_network_sink(NULL, NULL);
    CLOG_ERR("c");
    check(sink_calls == 2, "NULL removes it");
    clog_shutdown();
    remove("test_life.log");
}

static void test_stamp_lifetime(void)
{
    clog_set_file("test_life.log");
    clog_set_stamp("day 2 ");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_shutdown();
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_set_network_sink(test_sink, NULL);
    CLOG_ERR("b");
    check(strncmp(sink_buf, "day 2 [", 7) == 0, "a stamp stays for the next log");
    clog_set_stamp(NULL);
    clog_set_network_sink(NULL, NULL);
    clog_shutdown();
    remove("test_life.log");
}

/* 255 characters fit: 16 of prefix and 239 more.  The sink's length shows
   a cut one too late, which the file cannot. */
static void test_long_line(void)
{
    char big[600], buf[2048];
    int len, n;

    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    fixed_sec = 100;
    clog_set_file("test_long.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_set_network_sink(test_sink, NULL);
    CLOG_ERR("%s", big);
    n = sink_len;
    CLOG_ERR("%.240s", big);
    fixed_sec = 0;
    clog_set_network_sink(NULL, NULL);
    clog_shutdown();

    len = read_file("test_long.log", buf, (int)sizeof(buf));
    check(len == 512 && buf[254] == 'x' && buf[255] == '\n' && n == 255 &&
          sink_len == 255, "a long line is cut at 255 characters");
    remove("test_long.log");
}

/* The text before the first % is copied, not formatted: it is cut at the same
   255, with a conversion on either side of the last place */
static void test_long_plain_text(void)
{
    char big[600];
    int plain, last;

    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    fixed_sec = 100;
    clog_set_file("test_plain.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_set_network_sink(test_sink, NULL);
    clog_write(CLOG_LVL_ERR, big, 0);        /* no literal, so no -Wformat */
    plain = sink_len == 255 && sink_exact;
    strcpy(big + 238, "%d");
    clog_write(CLOG_LVL_ERR, big, 12);
    last = sink_len == 255 && sink_exact && strcmp(sink_buf + 253, "x1") == 0;
    strcpy(big + 239, "%d");
    big[238] = 'x';
    clog_write(CLOG_LVL_ERR, big, 12);
    check(plain && last && sink_len == 255 &&
          strcmp(sink_buf + 253, "xx") == 0,
          "long text is cut at 255 characters, conversions or not");
    fixed_sec = 0;
    clog_set_network_sink(NULL, NULL);
    clog_shutdown();
    remove("test_plain.log");
}

/* A conversion that gives nothing keeps the text before it */
static void test_empty_conversion(void)
{
    fixed_sec = 100;
    clog_set_file("test_empty.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_set_network_sink(test_sink, NULL);
    CLOG_ERR("kept%s", "");
    check(strcmp(sink_buf, "[       0][ERR] kept") == 0 && sink_exact,
          "an empty conversion leaves the text");
    fixed_sec = 0;
    clog_set_network_sink(NULL, NULL);
    clog_shutdown();
    remove("test_empty.log");
}

/* vsnprintf cannot convert this wide character in the C locale */
static void test_unformattable(void)
{
    static const wchar_t bad[] = { 0x100, 0 };
    const char *fmt = "abc %ls";    /* not checked as C89 */
    char buf[2048];

    fixed_sec = 100;
    clog_set_file("test_bad.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    clog_set_network_sink(test_sink, NULL);
    clog_write(CLOG_LVL_ERR, fmt, bad);
    fixed_sec = 0;
    clog_set_network_sink(NULL, NULL);
    clog_shutdown();

    read_file("test_bad.log", buf, (int)sizeof(buf));
    check(strcmp(buf, "[       0][ERR] abc \n") == 0 && sink_exact,
          "a message that cannot be formatted leaves the text before");
    remove("test_bad.log");
}

/* The sink's len bytes are the file's, a 0 among them too, as on a Mac; a
   level that is none of the four has no tag, one let through by
   clog_set_level included */
static void test_odd_bytes_and_level(void)
{
    static const char want[] = "[       0][ERR] a\0b\n[       0][???] c\n"
        "[       0][DBG] d\n[       0][???] e\n[       0][???] f\n";
    char buf[2048];
    int len;

    fixed_sec = 100;
    clog_set_file("test_odd.log");
    clog_init("TestApp", CLOG_LVL_INFO);
    CLOG_ERR("a%cb", 0);
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): meant */
    clog_write((ClogLevel)0, "c");
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): meant */
    clog_set_level((ClogLevel)5);
    clog_write(CLOG_LVL_DEBUG, "d");            /* the table's last */
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): meant */
    clog_write((ClogLevel)5, "e");              /* and one past it */
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): meant */
    clog_set_level((ClogLevel)-1);              /* GCC's enum: all pass */
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): meant */
    clog_write((ClogLevel)-1, "f");
    fixed_sec = 0;
    clog_shutdown();

    len = read_file("test_odd.log", buf, (int)sizeof(buf));
    check(len == (int)sizeof(want) - 1 && memcmp(buf, want, sizeof(want)) == 0,
          "every byte of a line is written; an unknown level is ???");
    remove("test_odd.log");
}

int main(void)
{
    test_shutdown_before_init();    /* first: nothing has been opened */
    test_write_before_init();
    test_default_stderr();          /* before anything closes a file */
    test_double_shutdown();
    test_set_file_after_init();
    test_set_file_null_revert();
    test_set_append();
    test_set_append_after_init();
    test_set_flush_modes();
    test_timestamps();
    test_clock_set_back();
    test_sink_reentry();
    test_stamp();
    test_runtime_level_change();
    test_reinit_and_null();
    test_unwritable();
    test_torn_line();
    test_lost_unflushed();
    test_report_flushed();
    test_lost_report();
    test_lost_at_end();
    test_append_line_ends();
    test_fsync_errors();
    test_bad_calls();
    test_formats();
    test_sink_lifetime();
    test_stamp_lifetime();
    test_long_line();
    test_long_plain_text();
    test_empty_conversion();
    test_unformattable();
    test_odd_bytes_and_level();

    fprintf(stderr, "\n%d failure(s)\n", failures);

    return failures > 0 ? 1 : 0;
}
/* NOLINTEND(cert-err33-c) */
