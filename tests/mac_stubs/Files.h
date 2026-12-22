/* Host stand-in for the File Manager calls clog_mac.c makes, so the Mac
   backend can be tested on the build machine.  Not Apple's header. */
#ifndef MAC_STUB_FILES_H
#define MAC_STUB_FILES_H

typedef short OSErr;
typedef unsigned char Str255[256];
typedef struct {
    struct { short ioRefNum; } ioParam;
} ParamBlockRec;

#define noErr    0
#define dupFNErr (-48)
#define fsFromLEOF 2

OSErr Create(const unsigned char *name, short vref, long creator, long type);
OSErr FSOpen(const unsigned char *name, short vref, short *ref);
OSErr FSClose(short ref);
OSErr FSWrite(short ref, long *count, const void *buf);
OSErr SetFPos(short ref, short mode, long off);
OSErr SetEOF(short ref, long eof);
OSErr FlushVol(const unsigned char *name, short vref);
OSErr PBFlushFileSync(ParamBlockRec *pb);

#endif
