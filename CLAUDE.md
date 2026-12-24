# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

clog — Minimal C89 logging library for Classic Macintosh and modern systems. One header (`clog.h`), two implementations (`clog_posix.c`, `clog_mac.c`). Standalone library with zero consumer dependencies.

## Build & Test

Run `./setup.sh` to configure everything (sets `$CLOG_DIR` to the project root).

```bash
# POSIX build + test
mkdir -p build && cd build && cmake .. && make && ctest --output-on-failure

# 68k cross-compile (produces libclog.a only, no tests)
mkdir -p build-68k && cd build-68k
cmake .. -DCMAKE_TOOLCHAIN_FILE=$RETRO68_TOOLCHAIN/m68k-apple-macos/cmake/retro68.toolchain.cmake && make

# PPC cross-compile (produces libclog.a only, no tests)
mkdir -p build-ppc && cd build-ppc
cmake .. -DCMAKE_TOOLCHAIN_FILE=$RETRO68_TOOLCHAIN/powerpc-apple-macos/cmake/retroppc.toolchain.cmake && make
```

## Separation

clog writes log lines and knows nothing about who calls it: no networking, no
application or library names in the sources.

## Recent Changes

- v1.5.0: `CLOG_MIN_LEVEL` CMake option for release builds; `clog_mac.c` calls
  `va_end`; host test of the Mac backend (`tests/test_clog_mac.c`).

## Code Constraints

- **C89/C90 strict** — no `//` comments, no mixed declarations, no VLAs
- **Not `-pedantic` clean** — the variadic macros are C99; clog.h silences the warning for their definitions, but GCC and Clang still warn at each call, and `-pedantic-errors` fails. Build callers with `-Wall -Wextra`
- **No dynamic allocation** — static buffers only (256B POSIX, 384B Mac)
- **POSIX impl** needs `#define _POSIX_C_SOURCE 200112L` before includes for vsnprintf
- **Under 600 lines total** across clog.h + clog_common.h + clog_posix.c + clog_mac.c
- **Not interrupt-safe** — never call from ASR/notifier/ISR

## Architecture

- `include/clog.h` — public API: 9 functions, 4 convenience macros, 3 flush mode constants, compile-time stripping via `CLOG_STRIP` / `CLOG_MIN_LEVEL`
- `src/clog_common.h` — private: settings, setters, level names and line building, included by the backend being built
- `src/clog_posix.c` — fprintf to stderr/file, gettimeofday() timestamps
- `src/clog_mac.c` — File Manager (Create/FSOpen/FSWrite/FSClose), TickCount() timestamps
- `tests/test_clog.c` — POSIX backend; `tests/test_clog_mac.c` — Mac backend over a fake File Manager; `tests/test_strip.c` — `CLOG_STRIP` and `CLOG_MIN_LEVEL`
- `CMakeLists.txt` — selects implementation via `CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC"`, supports `add_subdirectory()` via `CLOG_BUILD_TESTS` option

## Retro68 Toolchain

- 68k: `CMAKE_SYSTEM_NAME` = `Retro68`, toolchain = `retro68.toolchain.cmake`
- PPC: `CMAKE_SYSTEM_NAME` = `RetroPPC`, toolchain = `retroppc.toolchain.cmake`

## Spec Artifacts

History only (they no longer match the code): `spec.md` and `specs/001-clog-library/`: spec.md, plan.md, tasks.md, research.md, contracts/, data-model.md, quickstart.md. Constitution at `.specify/memory/constitution.md` (v2.0.0, 9 principles).
