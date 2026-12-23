# clog

A tiny logging library for old Macs and new computers.

One header, plain C89, no memory allocated. The same four log calls work on a
1987 Mac SE, a Power Mac, Linux and macOS.

```c
#include "clog.h"

clog_init("MyApp", CLOG_LVL_INFO);
CLOG_INFO("Connected to %s", peer_name);
CLOG_ERR("Send failed: %d", err);
clog_shutdown();
```

```
[1234][INF] Connected to PlayerTwo
```

The number is milliseconds since `clog_init`.

## Where the log goes

| Computer | Output |
|---|---|
| Classic Mac (68k and PowerPC) | A text file named after your app |
| Linux, macOS, Mac OS X | stderr, or a file you name |

You can also send each line to a function of your own, for example to read a
Mac's log over the network. [docs/usage.md](docs/usage.md) covers that, flushing,
appending, and leaving logging out of a release build.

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
- On a Classic Mac every line is a disk write, so ship games with warnings and
  errors only. [How](docs/usage.md#release-builds).

## Used by

[PeerTalk](https://github.com/matthewdeaves/peertalk),
[FuseBots](https://github.com/matthewdeaves/FuseBots) and
[csend](https://github.com/matthewdeaves/csend).

[0BSD](LICENSE): use it for anything, no credit needed.
