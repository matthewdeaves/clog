# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

clog — Minimal C89 logging library for Classic Macintosh and modern systems. One header (`clog.h`), two implementations (`clog_posix.c`, `clog_mac.c`). Standalone library with zero consumer dependencies.

## Build & Test

```bash
# POSIX build + test
mkdir -p build && cd build && cmake .. && make && ctest --output-on-failure
```

What a log call costs a 68000, in the `home-server/retro68:1` image, with
GameKit beside clog or at `-DGAMEKIT_DIR=...` (its `tools/sim68k` counts cycles,
without the disk). The test fails when a figure or the size changes;
`build-68k/cycles.txt` is then the new table for `tests/cycles.txt`:

```bash
cmake -S . -B build-68k -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake &&
cmake --build build-68k && ctest --test-dir build-68k --output-on-failure
```

The last line of `tests/cycles.txt` is the size a program carries for
`clog_mac.c` at `-O2`, over the test's own headers. Its figures and the cycles
are written there only: other pages point to it.

`.specify/scripts`, `.specify/templates` and `.claude/commands/speckit.*` are
a third-party tool kept until the owner decides: not clog's code, leave them.

CI also runs both backends' tests under AddressSanitizer and UBSan
(`-DCMAKE_C_FLAGS=-fsanitize=address,undefined`), and fails on: heap use
(`test_no_heap_*`), 600 lines or more (`health`), a 68k function over 384 bytes of
stack (built without optimising and for size), and a release tag that is not the
project's version.

CI builds and tests on Ubuntu and macOS with their current compilers, and on
Linux with GCC 2.95 and 3.3, and cross-compiles for 68k, PowerPC and Carbon
with Retro68. It does not run the Classic Mac builds, on a Mac or an emulator,
or build with Apple's own GCC.

`cmake --build build --target health` (CI runs it) needs `lizard` 1.24.3,
`cppcheck`, `clang-tidy`, `shellcheck` and `jscpd` 5.4.4: 60 lines and
complexity 15 a function (the tests' too), no clone of 10 lines in `src` and
`include`, no dead code (macros and struct fields by `tools/unused.cmake`), no
finding. A finding is mended, or excused where it stands. Sizes are lizard and
not clang-tidy, which has no cyclomatic limit. clang-tidy does not read
`tests/cycles.c`: it needs GameKit's 68000 assembly, so only the Retro68 build of
the cycles test compiles it.

`cmake --build build --target mutants` (before a release; image
`home-server/retro-ci:3-council`, Mull for clang 19) must catch 80 % of the
changed programs. Every survivor is sorted: a test added (lost and torn state
across `clog_init`, a short `fwrite`, the sink's NUL, which file is synced, the
time of the shutdown report), code removed (a seek and an initial value in the
Mac's `mark_run`), or `mull-ignore` on the line, where the behaviour is the
same. What Mull cannot make, the build guards: a lost `va_end` (clang-tidy) and
the line buffer on the stack (68k).

Before a release, run the cycles test too (the command is under "What a log call
costs a 68000" above): CI has no GameKit, and a build without it leaves the test
out with a STATUS line.

Cross-compiling for 68k, PPC and Carbon: the commands are in
[docs/usage.md](docs/usage.md#building-for-classic-mac), and only there.

## Separation

clog writes log lines and knows nothing about who calls it: no networking, no
application or library names in the sources.

Every public function stays: `clog_set_append` has no user in the repos here,
but a program of the owner's that is not on this machine calls it.

## Recent Changes

- v1.7.4: clog takes `-O2` where neither a build type nor a flag says how to
  optimise, also in a project that adds it (`test_optimised_*`). Files for a
  release are made on our own machines; there is no release workflow.
- v1.7.3: `%s`, `%d`, `%u`, `%ld` and `%lu` are formatted by clog, a Mac line is
  one `PBWriteSync` at the end of the file and its time takes no 32-bit division:
  a line costs a 68000 less. From an outside review: a cut lost-line report ends
  its own line, the Mac's flush passes no stray completion routine, an
  interrupted `fsync` is tried again, a NULL format is dropped, a file too long
  for `ftell` still gets its line ending, and the lost count is unsigned.
  `clog_mac.c` grows by about 550 bytes of code at `-O2`, most of it the
  formatting.
- v1.7.2: a project that adds clog gets the library and nothing more: no
  `GAMEKIT_DIR` in its cache (it sent a project of its own to the wrong GameKit),
  and no tests or `enable_testing()` unless it sets `CLOG_BUILD_TESTS`.
- v1.7.1: a network sink that calls `clog_init` no longer gets the old run's line
  into the new log; under a flush mode the lost-line report goes to disk as a
  warning does; less stack in a Classic Mac's `clog_init`, within 384 bytes at `-Os`.
- v1.7.0: `clog_set_stamp`; a line costs a 68000 a fifth to just over half of
  what it did (prefix by hand, text before the first `%` not formatted); an appended run
  on a POSIX log that cannot be read starts on a line of its own, and on a Mac
  `clog_init` fails if the run's mark is cut short; a project that adds clog
  gets no `-Werror` from it.
  On POSIX, a clock set back no longer holds the time at 0. A plain
  `set(CLOG_MIN_LEVEL 2)` in the project that adds clog counts at the first configure.
- v1.6.1: a run appended after a cut line starts on a line of its own; smaller on a Mac;
  no library in the release any more, only the sources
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
- **Plain functions, not macros,** between the common code and a backend: measured (x86-64, instructions a line) a Mac line 1727 -> 1745, POSIX 2291 -> 2004, a filtered one 42 -> 41, and the 68k -Os library 2299 -> 2217 bytes, so macros buy nothing

## Architecture

- `include/clog.h` — public API: 9 functions, 4 convenience macros, 3 flush mode constants, compile-time stripping via `CLOG_STRIP` / `CLOG_MIN_LEVEL`
- `src/clog_common.h` — private: everything the backends share (settings, `clog_init`, `clog_write`, `clog_shutdown`, the lost-line report), included by the backend being built, which gives it five `clog_port_` functions
- `src/clog_posix.c` — fwrite to stderr or a file (fprintf for the run mark), gettimeofday() timestamps
- `src/clog_mac.c` — File Manager (Create/FSOpen, one `PBWriteSync` a line, `FSWrite` for the run mark, FSClose), TickCount() timestamps
- `tests/old_gcc.sh` — the build and tests under GCC 2.95 and 3.3, as CI runs them
- `tests/test_clog.c` — POSIX backend; `tests/test_clog_mac.c` — Mac backend over a fake File Manager; `tests/test_strip.c` — `CLOG_STRIP` and `CLOG_MIN_LEVEL`
- `CMakeLists.txt` — selects implementation via `CMAKE_SYSTEM_NAME MATCHES "Retro68|RetroPPC|RetroCarbon"`, supports `add_subdirectory()` via `CLOG_BUILD_TESTS` option

## Retro68 Toolchain

- 68k: `CMAKE_SYSTEM_NAME` = `Retro68`, toolchain = `retro68.toolchain.cmake`
- PPC: `CMAKE_SYSTEM_NAME` = `RetroPPC`, toolchain = `retroppc.toolchain.cmake`
- Carbon: `CMAKE_SYSTEM_NAME` = `RetroCarbon`, toolchain = `retrocarbon.toolchain.cmake`

## Spec Artifacts

History only (they no longer match the code): `spec.md` and `specs/001-clog-library/`: spec.md, plan.md, tasks.md, research.md, contracts/, data-model.md, quickstart.md. Constitution at `.specify/memory/constitution.md` (v2.0.0, 9 principles).
