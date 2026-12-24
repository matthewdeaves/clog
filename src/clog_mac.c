/* clog_mac.c — Classic Mac and Carbon: File Manager output, TickCount()
   timestamps in ms from clog_init */

/* Retro68 newlib needs C99 visibility for vsnprintf */
#define _ISOC99_SOURCE

#include "clog_common.h"

#include <string.h>

#include <Files.h>
#include <Timer.h>

/* One line: the prefix and about 350 characters of message */
#define CLOG_BUF_SIZE 384

static char buf[CLOG_BUF_SIZE];

static struct {
    char              app_name[32];
    unsigned long     start_ticks;
    short             ref_num;
    int               torn;             /* a lost line was partly written */
} clog_state;

/* Create the file, or check that an existing one is a text log: truncating an
   application would destroy its data fork (the code, on PowerPC).  Then open
   it.  Carbon dropped the classic open-by-name calls; the HFS ones take
   vRefNum + dirID (0/0 = default directory). */
static OSErr open_log(ConstStr255Param pname)
{
    OSErr err;
    FInfo info;

#if TARGET_API_MAC_CARBON
    err = HCreate(0, 0, pname, 'CLog', 'TEXT');
    if (err == dupFNErr)
        err = HGetFInfo(0, 0, pname, &info);
    else
        info.fdType = 'TEXT';
#else
    err = Create(pname, 0, 'CLog', 'TEXT');
    if (err == dupFNErr)
        err = GetFInfo(pname, 0, &info);
    else
        info.fdType = 'TEXT';
#endif
    if (err != noErr)
        return err;
    if (info.fdType != 'TEXT')
        return dupFNErr;

#if TARGET_API_MAC_CARBON
    return HOpenDF(0, 0, pname, fsRdWrPerm, &clog_state.ref_num);
#else
    return FSOpen(pname, 0, &clog_state.ref_num);
#endif
}

int clog_init(const char *app_name, ClogLevel level)
{
    const char *fname;
    char default_name[32];              /* HFS names have 31 characters */
    Str255 pname;
    OSErr err;
    int len;

    if (clog_cfg.initialized)
        clog_shutdown();

    if (app_name == NULL)
        return -1;

    strncpy(clog_state.app_name, app_name, 31);
    clog_state.app_name[31] = '\0';
    clog_cfg.min_level = level;

    /* "<app> Log", so as not to be the application's own name */
    fname = clog_cfg.custom_file;
    if (fname == NULL) {
        snprintf(default_name, sizeof(default_name), "%.27s Log",
                 clog_state.app_name);
        fname = default_name;
    }

    /* As a Pascal string.  A cut name could be another file's. */
    if (strlen(fname) > 255)
        return -1;
    len = (int)strlen(fname);
    pname[0] = (unsigned char)len;
    memcpy(&pname[1], fname, (size_t)len);

    if (open_log(pname) != noErr)
        return -1;

    /* Append: seek to the end.  Otherwise: empty the file. */
    err = clog_cfg.append ? SetFPos(clog_state.ref_num, fsFromLEOF, 0)
                          : SetEOF(clog_state.ref_num, 0);
    if (err != noErr) {
        FSClose(clog_state.ref_num);
        return -1;
    }

    if (clog_cfg.append) {
        char mark[64];
        long count = (long)snprintf(mark, sizeof(mark), CLOG_RUN_MARK "\r",
                                    clog_state.app_name);
        /* a locked file opens, read-only: this is where that shows */
        if (FSWrite(clog_state.ref_num, &count, mark) != noErr) {
            FSClose(clog_state.ref_num);
            return -1;
        }
    }

    clog_cfg.lost = 0;
    clog_state.torn = 0;
    clog_state.start_ticks = TickCount();
    clog_cfg.initialized = 1;
    return 0;
}

void clog_shutdown(void)
{
    if (!clog_cfg.initialized)
        return;

    FSClose(clog_state.ref_num);
    FlushVol(NULL, 0);
    clog_state.ref_num = 0;
    clog_cfg.initialized = 0;
}

/* Say how many lines were lost.  It uses buf, so call it before the next
   line is built. */
static void report_lost(unsigned long ms)
{
    long len, count;

    len = (long)snprintf(buf, CLOG_BUF_SIZE, "%s" CLOG_LOST_LINE "\r",
                         clog_state.torn ? "\r" : "", ms, clog_cfg.lost);
    count = len;
    SetFPos(clog_state.ref_num, fsFromLEOF, 0);
    if (FSWrite(clog_state.ref_num, &count, buf) == noErr && count == len) {
        clog_cfg.lost = 0;
        clog_state.torn = 0;
    } else if (count > 0) {
        clog_state.torn = 1;
    }
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    unsigned long ticks;
    unsigned long ms;
    int msg_len;
    int failed = 0;
    long count;

    if (CLOG_SKIP(level))
        return;

    clog_in_write = 1;

    /* 1/60 s ticks: ms = ticks * 50 / 3, split so it cannot overflow */
    ticks = TickCount() - clog_state.start_ticks;
    ms = ticks / 3UL * 50UL + ticks % 3UL * 50UL / 3UL;

    if (clog_cfg.lost)
        report_lost(ms);

    CLOG_FORMAT_LINE(buf, CLOG_BUF_SIZE, ms, level, fmt, msg_len);
    /* the sink may have shut the log down */
    if (!clog_cfg.initialized) {
        clog_in_write = 0;
        return;
    }

    /* Append Classic Mac line ending (\r only, not \r\n) */
    buf[msg_len] = '\r';
    msg_len += 1;

    /* Seek to EOF before each write: on PPC, MacTCP async I/O can move the
     * file mark, and data is then silently lost. */
    count = (long)msg_len;
    SetFPos(clog_state.ref_num, fsFromLEOF, 0);
    if (FSWrite(clog_state.ref_num, &count, buf) != noErr ||
        count != msg_len) {
        failed = 1;
        if (count > 0)
            clog_state.torn = 1;
    }

    /* PBFlushFileSync writes the file's buffer; FlushVol the catalogue, and
     * until then no byte is sure to be written (Inside Macintosh IV). */
    if (CLOG_WANTS_FLUSH(level)) {
        ParamBlockRec pb;
        pb.ioParam.ioRefNum = clog_state.ref_num;
        if (PBFlushFileSync(&pb) != noErr)
            failed = 1;
        if (FlushVol(NULL, 0) != noErr)
            failed = 1;
    }

    if (failed)
        clog_cfg.lost++;

    clog_in_write = 0;
}
