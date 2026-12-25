/* clog_mac.c — Classic Mac and Carbon: File Manager, ms from TickCount() */
/* Retro68 newlib needs C99 visibility for vsnprintf */
#define _ISOC99_SOURCE

#define CLOG_BUF_SIZE 384               /* prefix and about 350 of message */
#define CLOG_EOL "\r"                   /* the Mac line ending */
#include "clog_common.h"
#include <Devices.h>                    /* PBWriteSync */
#include <Files.h>
#include <Timer.h>

static struct {
    unsigned long     start_ticks, base_ms;
    short             ref_num, vref;    /* the file and its volume */
} clog_state;

/* Create the file, or check it is text (to truncate an application destroys its
   PowerPC code), and open it.  Carbon's HFS calls: 0, 0 is this folder. */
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
static OSErr mark_run(const char *app_name)
{
    char mark[64];
    char last = '\r';
    long count = 1, size, len;
    OSErr err;

    /* Was the last line cut?  On failure stop, or the mark would overwrite */
    err = GetEOF(clog_state.ref_num, &size);
    if (err == noErr && size > 0) {     /* an empty file refuses the seek */
        err = SetFPos(clog_state.ref_num, fsFromLEOF, -1);
        if (err == noErr)
            err = FSRead(clog_state.ref_num, &count, &last);
    }
    if (err != noErr)
        return err;
    len = count = (long)snprintf(mark, sizeof(mark), CLOG_RUN_MARK,
                                 last == '\r' ? "" : "\r", app_name);
    /* a locked file opens, read-only: this is where that shows */
    err = FSWrite(clog_state.ref_num, &count, mark);
    return err == noErr && count != len ? ioErr : err; /* as clog_port_put */
}

static int clog_port_open(const char *app_name)
{
    const char *fname;
    static char default_name[32];       /* not on a 68000's stack */
    Str255 pname;
    OSErr err;
    size_t len;

    fname = clog_cfg.custom_file;       /* not the application's own name */
    if (fname == NULL) {
        (void)snprintf(default_name, sizeof(default_name), "%.27s Log", app_name);
        fname = default_name;
    }

    len = strlen(fname);    /* a cut name could be another file's */
    if (len > 255)
        return -1;
    pname[0] = (unsigned char)len;
    memcpy(&pname[1], fname, len);

    if (open_log(pname) != noErr)
        return -1;
    /* The volume is for FlushVol.  Then append, or empty the file. */
    err = GetVRefNum(clog_state.ref_num, &clog_state.vref);
    if (err == noErr)
        err = clog_cfg.append ? mark_run(app_name)
                              : SetEOF(clog_state.ref_num, 0);
    if (err != noErr) {
        FSClose(clog_state.ref_num);
        return -1;
    }

    clog_state.start_ticks = TickCount(), clog_state.base_ms = 0;
    return 0;
}

/* Ticks * 50 / 3; wraps after 49.7 days.  A 68000 divides 16 bits itself, far
   sooner than the library 32: every 18 minutes the start moves up to now */
static unsigned long clog_port_ms(void)
{
    static const unsigned char rest_ms[3] = { 0, 16, 33 };
    unsigned long t = TickCount() - clog_state.start_ticks, threes;
    unsigned short q;

    if (t >= 0x10000UL) {
        threes = t / 3UL;
        clog_state.base_ms += threes * 50UL;
        clog_state.start_ticks += threes * 3UL;
        t -= threes * 3UL;
    }
    q = (unsigned short)((unsigned short)t / 3u);       /* divu.w, mulu.w */
    return clog_state.base_ms + q * 50UL + rest_ms[(unsigned short)t - q * 3u];
}

static int clog_port_put(const char *line, int len, int how)
{
    ParamBlockRec pb;
    int failed = 0;

    /* at the end, in one call: on PPC, MacTCP async I/O can move the mark */
    pb.ioParam.ioCompletion = NULL;     /* not what the stack held */
    pb.ioParam.ioRefNum = clog_state.ref_num;
    pb.ioParam.ioBuffer = (Ptr)line;    /* only read */
    pb.ioParam.ioReqCount = len;
    pb.ioParam.ioPosMode = fsFromLEOF;
    pb.ioParam.ioPosOffset = 0;
    if (PBWriteSync(&pb) != noErr || pb.ioParam.ioActCount != len) {
        failed = -1;    /* mull-ignore: cxx_assign_const, only != 0 is asked */
        if (pb.ioParam.ioActCount > 0)
            clog_cfg.torn = 1;
    }
    /* file buffer and catalogue: both, to be on disk (Inside Macintosh IV) */
    if (how == CLOG_PUT_DISK) {
        if (PBFlushFileSync(&pb) != noErr)
            failed = -1;    /* mull-ignore: cxx_assign_const, only != 0 is asked */
        if (FlushVol(NULL, clog_state.vref) != noErr)
            failed = -1;    /* mull-ignore: cxx_assign_const, only != 0 is asked */
    }
    return failed;
}

static int clog_port_drain(void)        /* clog holds no bytes back */
{
    return 0;
}

static void clog_port_close(void)       /* a Mac has nowhere to tell a failure */
{
    FSClose(clog_state.ref_num);
    FlushVol(NULL, clog_state.vref);
}
