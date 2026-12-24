# clog

A tiny logging library for old Macs and new computers.

One header, C89, and no memory allocated by clog itself. The same four log
macros, `CLOG_ERR`, `CLOG_WARN`, `CLOG_INFO` and `CLOG_DEBUG`, work on a 1987 Mac
SE, a Power Mac, Linux and macOS; they need C99 or GNU variadic macros.
[clog.h](include/clog.h) is the reference.

Here and in the other pages, "Classic Mac" means a build made with Retro68, for
68k, PowerPC or Carbon. A Carbon build is one even when it runs on Mac OS X.

```c
#include "clog.h"

int main(void)
{
    const char *peer = "PlayerTwo";

    clog_set_file("MyApp Log");
    if (clog_init("MyApp", CLOG_LVL_INFO) != 0)
        return 1;                 /* the log file could not be opened */
    CLOG_INFO("Connected to %s", peer);
    CLOG_ERR("Send failed: %d", -23008);
    clog_shutdown();
    return 0;
}
```

The file `MyApp Log` then holds this (without the `clog_set_file` line, Linux and
macOS print it to stderr):

```
[       0][INF] Connected to PlayerTwo
[       0][ERR] Send failed: -23008
```

The number is milliseconds since `clog_init`; on a Classic Mac it moves in steps
of about 17. The line ending is added for you, and anything logged before
`clog_init` is dropped.

## Where the log goes

| Computer | Output |
|---|---|
| Classic Mac | A text file: the one you name, or `<your app> Log` |
| Linux, macOS and native Mac OS X builds | stderr, or a file you name |

You can also send each line to a function of your own (the network sink), to
read a Mac's log over the network. [docs/usage.md](docs/usage.md) covers that,
finding and opening the log on a Mac, flushing, appending and release builds.

## Add it to your project

With CMake:

```cmake
include(FetchContent)
FetchContent_Declare(clog
    GIT_REPOSITORY https://github.com/matthewdeaves/clog.git
    GIT_TAG        v1.5.1
    GIT_SHALLOW    TRUE
)
set(CLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(clog)
target_link_libraries(myapp PRIVATE clog)
```

`FetchContent_MakeAvailable` needs CMake 3.14 or later.

1.5.1, the version pinned above, has no `CLOG_LVL_DEBUG`, lost-line report, run
marks or padded timestamps, and its `clog_set_level` returns nothing. A C++-only
CMake project has to enable C to add it. A level
name in `CLOG_MIN_LEVEL` compiles there and silently removes every call. On a
Classic Mac it flushes the default volume only, names the default log after
`app_name` alone (so `clog_init` returns -1 if your application file has that
name), and returns 0 for a locked file, then logs nothing.

Have a local copy? Use `add_subdirectory(path/to/clog)` in place of
`include(FetchContent)`, `FetchContent_Declare` and
`FetchContent_MakeAvailable`. Without CMake, compile `src/clog_posix.c` (on a
Classic Mac, `src/clog_mac.c`) with your program and add `-Iinclude`.

## Build it yourself

You need CMake and GCC or Clang (a C++ compiler only for the two C++ tests,
which are cut short or left out without one). This builds `libclog.a` and runs
the tests on Linux or macOS:

```bash
mkdir -p build && cd build && cmake .. && make && ctest --output-on-failure
```

For old Macs, see [building for Classic Mac](docs/usage.md#building-for-classic-mac).

CI builds and tests on Ubuntu and macOS with their current compilers, and on
Linux with GCC 2.95 and 3.3, and cross-compiles for 68k, PowerPC and Carbon with
Retro68. It does not run the Classic Mac builds, on a Mac or an emulator, or
build with Apple's own GCC. GCC 2.95 takes the `CLOG_` macros only in its
default GNU mode, not with `-std=c89`.

## Good to know

- Log from your main loop, never from interrupt code.
- On a Classic Mac every line written is a File Manager call, so think about
  [release builds](docs/usage.md#release-builds).

## Used by

[PeerTalk](https://github.com/matthewdeaves/peertalk),
[FuseBots](https://github.com/matthewdeaves/FuseBots) and
[csend](https://github.com/matthewdeaves/csend).

[0BSD](LICENSE): use it for anything, no credit needed.
