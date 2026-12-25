/* cycles.c -- What a log call costs a Mac SE: cycles of its 8 MHz 68000 and
 * the File Manager calls it makes, on GameKit's simulator.  The disk and the
 * video's wait are left out: the calls here only count themselves, so a real
 * line costs what is printed plus what its calls cost on that Mac's disk.
 * tests/cycles.cmake builds this and compares it with cycles.txt.
 */
#include "ask.h"
#include "clog.h"

#include <stddef.h>

#include <Files.h>
#include <Timer.h>

static unsigned sWrites, sFlushes, sVolFlushes, sEmpty;
static unsigned long sTicks;

/* The heap that newlib's printf takes for a %f, and counts here */
static char sHeap[4096];
static unsigned sHeapUsed, sHeapMark;   /* never reset: newlib keeps blocks */
struct _reent;
void *_malloc_r(struct _reent *r, size_t n);
void *_calloc_r(struct _reent *r, size_t n, size_t each);
void _free_r(struct _reent *r, void *p);
void *_malloc_r(struct _reent *r, size_t n)
{
    char *p = sHeap + sHeapUsed;
    (void)r;
    sHeapUsed += (unsigned)((n + 3) & ~(size_t)3);
    return sHeapUsed <= sizeof(sHeap) ? p : NULL;
}
void *_calloc_r(struct _reent *r, size_t n, size_t each)
{ return _malloc_r(r, n * each); }      /* a static is all zeros */
void _free_r(struct _reent *r, void *p) { (void)r; (void)p; }

/* What it names besides and a line of text never calls: the simulator stops
   with "trap" if one is. */
__asm__(".text\n"
        ".globl _realloc_r, _read_r, _write_r\n"
        ".globl _lseek_r, _close_r, _exit, _getpid_r, _kill_r\n"
        ".globl _fstat_r, _isatty_r\n"
        "_realloc_r: _read_r: _write_r:\n"
        "_lseek_r: _close_r: _exit: _getpid_r: _kill_r:\n"
        "_fstat_r: _isatty_r: trap #15\n");

unsigned long TickCount(void) { return sTicks; }
OSErr Create(const unsigned char *n, short v, long c, long t)
{ (void)n; (void)v; (void)c; (void)t; return noErr; }
OSErr FSOpen(const unsigned char *n, short v, short *ref)
{ (void)n; (void)v; *ref = 1; return noErr; }
OSErr GetFInfo(const unsigned char *n, short v, FInfo *info)
{ (void)n; (void)v; (void)info; return noErr; }
OSErr GetVRefNum(short ref, short *vref) { (void)ref; *vref = -1; return noErr; }
OSErr GetEOF(short ref, long *eof) { (void)ref; *eof = 0; return noErr; }
OSErr SetEOF(short ref, long eof) { (void)ref; (void)eof; return noErr; }
OSErr SetFPos(short ref, short mode, long off)
{ (void)ref; (void)mode; (void)off; return noErr; }
OSErr PBWriteSync(ParamBlockRec *pb)
{ pb->ioParam.ioActCount = pb->ioParam.ioReqCount; sWrites++; return noErr; }
OSErr FSRead(short ref, long *count, void *buf)
{ (void)ref; (void)count; (void)buf; return noErr; }
OSErr FSWrite(short ref, long *count, const void *buf)
{ (void)ref; (void)count; (void)buf; return noErr; }
OSErr FSClose(short ref) { (void)ref; return noErr; }
OSErr FlushVol(const unsigned char *n, short v)
{ (void)n; (void)v; sVolFlushes++; return noErr; }
OSErr PBFlushFileSync(ParamBlockRec *pb) { (void)pb; sFlushes++; return noErr; }

static void Figure(const char *name, unsigned v)
{
    Say(name);
    Number(v);
}

/* The disk calls and heap bytes of the line just timed */
static void Counts(void)
{
    if (sWrites) {
        Figure(", PBWrite ", sWrites);
        Figure(", PBFlushFile ", sFlushes);
        Figure(", FlushVol ", sVolFlushes);
    }
    if (sHeapUsed != sHeapMark)
        Figure(", heap bytes ", sHeapUsed - sHeapMark);
}

#define COST(name, call) \
    do { \
        unsigned from; \
        sWrites = sFlushes = sVolFlushes = 0; sHeapMark = sHeapUsed; \
        from = (unsigned)Ask(3, 0); \
        call; \
        from = (unsigned)Ask(3, 0) - from - sEmpty; \
        Say(name); \
        Figure(": ", from); \
        Counts(); \
        Say("\n"); \
    } while (0)

static void Sink(const char *msg, int len, void *data)
{ (void)msg; (void)len; (void)data; }

/* A new log, ten minutes into its run when the lines are written */
static void Open(int flush)
{
    clog_shutdown();
    clog_set_flush(flush);
    sTicks = 0;
    clog_init("Bench", CLOG_LVL_WARN);
    sTicks = 36000UL;
}

/* Built with CLOG_MIN_LEVEL=2: INFO is compiled out */
void Sim_Main(int a, int b)
{
    static const char kName[] = "Matthew";
    /* cppcheck-suppress unreadVariable ; a level compiled out reads nothing */
    static const long board = 1234567L;
    unsigned from;

    (void)a;
    (void)b;
    from = (unsigned)Ask(3, 0);
    sEmpty = (unsigned)Ask(3, 0) - from;
    Say("Simulated 68000 (8 MHz), without the disk or the video's wait;\n"
        "Retro68 GCC -O2.  Cycles of one call; 8000 are 1 ms.\n");
    Open(CLOG_FLUSH_NONE);

    COST("a level compiled out", CLOG_INFO("board %ld", board));
    COST("short text", CLOG_WARN("turn over"));
    COST("%ld", CLOG_WARN("board %ld", board));
    COST("%s", CLOG_WARN("player %s", kName));
    COST("%ld and %s", CLOG_WARN("board %ld of %s", board, kName));
    COST("%.1f", CLOG_WARN("speed %.1f", 12.5));
    clog_set_stamp("00012345 PearX ");
    COST("short text with a stamp", CLOG_WARN("turn over"));
    clog_set_stamp(NULL);
    clog_set_network_sink(Sink, NULL);
    COST("short text with a sink that does nothing", CLOG_WARN("turn over"));
    clog_set_network_sink(NULL, NULL);
    Open(CLOG_FLUSH_ERRORS);
    COST("an error, errors flushed", CLOG_ERR("turn over"));
    Open(CLOG_FLUSH_ALL);
    COST("a warning, all flushed", CLOG_WARN("turn over"));
    clog_set_level(CLOG_LVL_ERR);
    COST("below the set level", CLOG_WARN("board %ld", board));
    Ask(0, 0);
}
