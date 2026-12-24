# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

clog — Minimal C89 logging library for Classic Macintosh and modern systems. One header (`clog.h`), two implementations (`clog_posix.c`, `clog_mac.c`). Standalone library with zero consumer dependencies.

## Build & Test

```bash
# POSIX build + test
mkdir -p build && cd build && cmake .. && make && ctest --output-on-failure
```

`.specify/scripts`, `.specify/templates` and `.claude/commands/speckit.*` are
a third-party tool kept until the owner decides: not clog's code, leave them.

CI also fails on: heap use (`test_no_heap_*`), 600 lines or more (`health`), a
68k function over 448 bytes of stack, and a release tag that is not the
project's version.

`cmake --build build --target health` needs `lizard` 1.24.3, `cppcheck` and
`jscpd` 5.4.4: 60 lines and complexity 15 a function, no clone of 10 lines, no
dead code. Sizes are lizard and not clang-tidy, which has no cyclomatic limit
(its cognitive one fails other functions than this one did) and cannot read the
Mac sources on a host.

Cross-compiling for 68k, PPC and Carbon: the commands are in
[docs/usage.md](docs/usage.md#building-for-classic-mac), and only there.

## Separation

clog writes log lines and knows nothing about who calls it: no networking, no
application or library names in the sources.

## Recent Changes

- v1.6.0: default Mac log name `<app_name> Log`;
  `CLOG_LVL_DEBUG`; `clog_set_level` returns int; lost lines are reported;
  `CLOG_MIN_LEVEL` outside 1-4 is a compile error; `clog_level_name` removed;
  failed flushes count as lost lines; `clog_shutdown` reports lines lost at the
  end of a run; a C++-only project can add clog; `setup.sh` removed.
- v1.5.0: `CLOG_MIN_LEVEL` CMake option for release builds; `clog_mac.c` calls
  `va_end`; host test of the Mac backend (`tests/test_clog_mac.c`).

## Code Constraints

- **C89/C90 strict** — no `//` comments, no mixed declarations, no VLAs
- **`-pedantic` clean for callers** (the `test_header_*` tests): the variadic macros are C99, and clog.h silences the warning for their definitions, under `-pedantic-errors` too. Keep them `CLOG_X(...)`: a named first parameter brings a warning at every call without arguments
- **No dynamic allocation** — static buffers only (256B POSIX, 384B Mac)
- **POSIX impl** needs `_XOPEN_SOURCE 600` before includes (old C libraries); Darwin must not have it
- **Under 600 lines total** across clog.h + clog_common.h + clog_posix.c + clog_mac.c
- **Not interrupt-safe** — never call from ASR/notifier/ISR

## Architecture

- `include/clog.h` — public API: 8 functions, 4 convenience macros, 3 flush mode constants, compile-time stripping via `CLOG_STRIP` / `CLOG_MIN_LEVEL`
- `src/clog_common.h` — private: everything the backends share (settings, `clog_init`, `clog_write`, `clog_shutdown`, the lost-line report), included by the backend being built, which gives it five `clog_port_` functions
- `src/clog_posix.c` — fprintf to stderr/file, gettimeofday() timestamps
- `src/clog_mac.c` — File Manager (Create/FSOpen/FSWrite/FSClose), TickCount() timestamps
- `tests/old_gcc.sh` — the build and tests under GCC 2.95 and 3.3, as CI runs them
- `tests/test_clog.c` — POSIX backend; `tests/test_clog_mac.c` — Mac backend over a fake File Manager; `tests/test_strip.c` — `CLOG_STRIP` and `CLOG_MIN_LEVEL`
- `CMakeLists.txt` — selects implementation via `CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC|RetroCarbon"`, supports `add_subdirectory()` via `CLOG_BUILD_TESTS` option

## Retro68 Toolchain

- 68k: `CMAKE_SYSTEM_NAME` = `Retro68`, toolchain = `retro68.toolchain.cmake`
- PPC: `CMAKE_SYSTEM_NAME` = `RetroPPC`, toolchain = `retroppc.toolchain.cmake`
- Carbon: `CMAKE_SYSTEM_NAME` = `RetroCarbon`, toolchain = `retrocarbon.toolchain.cmake`

## Spec Artifacts

History only (they no longer match the code): `spec.md` and `specs/001-clog-library/`: spec.md, plan.md, tasks.md, research.md, contracts/, data-model.md, quickstart.md. Constitution at `.specify/memory/constitution.md` (v2.0.0, 9 principles).
