/*
 * test_clog_mac.c -- the Mac backend on the build host, over a fake File
 * Manager that counts the disk work each call costs.
 */

#include "clog.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <Files.h>
#include <Timer.h>

/* The fake volume holds one file */
static char g_file[4096];
static long g_len, g_pos;
static int g_exists;
static OSType g_type;
static int g_writes, g_flushes;
static int failures;
static unsigned long g_ticks = 60;

unsigned long TickCount(void) { return g_ticks; }
OSErr Create(const unsigned char *n, short v, long c, long t)
{
    (void)n; (void)v; (void)c;
    if (g_exists) return dupFNErr;
    g_exists = 1;
    g_type = (OSType)t;
    g_len = 0;
    return noErr;
}
OSErr FSOpen(const unsigned char *n, short v, short *ref)
{
    (void)n; (void)v;
    if (!g_exists) return fnfErr;
    *ref = 1;
    g_pos = 0;
    return noErr;
}
OSErr GetFInfo(const unsigned char *n, short v, FInfo *info)
{
    (void)n; (void)v;
    if (!g_exists) return fnfErr;
    info->fdType = g_type;
    return noErr;
}
OSErr HCreate(short v, long d, const unsigned char *n, long c, long t)
{ (void)d; return Create(n, v, c, t); }
OSErr HOpenDF(short v, long d, const unsigned char *n, char p, short *ref)
{ (void)d; (void)p; return FSOpen(n, v, ref); }
OSErr HGetFInfo(short v, long d, const unsigned char *n, FInfo *info)
{ (void)d; return GetFInfo(n, v, info); }
OSErr FSClose(short ref) { (void)ref; return noErr; }
OSErr SetFPos(short ref, short mode, long off)
{
    (void)ref;
    g_pos = (mode == fsFromLEOF) ? g_len + off : off;
    return noErr;
}
OSErr SetEOF(short ref, long eof)
{
    (void)ref;
    g_len = eof;
    if (g_pos > g_len) g_pos = g_len;
    return noErr;
}
OSErr FlushVol(const unsigned char *n, short v)
{ (void)n; (void)v; return noErr; }
OSErr PBFlushFileSync(ParamBlockRec *pb)
{ (void)pb; g_flushes++; return noErr; }
OSErr FSWrite(short ref, long *count, const void *buf)
{
    (void)ref;
    g_writes++;
    if (g_pos + *count < (long)sizeof(g_file)) {
        memcpy(g_file + g_pos, buf, (size_t)*count);
        g_pos += *count;
        if (g_pos > g_len) g_len = g_pos;
    }
    return noErr;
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

/* The default log name is the app's own: never open a non-TEXT file */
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

static void test_append(void)
{
    existing_file('TEXT', "old log\r");
    clog_set_append(1);
    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init in append mode");
    CLOG_ERR("new");
    clog_shutdown();
    check(file_is("old log\r[0][ERR] new\r"), "append keeps the old log");
    clog_set_append(0);
}

/* ticks * 50 must not overflow (16.6 days, with the Mac's 32-bit long).
   The host's long may be wider, so scale the case to it. */
static void test_long_uptime(void)
{
    unsigned long k = ULONG_MAX / 150 + 1;   /* 3k ticks is 50k ms */
    char want[64];

    check(clog_init("MacTest", CLOG_LVL_WARN) == 0, "init for uptime");
    g_ticks += 3 * k + 2;
    CLOG_ERR("late");
    g_file[g_len] = '\0';
    sprintf(want, "[%lu][ERR] late\r", 50 * k + 33);
    check(strcmp(g_file, want) == 0, "timestamp past the overflow point");
    clog_shutdown();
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

    CLOG_WARN("careful %d", 3);
    CLOG_ERR("broken %d", 4);
    check(g_writes == 2 && g_flushes == 2, "warnings and errors are flushed");
    g_file[g_len] = '\0';
    check(strstr(g_file, "[0][WRN] careful 3\r") != NULL, "line format");

    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    g_len = 0;
    CLOG_ERR("%s", big);
    check(g_len == 384 && g_file[383] == '\r', "long line cut to the buffer");

    clog_shutdown();

    test_existing_files();
    test_append();
    test_long_uptime();
    return failures ? 1 : 0;
}
