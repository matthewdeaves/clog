/* Forced into the POSIX backend that test_clog links: what it calls is the
 * test's.  By -D (see CMakeLists.txt), or for mutation testing by symbol, as
 * Mull does not mutate a call that a macro renamed */
#ifdef FAKE_BY_SYMBOL
#pragma redefine_extname gettimeofday fake_gettimeofday
#pragma redefine_extname fsync fake_fsync
#pragma redefine_extname fflush fake_fflush
#pragma redefine_extname fclose fake_fclose
#pragma redefine_extname fwrite fake_fwrite
#pragma redefine_extname ftell fake_ftell
#pragma redefine_extname fopen fake_fopen
#pragma redefine_extname vsnprintf fake_vsnprintf
#else
/* vsnprintf may be a macro of the system's own (Apple's), which beats a -D:
 * rename it here, after <stdio.h> has had its say */
#if !defined(__APPLE__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 600           /* as clog_posix.c, which comes after */
#endif
#include <stdarg.h>
#include <stdio.h>
int fake_vsnprintf(char *to, size_t room, const char *fmt, va_list ap);
#undef vsnprintf
#define vsnprintf fake_vsnprintf
#endif
