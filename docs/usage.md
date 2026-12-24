# Using clog

The front page has the quick start. This is the detail.

## Release builds

On a Classic Mac every line written is a synchronous File Manager call, so a
game or other real-time program should ship with warnings and errors only,
flushed to disk:

```c
clog_set_flush(CLOG_FLUSH_ERRORS);
clog_init("MyApp", CLOG_LVL_WARN);
```

To leave the other calls out of the program altogether, set a level, a number
from 1 (errors only) to 4, when you configure CMake. A level name such as
`CLOG_LVL_WARN` does not compile. It applies to everything that links the `clog` target:

```bash
cmake -S . -B build -DCLOG_MIN_LEVEL=2   # keep CLOG_ERR and CLOG_WARN
```

To remove every `CLOG_` call, define `CLOG_STRIP`, after clog has been added to
your `CMakeLists.txt`:

```cmake
target_compile_definitions(clog PUBLIC CLOG_STRIP)
```

Without CMake, pass `-DCLOG_MIN_LEVEL=2` or `-DCLOG_STRIP` to the compiler. A
removed call does not evaluate its arguments.

`CLOG_STRIP` removes only the `CLOG_` macros' calls. `clog_init` and
`clog_shutdown` are ordinary functions, so guard them, or the program still
creates an empty log:

```c
#ifndef CLOG_STRIP
    clog_init("MyApp", CLOG_LVL_INFO);
#endif
    CLOG_INFO("started");     /* gone when stripped */
#ifndef CLOG_STRIP
    clog_shutdown();
#endif
```

## Calls and levels

The `CLOG_` macros need C99 or GNU variadic macros; the rest of clog is C89.
`CLOG_DEBUG` logs at `CLOG_LVL_DEBUG` (`CLOG_LVL_DBG` is the same level).
Anything logged before `clog_init` is dropped. The line ending is added for you,
so leave `\n` off your messages. `clog_set_level` changes the level while the log
is open; before `clog_init` it returns -1 and does nothing.

## The log file

```c
clog_set_file("debug.log");   /* before clog_init */
```

Without this, POSIX systems write to stderr, and a Classic Mac writes to
`<app_name> Log` in the default folder (normally the folder the application is
in). The `app_name` you gave `clog_init` is cut to 27 characters there, so that
the name fits the 31 a Mac allows. `clog_init` returns -1 for a locked file, and
for an existing file whose type is not `TEXT`.

Each run replaces the file. To keep earlier runs, call `clog_set_append(1)`
before `clog_init`; each run then starts with a line like
`--- new run: MyApp ---`.

On a Mac the file has type `TEXT`, creator `CLog` and Mac line endings. No
application owns that creator, so double-clicking may not open it: drag it onto
SimpleText, or use Open in any editor. SimpleText stops at 32 KB, so use
another editor for a long log.

## Flushing

Without flushing, the last lines can be lost in a crash. On a Classic Mac,
`FSWrite` alone does not promise that bytes reach the disk (Inside Macintosh
IV).

```c
clog_set_flush(CLOG_FLUSH_ERRORS);  /* before clog_init */
```

| Mode | Classic Mac | POSIX |
|------|-------------|-------|
| `CLOG_FLUSH_NONE` (default) | `FSWrite` only | stdio buffering; stderr appears at once |
| `CLOG_FLUSH_ALL` | also `PBFlushFileSync` and `FlushVol` for every line | also `fflush` and `fsync` for every line |
| `CLOG_FLUSH_ERRORS` | the same, for ERR and WARN | the same, for ERR and WARN |

## Lost lines

A line that cannot be written (a full disk, say) is lost. clog counts these and,
before the next line it can write, adds `[...][WRN] clog: lines lost: 2`. On
POSIX without flushing, stdio buffers lines, so the count can be low. The network
function still gets every line that passes the level.

## Reading a log over the network

clog does no networking. It can hand each line to a function of yours, which
sends it however your program already talks:

```c
static void my_sink(const char *msg, int len, void *user_data)
{
    static char out[385];            /* the longest line, and the newline */

    memcpy(out, msg, (size_t)len);   /* from <string.h> */
    out[len] = '\n';
    send_udp(user_data, out, len + 1);   /* your own send function */
}

clog_set_network_sink(my_sink, my_socket);
```

On the other computer, run anything that prints what arrives. For UDP on port
7356, for example:

```bash
socat -u UDP-RECV:7356,reuseaddr -
```

The rules for the function are in `clog.h`. A line has no ending of its own, and
`socat` needs the newline added above.

## Memory

No heap. The only sizeable static is the line buffer: 256 bytes on POSIX, 384 on
a Classic Mac.

## Building for Classic Mac

You need [Retro68](https://github.com/autc04/Retro68). Run these from the clog
folder; each leaves a `libclog.a` in its build folder.

```bash
TC=${RETRO68_TOOLCHAIN:-$HOME/Retro68-build/toolchain}

# 68k
cmake -S . -B build-68k -DCMAKE_TOOLCHAIN_FILE=$TC/m68k-apple-macos/cmake/retro68.toolchain.cmake
cmake --build build-68k

# PowerPC
cmake -S . -B build-ppc -DCMAKE_TOOLCHAIN_FILE=$TC/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
cmake --build build-ppc

# Carbon (PowerPC, Mac OS X)
cmake -S . -B build-carbon -DCMAKE_TOOLCHAIN_FILE=$TC/powerpc-apple-macos/cmake/retrocarbon.toolchain.cmake
cmake --build build-carbon
```

`cmake -S` and `-B` need CMake 3.13 or later.
