/* clog_mac.c — Classic Mac and Carbon: File Manager, ms from TickCount() */
/* Retro68 newlib needs C99 visibility for vsnprintf */
#define _ISOC99_SOURCE

#define CLOG_BUF_SIZE 384               /* prefix and about 350 of message */
#define CLOG_EOL "\r"                   /* the Mac line ending */

#include "clog_common.h"

#include <string.h>

#include <Files.h>
#include <Timer.h>

static struct {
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
static OSErr mark_run(const char *app_name)
{
    char mark[64];
    char last = '\r';
    long count = 1, size;
    OSErr err;

    /* Was the last line cut?  A failed call ends it here: a byte not read
       leaves the mark before the end, where the run mark would overwrite. */
    err = GetEOF(clog_state.ref_num, &size);
    if (err == noErr && size > 0) {     /* an empty file refuses the seek */
        err = SetFPos(clog_state.ref_num, fsFromLEOF, -1);
        if (err == noErr)
            err = FSRead(clog_state.ref_num, &count, &last);
    }
    if (err != noErr)
        return err;
    count = (long)snprintf(mark, sizeof(mark), CLOG_RUN_MARK,
                           last == '\r' ? "" : "\r", app_name);
    /* a locked file opens, read-only: this is where that shows */
    return FSWrite(clog_state.ref_num, &count, mark);
}

static int clog_port_open(const char *app_name)
{
    const char *fname;
    char default_name[32];              /* HFS names have 31 characters */
    Str255 pname;
    OSErr err;
    size_t len;

    /* not the application's own name */
    fname = clog_cfg.custom_file;
    if (fname == NULL) {
        (void)snprintf(default_name, sizeof(default_name), "%.27s Log", app_name);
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
        err = clog_cfg.append ? mark_run(app_name)
                              : SetEOF(clog_state.ref_num, 0);
    if (err != noErr) {
        FSClose(clog_state.ref_num);
        return -1;
    }

    clog_state.start_ticks = TickCount();
    return 0;
}

static unsigned long clog_port_ms(void)
{
    unsigned long ticks = TickCount() - clog_state.start_ticks;

    return TICKS_MS(ticks);
}

static int clog_port_put(const char *line, int len, int how)
{
    ParamBlockRec pb;
    long count = len;
    int failed = 0;

    /* Seek to EOF before each write: on PPC, MacTCP async I/O can move the
     * file mark, and data is then silently lost.  A failed seek: no write. */
    if (SetFPos(clog_state.ref_num, fsFromLEOF, 0) != noErr)
        return -1;
    if (FSWrite(clog_state.ref_num, &count, line) != noErr || count != len) {
        failed = -1;    /* mull-ignore: cxx_assign_const, only != 0 is asked */
        if (count > 0)
            clog_cfg.torn = 1;
    }

    /* The file's buffer, then the catalogue: until both, no byte is sure to
     * be on disk (Inside Macintosh IV) */
    if (how == CLOG_PUT_DISK) {
        pb.ioParam.ioRefNum = clog_state.ref_num;
        if (PBFlushFileSync(&pb) != noErr)
            failed = -1;    /* mull-ignore: cxx_assign_const, only != 0 is asked */
        if (FlushVol(NULL, clog_state.vref) != noErr)
            failed = -1;    /* mull-ignore: cxx_assign_const, only != 0 is asked */
    }
    return failed;
}

/* FSWrite has all the bytes: clog holds none back */
static int clog_port_drain(void)
{
    return 0;
}

/* A failure here has nowhere to be told: a Mac shows nothing */
static void clog_port_close(void)
{
    FSClose(clog_state.ref_num);
    FlushVol(NULL, clog_state.vref);
}
