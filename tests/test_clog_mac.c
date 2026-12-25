/*
 * test_clog_mac.c -- the Mac backend on the build host, over a fake File
 * Manager that counts the disk work each call costs and can fail any call.
 */

#include "clog.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <Files.h>
#include <Timer.h>

/* The fake volume holds one file.  It is not the default volume (0). */
#define REF    77           /* the file's reference number */
#define VOLUME (-3)
static char g_file[4096];
static long g_len, g_pos;
static int g_exists;
static OSType g_type, g_creator;
static int g_writes, g_flushes, g_open, g_vol_flushes;
static unsigned char g_name[256];   /* last name created, a Pascal string */
/* Errors the next calls return (noErr: none) */
static OSErr g_create_err, g_open_err, g_write_err, g_seek_err, g_eof_err;
static OSErr g_flush_err, g_vol_err;
static int g_creates;
static OSErr g_vref_err, g_info_err, g_geteof_err, g_read_err, g_close_err;
/* What the last flushes were given */
static short g_flushed_ref, g_flushed_vol;
static void *g_completion;
static long g_count_before;     /* ioActCount as PBWriteSync got it */
/* What a crash would lose: each step takes only what the one before it left */
static enum { ON_DISK, IN_CATALOGUE, IN_FILE_BUFFER } g_pending;
/* A locked file opens, but read-only: writing and SetEOF fail */
static int g_locked;
/* While positive, a write takes only this many bytes and reports g_short_err */
static long g_short;
static OSErr g_short_err;
/* While positive, only that many writes are shortened */
static int g_short_writes;
/* ...after which the disk is full: every write fails */
static int g_then_full;
static int failures;
static unsigned long g_ticks = 60;

unsigned long TickCount(void) { return g_ticks; }
OSErr Create(const unsigned char *n, short v, long c, long t)
{
    if (v) return ioErr;        /* the default folder, and no other */
    memcpy(g_name, n, (size_t)n[0] + 1);
    g_creates++;
    if (g_create_err) return g_create_err;
    if (g_exists) return dupFNErr;
    g_exists = 1;
    g_type = (OSType)t;
    g_creator = (OSType)c;
    g_len = 0;
    return noErr;
}
OSErr FSOpen(const unsigned char *n, short v, short *ref)
{
    (void)n;
    if (v) return ioErr;
    if (g_open_err) return g_open_err;
    if (!g_exists) return fnfErr;
    *ref = REF;
    g_pos = 0;
    g_open++;
    return noErr;
}
OSErr GetFInfo(const unsigned char *n, short v, FInfo *info)
{
    (void)n;
    if (v) return ioErr;
    if (g_info_err) return g_info_err;
    if (!g_exists) return fnfErr;
    info->fdType = g_type;
    return noErr;
}
OSErr HCreate(short v, long d, const unsigned char *n, long c, long t)
{ return d ? ioErr : Create(n, v, c, t); }
OSErr HOpenDF(short v, long d, const unsigned char *n, char p, short *ref)
{ return !d && p == fsRdWrPerm ? FSOpen(n, v, ref) : ioErr; }
OSErr HGetFInfo(short v, long d, const unsigned char *n, FInfo *info)
{ return d ? ioErr : GetFInfo(n, v, info); }
OSErr FSClose(short ref)
{ (void)ref; g_open--; g_pending = IN_CATALOGUE; return g_close_err; }
OSErr SetFPos(short ref, short mode, long off)
{
    long pos = (mode == fsFromLEOF) ? g_len + off : off;
    (void)ref;
    if (g_seek_err) return g_seek_err;
    /* as seen on System 6: the mark is spoiled and the next write fails */
    g_pos = pos;
    return pos < 0 ? posErr : noErr;
}
OSErr GetEOF(short ref, long *eof)
{
    (void)ref;
    if (g_geteof_err) return g_geteof_err;
    *eof = g_len;
    return noErr;
}
OSErr FSRead(short ref, long *count, void *buf)
{
    (void)ref;
    if (g_read_err) { *count = 0; return g_read_err; }
    if (g_pos + *count > g_len) { *count = 0; return eofErr; }
    memcpy(buf, g_file + g_pos, (size_t)*count);
    g_pos += *count;
    return noErr;
}
OSErr GetVRefNum(short ref, short *vref)
{
    if (g_vref_err) return g_vref_err;
    if (ref != REF) return rfNumErr;
    *vref = VOLUME;
    return noErr;
}
OSErr SetEOF(short ref, long eof)
{
    (void)ref;
    if (g_locked) return fLckdErr;
    if (g_eof_err) return g_eof_err;
    g_len = eof;
    if (g_pos > g_len) g_pos = g_len;
    return noErr;
}
OSErr FlushVol(const unsigned char *n, short v)
{
    (void)n;
    g_flushed_vol = v;
    g_vol_flushes++;
    if (g_pending == IN_CATALOGUE)
        g_pending = ON_DISK;
    return g_vol_err;
}
OSErr PBFlushFileSync(ParamBlockRec *pb)
{
    g_flushed_ref = pb->ioParam.ioRefNum;
    g_completion = pb->ioParam.ioCompletion;
    g_flushes++;
    g_pending = IN_CATALOGUE;
    return g_flush_err;
}
OSErr FSWrite(short ref, long *count, const void *buf)
{
    (void)ref;
    g_writes++;
    g_pending = IN_FILE_BUFFER;
    if (g_locked) { *count = 0; return fLckdErr; }
    if (g_pos < 0) { *count = 0; return posErr; }
    if (g_write_err) { *count = 0; return g_write_err; }
    if (g_short > 0 && g_short < *count) {
        long n = g_short;
        if (g_short_writes > 0) {
            g_short_writes--;
            if (g_short_writes == 0) {
                g_short = 0;
                if (g_then_full)
                    g_write_err = ioErr;
            }
        }
        *count = n;
        memcpy(g_file + g_pos, buf, (size_t)n);
        g_len = g_pos += n;
        return g_short_err;
    }
    if (g_pos + *count < (long)sizeof(g_file)) {
        memcpy(g_file + g_pos, buf, (size_t)*count);
        g_pos += *count;
        if (g_pos > g_len) g_len = g_pos;
    }
    return noErr;
}

/* Leaves no byte of the stack zero, for what is not set to show */
static void dirty_stack(void)
{
    volatile unsigned char junk[4096];
    size_t i;

    for (i = 0; i < sizeof(junk); i++)
        junk[i] = 0xA5;
}

/* As FSWrite after a SetFPos, in one call */
OSErr PBWriteSync(ParamBlockRec *pb)
{
    long count = pb->ioParam.ioReqCount;
    OSErr err;

    g_completion = pb->ioParam.ioCompletion;
    g_count_before = pb->ioParam.ioActCount;
    err = SetFPos(pb->ioParam.ioRefNum, pb->ioParam.ioPosMode,
                  pb->ioParam.ioPosOffset);
    if (err != noErr)
        count = 0;
    else
        err = FSWrite(pb->ioParam.ioRefNum, &count, pb->ioParam.ioBuffer);
    pb->ioParam.ioActCount = count;
    return err;
}

static void check(int ok, const char *name)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
}

/* Put a file on the volume before clog gets there */
static void existing_file(long type, const char *contents)
{
    g_exists = 1;
    g_type = (OSType)type;
    g_len = (long)strlen(contents);
    memcpy(g_file, contents, (size_t)g_len);
}

static int file_is(const char *contents)
{
    return g_len == (long)strlen(contents) &&
           memcmp(g_file, contents, (size_t)g_len) == 0;
}

/* Never open a non-TEXT file, such as an application */
static void test_existing_files(void)
{
    existing_file('APPL', "CODE");
    check(clog_init("MacTest", CLOG_LVL_WARN) == -1,
          "init refuses an application");
    clog_shutdown();
    check(file_is("CODE"), "application left intact");

    clog_set_append(1);
    check(clog_init("MacTest", CLOG_LVL_WARN) == -1,
          "init refuses an application in append mode");
    CLOG_ERR("lost");
    clog_shutdown();
    check(file_is("CODE"), "nothing appended to the application");
    clog_set_append(0);

    existing_file('TEXT', "old log\r");
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "old log reopened");
    check(file_is(""), "old log truncated");
    clog_shutdown();
}

static void refused(const char *name);

static void test_append(void)
{
    existing_file('TEXT', "old log\r");
    clog_set_append(1);
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init in append mode");
    CLOG_ERR("new");
    clog_shutdown();
    check(file_is("old log\r--- new run: MacTest ---\r[       0][ERR] new\r"),
          "append keeps the old log and marks the new run");
    existing_file('TEXT', "cut li");
    clog_init("MacTest", CLOG_LVL_WARN);
    clog_shutdown();
    check(file_is("cut li\r--- new run: MacTest ---\r"),
          "a cut last line is ended before the mark");
    existing_file('TEXT', "x");
    clog_init("MacTest", CLOG_LVL_WARN);
    clog_shutdown();
    check(file_is("x\r--- new run: MacTest ---\r"),
          "even a line of one character");
    existing_file('TEXT', "old\r");
    clog_init("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghij", CLOG_LVL_WARN);
    clog_shutdown();
    check(file_is("old\r--- new run: ABCDEFGHIJKLMNOPQRSTUVWXYZabcde ---\r"),
          "a name is cut to 31");
    existing_file('TEXT', "old\r");
    g_short = 3;
    g_short_writes = 1;
    g_short_err = noErr;
    check(clog_init("MacTest", CLOG_LVL_WARN) == -1 && g_open == 0,
          "init fails when the run mark is cut short");
    existing_file('TEXT', "old\r");
    g_geteof_err = ioErr;
    refused("init fails when append cannot read the length");
    g_geteof_err = noErr;
    check(file_is("old\r"), "and leaves the log alone");

    existing_file('TEXT', "");
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0,
          "append mode takes an empty file");
    clog_shutdown();
    check(file_is("--- new run: MacTest ---\r"),
          "an empty file gets no empty line");
    clog_set_append(0);
}

/* The report of lost lines can itself fail.  Each case starts from a new
   log with one line written and one lost whole. */
static void lose_one(void)
{
    existing_file('TEXT', "");
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init to lose a line");
    CLOG_ERR("first");
    g_write_err = ioErr;
    CLOG_ERR("lost");
    g_write_err = noErr;
}

#define FIRST "[       0][ERR] first\r"
#define KEPT  "[       0][ERR] kept\r"
#define LOST1 "[       0][WRN] clog: lines lost: 1\r"
#define LOST2 "[       0][WRN] clog: lines lost: 2\r"

static void test_lost_report(void)
{
    /* MacTCP can move the file mark between writes */
    existing_file('TEXT', "");
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init for the report");
    CLOG_ERR("first");
    g_pos = 0;
    CLOG_ERR("kept");
    check(file_is(FIRST KEPT), "a line goes to the end of the file");
    lose_one();
    g_pos = 0;
    CLOG_ERR("kept");
    check(file_is(FIRST LOST1 KEPT), "and so does the report");

    /* The disk takes part of the report and none of the line */
    for (g_short_err = ioErr; ; g_short_err = noErr) {
        lose_one();
        g_short = 1;
        g_short_writes = 1;
        g_then_full = 1;
        CLOG_ERR("lost");
        g_then_full = 0;
        g_write_err = noErr;
        CLOG_ERR("kept");
        check(file_is(FIRST "[\r" LOST2 KEPT),
              "a cut report is repeated on a new line, with the count");
        if (g_short_err == noErr)
            break;
    }

    /* A report that got through ends the torn state */
    lose_one();
    g_short = 4;
    g_short_writes = 1;
    CLOG_ERR("kept");           /* the report is cut, the line is not */
    check(file_is(FIRST "[   \r" KEPT), "a line starts below a cut report");
    CLOG_ERR("kept");           /* reported */
    g_len = 0;
    g_write_err = ioErr;
    CLOG_ERR("lost");
    g_write_err = noErr;
    CLOG_ERR("kept");
    check(file_is(LOST1 KEPT), "no empty line after a later loss");

    /* and so does a new log */
    g_short = 4;
    g_short_writes = 1;
    CLOG_ERR("cut");
    g_write_err = ioErr;        /* shutdown cannot report it either */
    clog_init("MacTest", CLOG_LVL_WARN);
    CLOG_ERR("lost");
    g_write_err = noErr;
    CLOG_ERR("kept");
    check(file_is(LOST1 KEPT), "a new log starts with nothing torn");
    clog_shutdown();
}

#define STAMP "a stamp of thirty-one chars ok."

/* ticks * 50 must not overflow (16.6 days, with the Mac's 32-bit long).
   The host's long may be wider, so scale the case to it. */
static void test_long_uptime(void)
{
    unsigned long k = ULONG_MAX / 150 + 1;   /* 3k ticks is 50k ms */
    char want[96];
    long i;

    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init for uptime");
    g_ticks += 3 * k + 2;
    CLOG_ERR("late");
    g_file[g_len] = '\0';
    (void)sprintf(want, "[%8lu][ERR] late\r", 50 * k + 33);
    check(strcmp(g_file, want) == 0, "timestamp past the overflow point");

    /* the longest report, under a stamp of the full 31 characters and with a
       count of six digits: it must fit its buffer, or it brings strange bytes */
    clog_set_stamp(STAMP "cut");
    g_len = 0;
    g_short = 1;
    g_short_writes = 1;
    for (i = 0; i < 100000L; i++) {
        CLOG_ERR("cut, then lost");
        g_write_err = ioErr;
    }
    g_write_err = noErr;
    clog_shutdown();
    g_file[g_len] = '\0';
    (void)sprintf(want, "a\r" STAMP "[%8lu][WRN] clog: lines lost: 100000\r",
                  50 * k + 33);
    clog_set_stamp(NULL);
    check(strcmp(g_file, want) == 0, "a late report of many lines is whole");
}

/* a tick is 16 2/3 ms: each of the three rests */
static void test_each_tick(void)
{
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init for ticks");
    g_len = 0;
    g_ticks += 1;
    CLOG_ERR("1");
    g_ticks += 1;
    CLOG_ERR("2");
    g_ticks += 1;
    CLOG_ERR("3");
    g_ticks += 1;
    CLOG_ERR("4");
    clog_shutdown();
    check(file_is("[      16][ERR] 1\r[      33][ERR] 2\r"
                  "[      50][ERR] 3\r[      66][ERR] 4\r"),
          "one, two, three and four ticks after the start");
}

/* The start moves up past 65535 ticks: every time must still be ticks * 50 / 3 */
static void test_start_moves(void)
{
    static const unsigned long at[] =
        { 65535, 65536, 65537, 65539, 131071, 131075, 196610, 196612 };
    unsigned long from = g_ticks;
    char want[400], *w = want;
    size_t i;

    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init for long runs");
    g_len = 0;
    for (i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
        g_ticks = from + at[i];
        CLOG_ERR("t");
        w += sprintf(w, "[%8lu][ERR] t\r", at[i] * 50UL / 3UL);
    }
    clog_shutdown();
    check(file_is(want), "times stay exact as the start moves up");
}

/* clog_init must say no, and leave nothing open or written */
static void refused(const char *name)
{
    int writes = g_writes;

    check(clog_init("MacTest", CLOG_LVL_WARN) == -1, name);
    CLOG_ERR("lost");
    check(g_open == 0 && g_writes == writes,
          "nothing left open or written");
    clog_shutdown();
}

static void test_errors(void)
{
    g_exists = 0;
    g_create_err = ioErr;
    refused("init fails when the file cannot be created");
    g_create_err = noErr;

    existing_file('TEXT', "old log\r");
    g_open_err = ioErr;
    refused("init fails when the file cannot be opened");
    g_open_err = noErr;

    g_info_err = ioErr;
    refused("init fails when the file's type cannot be read");
    check(file_is("old log\r"), "and leaves the file alone");
    g_info_err = noErr;

    g_eof_err = ioErr;
    refused("init fails when the file cannot be emptied");
    g_eof_err = noErr;

    g_vref_err = rfNumErr;
    refused("init fails when the volume cannot be found");
    g_vref_err = noErr;

    clog_set_append(1);
    g_seek_err = ioErr;
    refused("init fails when append cannot seek to the end");
    g_seek_err = noErr;
    clog_set_append(0);

    g_locked = 1;
    check(clog_init("MacTest", CLOG_LVL_WARN) == -1 && g_open == 0,
          "init refuses a locked file");
    clog_set_append(1);
    check(clog_init("MacTest", CLOG_LVL_WARN) == -1 && g_open == 0,
          "init refuses a locked file in append mode");
    clog_set_append(0);
    g_locked = 0;
    check(file_is("old log\r"), "locked file left intact");
}

static void test_write_errors(void)
{
    /* A full disk loses the line, but not the log */
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init for write errors");
    g_write_err = ioErr;
    CLOG_ERR("lost");
    CLOG_ERR("lost");           /* the report fails too: the count stays */
    g_write_err = noErr;
    CLOG_ERR("kept");
    CLOG_ERR("more");
    check(file_is("[       0][WRN] clog: lines lost: 2\r"
                  "[       0][ERR] kept\r[       0][ERR] more\r"),
          "lost lines are counted and reported once");

    /* Part of a line lands: the report starts on a line of its own.  A short
       write counts whether or not it comes with an error. */
    for (g_short_err = ioErr; ; g_short_err = noErr) {
        g_len = 0;
        g_short = 1;
        CLOG_ERR("cut");
        g_short = 0;
        CLOG_ERR("kept");
        check(file_is("[\r[       0][WRN] clog: lines lost: 1\r"
                      "[       0][ERR] kept\r"),
              "short write is reported on a new line");
        if (g_short_err == noErr)
            break;
    }

    g_write_err = ioErr;
    CLOG_ERR("lost");
    g_write_err = noErr;
    clog_init("MacTest", CLOG_LVL_WARN);
    CLOG_ERR("fresh");
    check(file_is("[       0][ERR] fresh\r"), "a new log starts at none lost");
    clog_shutdown();
    check(g_open == 0, "file closed");
}

static void test_flush_modes(void)
{
    static const int modes[] = { CLOG_FLUSH_NONE, CLOG_FLUSH_ALL };
    int i;

    for (i = 0; i < 2; i++) {
        int before, vol;

        clog_set_flush(modes[i]);
        clog_init("MacTest", CLOG_LVL_DBG);
        before = g_flushes;
        vol = g_vol_flushes;
        CLOG_ERR("e");
        CLOG_DEBUG("d");
        check(g_flushes - before == i * 2,
              i ? "flush_all flushes every line" : "flush_none never flushes");
        check(g_vol_flushes - vol == i * 2,
              i ? "and the volume with each" : "nor the volume");
        if (i)
            check(g_flushed_ref == REF && g_flushed_vol == VOLUME &&
                  g_pending == ON_DISK,
                  "the log's file, then the log's volume");
        g_flushed_vol = 0;
        clog_shutdown();
        check(g_flushed_vol == VOLUME && g_pending == ON_DISK,
              "shutdown flushes the log's volume, after the close");
        check(g_vol_flushes - vol == i * 2 + 1,
              "shutdown flushes the volume");
    }

    clog_init("MacTest", CLOG_LVL_DBG);
    g_write_err = ioErr;
    CLOG_ERR("lost");
    g_write_err = noErr;
    check(g_pending == ON_DISK, "a lost line still takes those before it to disk");
    clog_shutdown();
    clog_set_flush(CLOG_FLUSH_NONE);
}

/* A lost line's report goes to disk as a warning does */
static void test_report_flushed(void)
{
    int mode;

    for (mode = CLOG_FLUSH_NONE; mode <= CLOG_FLUSH_ERRORS; mode++) {
        int before;

        clog_set_flush(mode);
        existing_file('TEXT', "");
        clog_init("MacTest", CLOG_LVL_INFO);
        g_write_err = ioErr;
        CLOG_INFO("lost");
        g_write_err = noErr;
        before = g_flushes;
        clog_shutdown();
        check(g_flushes - before == (mode != CLOG_FLUSH_NONE),
              "the report is flushed under a flush mode only");
    }
    clog_set_flush(CLOG_FLUSH_NONE);
}

static void shutdown_sink(const char *msg, int len, void *user_data)
{
    (void)msg; (void)len; (void)user_data;
    clog_shutdown();
}

static void test_sink_shutdown(void)
{
    int writes;

    clog_init("MacTest", CLOG_LVL_WARN);
    writes = g_writes;
    clog_set_network_sink(shutdown_sink, NULL);
    CLOG_ERR("gone");
    check(g_writes == writes && g_open == 0,
          "no write to a file the sink closed");
    clog_set_network_sink(NULL, NULL);
}

/* A line lost at the very end of a run */
static void test_lost_at_end(void)
{
    int writes;

    lose_one();
    g_ticks += 3;
    clog_shutdown();
    g_ticks -= 3;
    check(file_is(FIRST "[      50][WRN] clog: lines lost: 1\r"),
          "shutdown reports a lost line, with its own time");

    lose_one();
    g_write_err = ioErr;
    writes = g_writes;
    clog_shutdown();
    g_write_err = noErr;
    check(g_writes == writes + 1 && g_open == 0 && file_is(FIRST),
          "it tries once, and closes anyway");
}

static char g_sunk[400];
static int g_sunk_kept;

/* Shuts the log down, then reads its line again */
static void shutdown_keeping_sink(const char *msg, int len, void *user_data)
{
    (void)user_data;
    memcpy(g_sunk, msg, (size_t)len + 1);
    g_write_err = noErr;        /* so that shutdown's report gets through */
    clog_shutdown();
    g_sunk_kept = strcmp(g_sunk, msg) == 0;
}

static void test_sink_shutdown_after_loss(void)
{
    lose_one();
    clog_set_network_sink(shutdown_keeping_sink, NULL);
    g_write_err = ioErr;
    CLOG_ERR("lost");           /* the report fails before the sink */
    check(g_sunk_kept && file_is(FIRST LOST1),
          "the report leaves the sink's line alone");
    clog_set_network_sink(NULL, NULL);
}

/* A sink that opens a new log, or not, and then logs */
static int g_reinit, g_sink_calls;

static void logging_sink(const char *msg, int len, void *user_data)
{
    (void)msg; (void)len; (void)user_data;
    if (++g_sink_calls > 3)     /* stop a runaway recursion */
        return;
    if (g_reinit)
        clog_init("MacTest", CLOG_LVL_WARN);
    CLOG_ERR("from the sink");
}

static void test_sink_reentry(void)
{
    for (g_reinit = 0; g_reinit < 2; g_reinit++) {
        existing_file('TEXT', "");
        clog_init("MacTest", CLOG_LVL_WARN);
        g_sink_calls = 0;
        clog_set_network_sink(logging_sink, NULL);
        CLOG_ERR("first");
        check(g_sink_calls == 1 && g_open == 1 &&
              file_is(g_reinit ? "" : FIRST),
              g_reinit ? "a new log gets no line of the run before it"
                       : "a log call inside the sink is dropped");
        clog_set_network_sink(NULL, NULL);
        CLOG_ERR("kept");
        check(file_is(g_reinit ? KEPT : FIRST KEPT), "and later lines are not");
        clog_shutdown();
    }
}

static int name_is(const char *want)
{
    return g_name[0] == strlen(want) &&
           memcmp(g_name + 1, want, strlen(want)) == 0;
}

static void test_file_names(void)
{
    g_exists = 0;
    clog_init("MacTest", CLOG_LVL_WARN);
    check(name_is("MacTest Log"), "default name is the app's plus Log");
    check(g_type == (OSType)'TEXT' && g_creator == (OSType)'CLog',
          "a new file is a text file of clog's");
    clog_shutdown();

    clog_init("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghij", CLOG_LVL_WARN);
    check(name_is("ABCDEFGHIJKLMNOPQRSTUVWXYZa Log") && g_name[0] == 31,
          "long default name cut to HFS's 31 characters");
    clog_shutdown();

    clog_set_file("Other Log");
    clog_init("MacTest", CLOG_LVL_WARN);
    check(name_is("Other Log"), "clog_set_file names the file");
    clog_shutdown();
    clog_set_file(NULL);
    clog_init("MacTest", CLOG_LVL_WARN);
    check(name_is("MacTest Log"), "and NULL returns to the default");
    clog_shutdown();
}

/* A name over 255 characters must not be cut: that is another file */
static void test_too_long_name(void)
{
    char name[257];
    int creates = g_creates;

    memset(name, 'n', 256);
    name[256] = '\0';
    existing_file('TEXT', "another log\r");
    clog_set_file(name);
    refused("init refuses a name over 255 characters");
    check(g_creates == creates && file_is("another log\r"),
          "and touches no file");
    name[255] = '\0';
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0 && g_name[0] == 255,
          "255 characters are passed on");
    clog_shutdown();
    clog_set_file(NULL);
}

/* A line that was written but not flushed counts as lost */
static void flush_fails(OSErr *err, const char *name)
{
    g_len = 0;
    *err = ioErr;
    CLOG_ERR("one");
    /* cppcheck-suppress redundantAssignment ; the call above reads it */
    *err = noErr;
    CLOG_ERR("two");
    CLOG_ERR("three");
    check(file_is("[       0][ERR] one\r[       0][WRN] clog: lines lost: 1\r"
                  "[       0][ERR] two\r[       0][ERR] three\r"), name);
}

static void test_flush_errors(void)
{
    existing_file('TEXT', "");
    clog_set_flush(CLOG_FLUSH_ALL);
    clog_init("MacTest", CLOG_LVL_WARN);
    flush_fails(&g_flush_err, "a failed file flush counts the line");
    flush_fails(&g_vol_err, "a failed volume flush counts the line");

    g_len = 0;
    g_write_err = g_flush_err = ioErr;
    CLOG_ERR("one");
    g_write_err = g_flush_err = noErr;
    CLOG_ERR("two");
    check(file_is("[       0][WRN] clog: lines lost: 1\r"
                  "[       0][ERR] two\r"),
          "a line that fails twice counts once");
    clog_shutdown();
    clog_set_flush(CLOG_FLUSH_NONE);
}

/* A call that fails must not cost bytes that are already in the file */
static void test_no_overwrite(void)
{
    existing_file('TEXT', "old log\r");
    clog_set_append(1);
    g_read_err = ioErr;
    refused("init fails when the last byte cannot be read");
    g_read_err = noErr;
    check(file_is("old log\r"), "and the old log keeps its last byte");
    clog_set_append(0);

    lose_one();
    g_pos = 0;                  /* MacTCP moved the mark, and the seek fails */
    g_seek_err = ioErr;
    CLOG_ERR("lost");
    g_seek_err = noErr;
    check(file_is(FIRST), "no write where a failed seek left the mark");
    CLOG_ERR("kept");
    check(file_is(FIRST LOST2 KEPT), "and the line counts as lost");
    clog_shutdown();
}

/* Nothing can be told of a failed close: it must only not be in the way */
static void test_close_fails(void)
{
    int vol;

    existing_file('TEXT', "");
    clog_init("MacTest", CLOG_LVL_WARN);
    vol = g_vol_flushes;
    g_close_err = ioErr;
    clog_shutdown();
    g_close_err = noErr;
    check(g_vol_flushes == vol + 1 && g_open == 0,
          "the volume is flushed although the close failed");
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "and a new log opens");
    clog_shutdown();
}

static void test_reinit_and_null(void)
{
    existing_file('TEXT', "");
    check(clog_set_level(CLOG_LVL_ERR) == -1, "set_level before init is -1");
    clog_init("MacTest", CLOG_LVL_WARN);
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0 && g_open == 1,
          "init twice keeps one file open");
    check(clog_set_level(CLOG_LVL_DEBUG) == 0, "set_level after init is 0");
    check(clog_init(NULL, CLOG_LVL_WARN) == -1 && g_open == 0,
          "init(NULL) shuts the open log");
}

int main(void)
{
    char big[600];

    clog_set_flush(CLOG_FLUSH_ERRORS);
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init");

    CLOG_INFO("quiet %d", 1);
    CLOG_DEBUG("quiet %d", 2);
    check(g_writes == 0 && g_flushes == 0,
          "lines below the level cost no disk work");

    dirty_stack();
    CLOG_WARN("careful %d", 3);
    check(g_completion == NULL, "no completion routine for the flush to call");
    check(g_count_before == 0, "the count starts at 0, not as the stack held it");
    CLOG_ERR("broken %d", 4);
    check(g_writes == 2 && g_flushes == 2, "warnings and errors are flushed");
    g_file[g_len] = '\0';
    check(strstr(g_file, "[       0][WRN] careful 3\r") != NULL, "line format");

    memset(big, 'x', sizeof(big));  /* no NUL: the precisions bound it */
    g_len = 0;
    CLOG_ERR("%.600s", big);
    check(g_len == 384 && g_file[383] == '\r', "long line cut to the buffer");
    g_len = 0;                  /* 383 characters fit, and no more */
    CLOG_ERR("%.368s", big);
    check(g_len == 384 && g_file[383] == '\r', "and at exactly one too many");

    clog_shutdown();

    test_existing_files();
    test_append();
    test_lost_report();
    test_long_uptime();
    test_each_tick();
    test_start_moves();
    test_errors();
    test_write_errors();
    test_flush_modes();
    test_report_flushed();
    test_sink_shutdown();
    test_lost_at_end();
    test_sink_shutdown_after_loss();
    test_sink_reentry();
    test_reinit_and_null();
    test_file_names();
    test_too_long_name();
    test_flush_errors();
    test_no_overwrite();
    test_close_fails();
    return failures ? 1 : 0;
}
