# clog

A tiny logging library for old Macs and new computers.

One header, C89, no memory allocated (the four log macros need C99 or GNU
variadic macros). The same four log calls work on a
1987 Mac SE, a Power Mac, Linux and macOS.

```c
#include "clog.h"

int main(void)
{
    const char *peer = "PlayerTwo";

    if (clog_init("MyApp", CLOG_LVL_INFO) != 0)
        return 1;                 /* the log file could not be opened */
    CLOG_INFO("Connected to %s", peer);
    CLOG_ERR("Send failed: %d", -23008);
    clog_shutdown();
    return 0;
}
```

On a Classic Mac the file `MyApp Log` then holds this (Linux and macOS print it
to stderr):

```
[       0][INF] Connected to PlayerTwo
[       0][ERR] Send failed: -23008
```

The number is milliseconds since `clog_init`. The line ending is added for you,
and anything logged before `clog_init` is dropped.

## Where the log goes

| Computer | Output |
|---|---|
| Classic Mac (68k and PowerPC) | A text file: the one you name, or `<your app> Log` |
| Linux, macOS, Mac OS X | stderr, or a file you name |

You can also send each line to a function of your own, for example to read a
Mac's log over the network. [docs/usage.md](docs/usage.md) covers that, finding
and opening the log on a Mac, flushing, appending and release builds.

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

These pages describe some things newer than 1.5.1, the version pinned above.
1.5.1 names the default Mac log after the app alone, so there the example needs
`clog_set_file("MyApp Log")` before `clog_init`. It also lacks `CLOG_LVL_DEBUG`,
the lost-line report, the line between appended runs, padded timestamps and the
`CLOG_MIN_LEVEL` check, and its `clog_set_level` returns nothing.

Have a local copy? Use `add_subdirectory(path/to/clog)` in place of the
`FetchContent` lines.

## Build it yourself

You need a C compiler and CMake. This builds `libclog.a` and runs the tests on
Linux or macOS:

```bash
mkdir -p build && cd build && cmake .. && make && ctest --output-on-failure
```

For old Macs, see [building for Classic Mac](docs/usage.md#building-for-classic-mac).

## Good to know

- Log from your main loop, never from interrupt code.
- On a Classic Mac every line written is a File Manager call, so think about
  [release builds](docs/usage.md#release-builds).

## Used by

[PeerTalk](https://github.com/matthewdeaves/peertalk),
[FuseBots](https://github.com/matthewdeaves/FuseBots) and
[csend](https://github.com/matthewdeaves/csend).

[0BSD](LICENSE): use it for anything, no credit needed.
