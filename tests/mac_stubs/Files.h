/* Host stand-in for the File Manager calls clog_mac.c makes, so the Mac
   backend can be tested on the build machine.  Not Apple's header. */
#ifndef MAC_STUB_FILES_H
#define MAC_STUB_FILES_H

typedef short OSErr;
typedef unsigned long OSType;
typedef struct { OSType fdType; } FInfo;
typedef unsigned char Str255[256];
typedef const unsigned char *ConstStr255Param;
typedef struct {
    struct { short ioRefNum; } ioParam;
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

OSErr Create(const unsigned char *name, short vref, long creator, long type);
OSErr FSOpen(const unsigned char *name, short vref, short *ref);
OSErr GetFInfo(const unsigned char *name, short vref, FInfo *info);
/* Carbon spellings */
OSErr HCreate(short vref, long dir, const unsigned char *name,
              long creator, long type);
OSErr HOpenDF(short vref, long dir, const unsigned char *name,
              char perm, short *ref);
OSErr HGetFInfo(short vref, long dir, const unsigned char *name,
                FInfo *info);
OSErr FSClose(short ref);
OSErr FSRead(short ref, long *count, void *buf);
OSErr GetVRefNum(short ref, short *vref);
OSErr FSWrite(short ref, long *count, const void *buf);
OSErr SetFPos(short ref, short mode, long off);
OSErr SetEOF(short ref, long eof);
OSErr GetEOF(short ref, long *eof);
OSErr FlushVol(const unsigned char *name, short vref);
OSErr PBFlushFileSync(ParamBlockRec *pb);

#endif
