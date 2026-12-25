/* Host stand-in for the File Manager calls clog_mac.c makes, so the Mac
   backend can be tested on the build machine.  Not Apple's header. */
#ifndef MAC_STUB_FILES_H
#define MAC_STUB_FILES_H

typedef short OSErr;
typedef unsigned long OSType;
typedef struct { OSType fdType; } FInfo;
typedef unsigned char Str255[256];
typedef const unsigned char *ConstStr255Param;
typedef char *Ptr;
typedef struct {
    struct {
        void *ioCompletion;
        short ioRefNum;
        Ptr ioBuffer;
        long ioReqCount, ioActCount;
        short ioPosMode;
        long ioPosOffset;
    } ioParam;
} ParamBlockRec;

#define noErr    0
#define dupFNErr (-48)
#define fnfErr   (-43)
#define ioErr    (-36)
#define fLckdErr (-45)
#define eofErr   (-39)
#define posErr   (-40)
#define rfNumErr (-51)
#define fsRdWrPerm 3
#define fsFromLEOF 2

OSErr Create(const unsigned char *n, short v, long c, long t);
OSErr FSOpen(const unsigned char *n, short v, short *ref);
OSErr GetFInfo(const unsigned char *n, short v, FInfo *info);
/* Carbon spellings */
OSErr HCreate(short v, long d, const unsigned char *n, long c, long t);
OSErr HOpenDF(short v, long d, const unsigned char *n, char p, short *ref);
OSErr HGetFInfo(short v, long d, const unsigned char *n, FInfo *info);
OSErr FSClose(short ref);
OSErr FSRead(short ref, long *count, void *buf);
OSErr GetVRefNum(short ref, short *vref);
OSErr FSWrite(short ref, long *count, const void *buf);
OSErr SetFPos(short ref, short mode, long off);
OSErr SetEOF(short ref, long eof);
OSErr GetEOF(short ref, long *eof);
OSErr FlushVol(const unsigned char *n, short v);
OSErr PBFlushFileSync(ParamBlockRec *pb);
OSErr PBWriteSync(ParamBlockRec *pb);

#endif
