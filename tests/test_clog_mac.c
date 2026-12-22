/*
 * test_clog_mac.c -- the Mac backend on the build host, over a fake File
 * Manager that counts the disk work each call costs.
 */

#include "clog.h"

#include <stdio.h>
#include <string.h>

#include <Files.h>
#include <Timer.h>

static char g_file[4096];
static long g_len;
static int g_writes, g_flushes;
static int failures;

unsigned long TickCount(void) { return 60; }
OSErr Create(const unsigned char *n, short v, long c, long t)
{ (void)n; (void)v; (void)c; (void)t; return noErr; }
OSErr FSOpen(const unsigned char *n, short v, short *ref)
{ (void)n; (void)v; *ref = 1; return noErr; }
OSErr FSClose(short ref) { (void)ref; return noErr; }
OSErr SetFPos(short ref, short mode, long off)
{ (void)ref; (void)mode; (void)off; return noErr; }
OSErr SetEOF(short ref, long eof) { (void)ref; g_len = eof; return noErr; }
OSErr FlushVol(const unsigned char *n, short v)
{ (void)n; (void)v; return noErr; }
OSErr PBFlushFileSync(ParamBlockRec *pb)
{ (void)pb; g_flushes++; return noErr; }
OSErr FSWrite(short ref, long *count, const void *buf)
{
    (void)ref;
    g_writes++;
    if (g_len + *count < (long)sizeof(g_file)) {
        memcpy(g_file + g_len, buf, (size_t)*count);
        g_len += *count;
    }
    return noErr;
}

static void check(int ok, const char *name)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) failures++;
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
    return failures ? 1 : 0;
}
