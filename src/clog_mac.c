/*
 * clog_mac.c — Classic Mac implementation (File Manager)
 *
 * Output: File Manager (Create/FSOpen/FSWrite/FSClose)
 * Timestamp: TickCount() delta from init, converted to ms
 */

/* Retro68 newlib needs C99 visibility for vsnprintf */
#define _ISOC99_SOURCE

#include "clog.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <Files.h>
#include <Memory.h>
#include <Timer.h>

/* Buffer for formatted log output.  384 bytes provides ~350 chars of
 * message body after the prefix — sufficient for any realistic log
 * message.  Retro68's newlib provides vsnprintf for bounded writes. */
#define CLOG_BUF_SIZE 384

static struct {
    char              app_name[32];
    ClogLevel         min_level;
    int               initialized;
    unsigned long     start_ticks;
    short             ref_num;
    const char       *custom_file;
    int               append;
    int               flush_mode;
    ClogNetworkSink   net_sink;
    void             *net_sink_data;
} clog_state;

int clog_init(const char *app_name, ClogLevel level)
{
    OSErr err;
    const char *fname;
    Str255 pname;
    int len;
    FInfo info;

    if (app_name == NULL)
        return -1;

    if (clog_state.initialized)
        clog_shutdown();

    strncpy(clog_state.app_name, app_name, 31);
    clog_state.app_name[31] = '\0';
    clog_state.min_level = level;

    fname = (clog_state.custom_file != NULL)
          ? clog_state.custom_file
          : clog_state.app_name;

    /* Convert C string to Pascal string */
    len = (int)strlen(fname);
    if (len > 255) len = 255;
    pname[0] = (unsigned char)len;
    memcpy(&pname[1], fname, (size_t)len);

    /* Create file, or check that an existing one is a text log: the default
       name is the application's own, and truncating the application would
       destroy its data fork (the code, on PowerPC).  Carbon dropped the classic
       Create/FSOpen (open-by-name); the HFS variants HCreate/HOpenDF take
       vRefNum + dirID (0/0 = default directory) and exist on classic too. */
#if TARGET_API_MAC_CARBON
    err = HCreate(0, 0, pname, 'CLog', 'TEXT');
    if (err == dupFNErr) {
        err = HGetFInfo(0, 0, pname, &info);
        if (err == noErr && info.fdType != 'TEXT')
            return -1;
    }
    if (err != noErr)
        return -1;

    err = HOpenDF(0, 0, pname, fsRdWrPerm, &clog_state.ref_num);
    if (err != noErr)
        return -1;
#else
    err = Create(pname, 0, 'CLog', 'TEXT');
    if (err == dupFNErr) {
        err = GetFInfo(pname, 0, &info);
        if (err == noErr && info.fdType != 'TEXT')
            return -1;
    }
    if (err != noErr)
        return -1;

    /* Open file */
    err = FSOpen(pname, 0, &clog_state.ref_num);
    if (err != noErr)
        return -1;
#endif

    if (clog_state.append) {
        /* Seek to end to preserve existing content */
        SetFPos(clog_state.ref_num, fsFromLEOF, 0);
    } else {
        /* Truncate to zero for fresh log */
        SetEOF(clog_state.ref_num, 0);
    }

    clog_state.start_ticks = TickCount();
    clog_state.initialized = 1;
    return 0;
}

void clog_shutdown(void)
{
    if (!clog_state.initialized)
        return;

    FSClose(clog_state.ref_num);
    FlushVol(NULL, 0);
    clog_state.ref_num = 0;
    clog_state.initialized = 0;
}

int clog_set_append(int enable)
{
    if (clog_state.initialized)
        return -1;
    clog_state.append = enable;
    return 0;
}

void clog_set_level(ClogLevel level)
{
    clog_state.min_level = level;
}

int clog_set_file(const char *filename)
{
    if (clog_state.initialized)
        return -1;
    clog_state.custom_file = filename;
    return 0;
}

int clog_set_flush(int mode)
{
    if (clog_state.initialized)
        return -1;
    clog_state.flush_mode = mode;
    return 0;
}

void clog_set_network_sink(ClogNetworkSink fn, void *user_data)
{
    clog_state.net_sink = fn;
    clog_state.net_sink_data = user_data;
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    static char buf[CLOG_BUF_SIZE];
    static volatile int in_write = 0; /* reentrancy guard, not thread-safe */
    unsigned long ticks;
    unsigned long ms;
    const char *lvl;
    int prefix_len;
    int body_len;
    int msg_len;
    long count;
    va_list ap;

    if (in_write)
        return;
    if (!clog_state.initialized)
        return;
    if (level > clog_state.min_level)
        return;

    in_write = 1;

    /* TickCount is 1/60th second; ms = ticks * 50 / 3, split so that the
       multiplication cannot overflow */
    ticks = TickCount() - clog_state.start_ticks;
    ms = ticks / 3UL * 50UL + ticks % 3UL * 50UL / 3UL;

    lvl = clog_level_name(level);

    prefix_len = snprintf(buf, CLOG_BUF_SIZE, "[%lu][%s] ", ms, lvl);
    if (prefix_len < 0 || prefix_len >= CLOG_BUF_SIZE) {
        in_write = 0;
        return;
    }

    va_start(ap, fmt);
    {
        int avail = CLOG_BUF_SIZE - prefix_len;
        body_len = vsnprintf(buf + prefix_len, (size_t)avail, fmt, ap);
        /* vsnprintf returns chars that would be written; cap to buffer */
        if (body_len < 0) body_len = 0;
        if (body_len >= avail) body_len = avail - 1;
        msg_len = prefix_len + body_len;
    }
    va_end(ap);
    buf[msg_len] = '\0';

    /* Send to network sink before file write (survives crashes) */
    if (clog_state.net_sink) {
        clog_state.net_sink(buf, msg_len, clog_state.net_sink_data);
    }

    /* Append Classic Mac line ending (\r only, not \r\n) */
    buf[msg_len] = '\r';
    msg_len += 1;

    /* Write immediately (no buffering).
     * SetFPos to EOF before each write — without this, MacTCP async I/O
     * on PPC can interfere with the file mark, causing silent data loss. */
    count = (long)msg_len;
    SetFPos(clog_state.ref_num, fsFromLEOF, 0);
    FSWrite(clog_state.ref_num, &count, buf);

    /* Flush to disk if requested.  PBFlushFileSync forces the access path
     * buffer to the volume; FlushVol then updates volume catalog metadata.
     * Inside Macintosh IV: "There's no guarantee that any bytes have been
     * written until FlushVol is called." */
    if (clog_state.flush_mode == CLOG_FLUSH_ALL ||
        (clog_state.flush_mode == CLOG_FLUSH_ERRORS &&
         level <= CLOG_LVL_WARN)) {
        ParamBlockRec pb;
        pb.ioParam.ioRefNum = clog_state.ref_num;
        PBFlushFileSync(&pb);
        FlushVol(NULL, 0);
    }

    in_write = 0;
}

const char *clog_level_name(ClogLevel level)
{
    switch (level) {
    case CLOG_LVL_ERR:  return "ERR";
    case CLOG_LVL_WARN: return "WRN";
    case CLOG_LVL_INFO: return "INF";
    case CLOG_LVL_DBG:  return "DBG";
    default:            return "???";
    }
}
