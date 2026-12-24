/* clog_mac.c — Classic Mac and Carbon: File Manager, ms from TickCount() */
/* Retro68 newlib needs C99 visibility for vsnprintf */
#define _ISOC99_SOURCE

#include "clog_common.h"

#include <string.h>

#include <Files.h>
#include <Timer.h>

#define CLOG_BUF_SIZE 384               /* prefix and about 350 of message */
static char buf[CLOG_BUF_SIZE];

static struct {
    char              app_name[32];
    unsigned long     start_ticks;
    short             ref_num;
    short             vref;             /* the log's volume */
} clog_state;

/* 1/60 s ticks to ms: * 50 / 3, split so that the product cannot overflow.
   The result wraps after 49.7 days. */
#define TICKS_MS(t) ((t) / 3UL * 50UL + (t) % 3UL * 50UL / 3UL)

/* Create the file, or check that an existing one is a text log (truncating an
   application would destroy its code on PowerPC), then open it.  Carbon has
   only the HFS calls: vRefNum + dirID 0/0 is the default directory. */
static OSErr open_log(ConstStr255Param pname)
{
    OSErr err;
    FInfo info;

    info.fdType = 'TEXT';               /* as a new file is */
#if TARGET_API_MAC_CARBON
    err = HCreate(0, 0, pname, 'CLog', 'TEXT');
    if (err == dupFNErr)
        err = HGetFInfo(0, 0, pname, &info);
#else
    err = Create(pname, 0, 'CLog', 'TEXT');
    if (err == dupFNErr)
        err = GetFInfo(pname, 0, &info);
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

/* Appending: go to the end of the file and write the run mark */
static OSErr mark_run(void)
{
    char mark[64];
    char last = '\r';
    long count = 1, size = 0;
    OSErr err;

    /* Was the last line cut?  A failed call ends it here: a byte not read
       leaves the mark before the end, where the run mark would overwrite. */
    err = SetFPos(clog_state.ref_num, fsFromLEOF, 0);
    if (err == noErr)
        err = GetEOF(clog_state.ref_num, &size);
    if (err == noErr && size > 0) {     /* an empty file refuses the seek */
        err = SetFPos(clog_state.ref_num, fsFromLEOF, -1);
        if (err == noErr)
            err = FSRead(clog_state.ref_num, &count, &last);
    }
    if (err != noErr)
        return err;
    count = (long)snprintf(mark, sizeof(mark), CLOG_RUN_MARK "\r",
                           last == '\r' ? "" : "\r", clog_state.app_name);
    /* a locked file opens, read-only: this is where that shows */
    return FSWrite(clog_state.ref_num, &count, mark);
}

/* Not in buf: a sink that shuts the log down is still reading it */
static void report_lost(unsigned long ms)
{
    char line[64];
    long len, count;

    count = len = (long)snprintf(line, sizeof(line), "%s" CLOG_LOST_LINE "\r",
                         clog_cfg.torn ? "\r" : "", ms, clog_cfg.lost);
    if (SetFPos(clog_state.ref_num, fsFromLEOF, 0) != noErr)
        return;                         /* the mark could be anywhere */
    if (FSWrite(clog_state.ref_num, &count, line) == noErr && count == len) {
        clog_cfg.lost = clog_cfg.torn = 0;
    } else if (count > 0) {
        clog_cfg.torn = 1;
    }
}

int clog_init(const char *app_name, ClogLevel level)
{
    const char *fname;
    char default_name[32];              /* HFS names have 31 characters */
    Str255 pname;
    OSErr err;
    size_t len;

    if (clog_cfg.initialized)
        clog_shutdown();

    if (app_name == NULL)
        return -1;

    strncpy(clog_state.app_name, app_name, 31);
    clog_state.app_name[31] = '\0';
    clog_cfg.min_level = level;

    /* not the application's own name */
    fname = clog_cfg.custom_file;
    if (fname == NULL) {
        snprintf(default_name, sizeof(default_name), "%.27s Log",
                 clog_state.app_name);
        fname = default_name;
    }

    /* As a Pascal string.  A cut name could be another file's. */
    len = strlen(fname);
    if (len > 255)
        return -1;
    pname[0] = (unsigned char)len;
    memcpy(&pname[1], fname, len);

    if (open_log(pname) != noErr)
        return -1;

    /* The volume is for FlushVol.  Then append, or empty the file. */
    err = GetVRefNum(clog_state.ref_num, &clog_state.vref);
    if (err == noErr)
        err = clog_cfg.append ? mark_run() : SetEOF(clog_state.ref_num, 0);
    if (err != noErr) {
        FSClose(clog_state.ref_num);
        return -1;
    }

    clog_cfg.lost = clog_cfg.torn = 0;
    clog_state.start_ticks = TickCount();
    clog_cfg.initialized = 1;
    return 0;
}

void clog_shutdown(void)
{
    unsigned long ticks;

    if (!clog_cfg.initialized)
        return;

    if (clog_cfg.lost) {
        ticks = TickCount() - clog_state.start_ticks;
        report_lost(TICKS_MS(ticks));
    }
    FSClose(clog_state.ref_num);
    FlushVol(NULL, clog_state.vref);
    clog_cfg.initialized = 0;
}

void clog_write(ClogLevel level, const char *fmt, ...)
{
    unsigned long ticks, ms;
    int msg_len, failed = 0;
    long count;

    if (CLOG_SKIP(level))
        return;

    clog_in_write = 1;

    ticks = TickCount() - clog_state.start_ticks;
    ms = TICKS_MS(ticks);

    if (clog_cfg.lost)
        report_lost(ms);

    CLOG_FORMAT_LINE(buf, CLOG_BUF_SIZE, ms, level, fmt, msg_len);
    /* the sink may have shut the log down */
    if (!clog_cfg.initialized) {
        clog_in_write = 0;
        return;
    }

    buf[msg_len++] = '\r';             /* the Mac line ending */

    /* Seek to EOF before each write: on PPC, MacTCP async I/O can move the
     * file mark, and data is then silently lost. */
    count = (long)msg_len;
    if (SetFPos(clog_state.ref_num, fsFromLEOF, 0) != noErr) {
        failed = 1;                     /* not where the mark was left */
    } else if (FSWrite(clog_state.ref_num, &count, buf) != noErr ||
               count != msg_len) {
        failed = 1;
        if (count > 0)
            clog_cfg.torn = 1;
    }

    /* The file's buffer, then the catalogue: until both, no byte is sure to
     * be on disk (Inside Macintosh IV) */
    if (CLOG_WANTS_FLUSH(level)) {
        ParamBlockRec pb;
        pb.ioParam.ioRefNum = clog_state.ref_num;
        if (PBFlushFileSync(&pb) != noErr)
            failed = 1;
        if (FlushVol(NULL, clog_state.vref) != noErr)
            failed = 1;
    }

    if (failed)
        clog_cfg.lost++;

    clog_in_write = 0;
}
