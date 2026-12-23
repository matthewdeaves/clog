# Using clog

The front page has the quick start. This is the detail.

## Compile-time stripping

```
-DCLOG_STRIP          # Remove all logging (zero overhead)
-DCLOG_MIN_LEVEL=2    # Keep only ERR and WRN
```

## Release builds

On a Classic Mac every line written is a synchronous File Manager call, so a
game or other real-time program should ship with warnings and errors only,
flushed to disk:

```bash
cmake ... -DCLOG_MIN_LEVEL=2   # applies to everything linking the clog target
```

```c
clog_set_flush(CLOG_FLUSH_ERRORS);
clog_init("MyApp", CLOG_LVL_WARN);
```

## Custom output file

```c
clog_set_file("debug.log");   /* Call before clog_init */
clog_init("MyApp", CLOG_LVL_DBG);
```

POSIX defaults to stderr. Classic Mac defaults to a text file named after the app.

On Classic Mac, `clog_init` returns -1 rather than open an existing file whose
type is not `TEXT`. If the application has the same name as the one passed to
`clog_init` and sits in the default folder, choose another name with
`clog_set_file`.

## Append mode

```c
clog_set_file("debug.log");
clog_set_append(1);           /* Preserve existing file content */
clog_init("MyApp", CLOG_LVL_DBG);
```

## Flush mode

Control when log data is flushed to disk. Without flushing, data can be lost on crash — on Classic Mac, `FSWrite` alone provides no guarantee bytes reach disk (Inside Macintosh IV).

```c
clog_set_flush(CLOG_FLUSH_ALL);     /* Flush every write to disk */
clog_set_flush(CLOG_FLUSH_ERRORS);  /* Flush ERR and WARN only */
clog_set_flush(CLOG_FLUSH_NONE);    /* No flush (default, fastest) */
clog_init("MyApp", CLOG_LVL_DBG);
```

| Mode | Classic Mac | POSIX | Use case |
|------|------------|-------|----------|
| `CLOG_FLUSH_NONE` | No flush after `FSWrite` | No `fflush` or `fsync` (stdio buffering) | Maximum throughput |
| `CLOG_FLUSH_ALL` | `FlushFile` after every write | `fflush` + `fsync` | Crash debugging |
| `CLOG_FLUSH_ERRORS` | `FlushFile` for ERR/WARN | `fflush` + `fsync` for ERR/WARN | Balance: important messages survive, debug stays fast |

## Network sink

```c
void my_sink(const char *msg, int len, void *user_data) {
    send_over_network(msg, len);
}
clog_set_network_sink(my_sink, NULL);
```

Each formatted log line is delivered to the callback before being written to file. Useful for remote log collection from Classic Macs. Re-entrant calls from within the sink are suppressed.

## Platforms

| Platform | Output | Timestamp |
|----------|--------|-----------|
| POSIX | stderr or file (stdio) | gettimeofday() ms delta |
| 68k Mac | File Manager text file | TickCount() ms delta |
| PPC Mac | File Manager text file | TickCount() ms delta |

## Memory Footprint

Static allocation only, zero heap usage:

| Platform | State struct | Format buffer | Total |
|----------|-------------|---------------|-------|
| POSIX | ~50 bytes | 256 bytes | ~310 bytes |
| Classic Mac | ~50 bytes | 384 bytes | ~440 bytes |

## Building for Classic Mac

You need [Retro68](https://github.com/matthewdeaves/Retro68). Each build makes
`libclog.a`.

```bash
# 68k (Retro68)
mkdir -p build-68k && cd build-68k
cmake .. -DCMAKE_TOOLCHAIN_FILE=~/Retro68-build/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
make

# PPC (Retro68)
mkdir -p build-ppc && cd build-ppc
cmake .. -DCMAKE_TOOLCHAIN_FILE=~/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
make
```
