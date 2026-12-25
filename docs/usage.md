# Using clog

The front page has the quick start. This is the detail. As there, "Classic Mac"
includes the Carbon build.

## Release builds

On a Classic Mac every line written is a synchronous File Manager call, so a
game or other real-time program should ship with warnings and errors only,
flushed to disk:

```c
clog_set_flush(CLOG_FLUSH_ERRORS);
if (clog_init("MyApp", CLOG_LVL_WARN) != 0) {
    /* no log file: carry on, and every CLOG_ call does nothing */
}
```

To leave the other calls out of the program altogether, set a level, a number
from 1 (errors only) to 4, when you configure CMake. A level name such as
`CLOG_LVL_WARN` does not compile. It applies to everything that links the `clog`
target:

```bash
cmake -S . -B build -DCLOG_MIN_LEVEL=2   # keep CLOG_ERR and CLOG_WARN
```

To remove every `CLOG_` call, define `CLOG_STRIP`, after clog has been added to
your `CMakeLists.txt`:

```cmake
target_compile_definitions(clog PUBLIC CLOG_STRIP)
```

Without CMake, pass `-DCLOG_MIN_LEVEL=2` or `-DCLOG_STRIP` to the compiler. A
removed call does not evaluate its arguments, so either setting can leave a
variable of yours unused, and your compiler may warn about it.

`CLOG_STRIP` removes only the `CLOG_` macros' calls. `clog_init` and
`clog_shutdown` are ordinary functions, so guard them, or a program that logs to
a file still creates an empty one:

```c
#ifndef CLOG_STRIP
    clog_init("MyApp", CLOG_LVL_INFO);
#endif
    CLOG_INFO("started");     /* gone when stripped */
#ifndef CLOG_STRIP
    clog_shutdown();
#endif
```

## The log file

```c
clog_set_file("debug.log");   /* before clog_init */
```

A Classic Mac puts a file you have not given a path in the default folder
(normally the folder the application is in). A Classic Mac path is written
`Disk:Folder:File`, as in `"Macintosh HD:Logs:MyApp Log"`, and the folders must
exist. `clog_init` returns -1 for a locked file or disk, for a file that is not of
type `TEXT` or is open elsewhere, for a folder that does not exist, and for a name
of more than 31 characters.

On Linux and macOS a name without a path goes to the working directory. For a
program started from the Finder that is `/`, where it may not write: give a full
path, such as one in `Library/Logs` in the user's home folder.

Launching your program again replaces the last log. To keep earlier runs, call
`clog_set_append(1)` before `clog_init`; each run then starts with a line like
`--- new run: MyApp ---`, the run mark. If a file on POSIX (Linux, macOS)
may be written but not read, an empty line may come before it. With no file set, a Classic Mac names the
log `<app_name> Log`, the name cut to 27 characters (a colon in it would name a
folder).

A Classic Mac build writes a file of type `TEXT`, creator `CLog`, whose
lines end with a carriage return; on Linux and macOS they end with a newline. No
application owns that creator, so double-clicking may not open it: drag it onto
SimpleText, or use Open in any editor. SimpleText stops at 32 KB, so use
another editor for a long log.

To read a log copied from such a Mac on Linux or macOS, change the carriage
returns to newlines:

```bash
LC_ALL=C tr '\r' '\n' < "MyApp Log"
```

The levels appear as `ERR`, `WRN`, `INF` and `DBG`, so to find warnings, use
`LC_ALL=C grep -F '[WRN]'`.

`[WRN] clog: lines lost: 3` means that lines before it could not be written, usually
because the disk was full, though a line counted as lost may still be in the file,
when only the requested flush failed. On a Classic Mac, or with `CLOG_FLUSH_ALL`,
there were three; on Linux and macOS without flushing there can be hundreds more, as
they are written many at a time and lost together. There a program may also end with
`clog: the end of the log may be missing` on stderr: the last lines may not be in the
file. A Classic Mac whose disk stays full ends its log without a sign. The report
is a warning, and under either flush mode goes to disk as it is written. Without
one, a Classic Mac flushes it when the log is closed; Linux and macOS leave that to
the system.

clog ends each line itself and writes your text as it is, so leave `\n` out of the
message: at its end it gives a blank line, or a stray character in a Classic Mac log.

On Linux and macOS the times come from the computer's clock. Setting it back while
the program runs loses the time between two lines, no more; setting it forward adds
the jump to every later line.

## Flushing

Without flushing, the last lines can be lost in a crash, so while you are hunting
one, use `CLOG_FLUSH_ALL`. On a Classic Mac it can be more than the last lines:
a write alone does not promise that any byte, or the file's new length, reaches
the disk (Inside Macintosh IV).

```c
clog_set_flush(CLOG_FLUSH_ALL);     /* before clog_init */
```

After the crash, copy the log before you start the program again: a new run
replaces it.

| Mode | Classic Mac | POSIX |
|------|-------------|-------|
| `CLOG_FLUSH_NONE` (default) | one `PBWrite` | stdio buffering; stderr appears at once |
| `CLOG_FLUSH_ALL` | also `PBFlushFileSync` and `FlushVol` for every line | also `fflush` and, for a file, `fsync` for every line |
| `CLOG_FLUSH_ERRORS` | the same, for ERR and WARN | the same, for ERR and WARN |

A flush takes the lines before it to disk as well, so with `CLOG_FLUSH_ERRORS` the
INFO lines that led up to an error are safe with it.

## Reading a log over the network

clog does no networking. It can hand each line that passes the level to a
function of yours, the network sink, which sends it however your program already
talks:

```c
static void my_sink(const char *msg, int len, void *user_data)
{
    static char out[384];            /* 383 at most, and the newline */

    memcpy(out, msg, (size_t)len);   /* from <string.h> */
    out[len] = '\n';
    send_udp(user_data, out, len + 1);   /* your own send function */
}

clog_set_network_sink(my_sink, my_socket);
```

A network may lose lines or change their order (UDP does): the file on the Mac is
the whole log. On the other computer, run anything that prints what arrives. For UDP on port
7356, for example:

```bash
socat -u UDP-RECV:7356,reuseaddr -
```

The run mark is not sent; there, a new run shows as the time starting again from
0. The rules for the network sink are in `clog.h`.

## Logs from several machines

To follow a fault across a network game, give every line a time the machines
share and the machine's name. The stamp is your own text, put before each line:

```c
static char stamp[32];          /* at most 31 characters are used */

clog_set_stamp(stamp);
/* then, whenever your shared clock moves (from <stdio.h>): */
sprintf(stamp, "%08lu %-8.8s ", shared_time, machine_name);
```

Put the time first, both at a fixed width, and the logs sort into one:

```bash
LC_ALL=C tr '\r' '\n' < "PearX Log" > pearx.log   # for a file from a Classic Mac
LC_ALL=C sort -s -k1,1 pearx.log office.log
```

`-s` keeps each log's own order for lines with the same time. The run
mark has no stamp, so sorting puts an appended log's marks at the top.

To collect the lines while the program runs, give each machine the network sink
above and let one computer put all that arrives in one file:

```bash
socat -u UDP-RECV:7356,reuseaddr - >> all.log
```

## What led up to an error

Writing every step to disk is too slow for a game on a Mac SE. Keep the last few
steps in memory of your own, which costs no formatting and no disk, and log them
when something goes wrong:

```c
#define PAST 60

static struct { const char *what; long value; } past[PAST];
static unsigned long noted;

static void note(const char *what, long value)    /* what: a literal */
{
    past[noted % PAST].what = what;
    past[noted % PAST].value = value;
    noted++;
}

static void tell_past(void)
{
    unsigned long i = noted > PAST ? noted - PAST : 0;

    for (; i < noted; i++)
        CLOG_ERR("before: %s %ld", past[i % PAST].what, past[i % PAST].value);
}
```

Call `note("seam", board)` in play and `tell_past()` after the `CLOG_ERR` that
says what went wrong. The lines carry the time at which they are told; keep your
game's tick in the record if you need when each thing happened. With
`CLOG_FLUSH_ERRORS` each of the 60 is flushed to disk, so a slow Mac pauses.

## Memory

clog takes no heap of its own, but the C library may: stdio on POSIX, and Retro68's
`vsnprintf` for a `%f`, `%e` or `%g`. On a 68000 such a number also costs over ten
times a line of plain text ([figures](../tests/cycles.txt)), so log a whole number
(tenths, say) instead. The only sizeable static is
the line buffer: 256 bytes on POSIX, 384 on a Classic Mac. So a line, stamp and
prefix included, holds at most 255 characters on POSIX and 383 on a Classic Mac, plus
its line ending; a longer one is cut without a mark. On a 68000, clog's own
functions use about 300 bytes of stack for a log call. Your network sink needs
more, and so does the C library's `vsnprintf`, which clog calls only for the
conversions it does not format itself (below).

The library itself is about 3 KB of code and static data on a 68k, built with
`-Os`. Text, `%s`, `%d`, `%u`, `%ld` and `%lu` are formatted by clog itself; from
the first conversion of any other kind, a width or a `%%` included, the rest of
the line goes to `vsnprintf`, which costs a slow Mac far more
([figures](../tests/cycles.txt)).

## Building for Classic Mac

You need [Retro68](https://github.com/autc04/Retro68). Run these from the clog
folder; each leaves a `libclog.a` in its build folder. `MinSizeRel` builds for size
(`-Os`) and `Release` for speed; with no build type the compiler does not optimise,
and a line costs a 68000 much more. A project that adds clog with
`add_subdirectory` gives it its own build type.

```bash
TC=${RETRO68_TOOLCHAIN:-$HOME/Retro68-build/toolchain}

# 68k
cmake -S . -B build-68k -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_TOOLCHAIN_FILE=$TC/m68k-apple-macos/cmake/retro68.toolchain.cmake
cmake --build build-68k

# PowerPC
cmake -S . -B build-ppc -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_TOOLCHAIN_FILE=$TC/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
cmake --build build-ppc

# Carbon (PowerPC, Mac OS X)
cmake -S . -B build-carbon -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_TOOLCHAIN_FILE=$TC/powerpc-apple-macos/cmake/retrocarbon.toolchain.cmake
cmake --build build-carbon
```

`cmake -S` and `-B` need CMake 3.13 or later.
