#!/bin/sh
# clog.h, and calls to it, must compile without a warning under
# -pedantic-errors in C89 and C++98, with gcc and with clang; a wrong format
# argument must still warn; and a C++ program must link to the C library.  Run
# by ctest as: sh tests/header.sh path/to/libclog.a
set -e

lib=$1
tests=$(dirname "$0")
out=$(mktemp -d ./header.XXXXXX)      # in the build folder
trap 'rm -rf "$out"' EXIT

checked=0
for pair in "gcc g++" "clang clang++"; do
    set -- $pair
    cc=$1
    cxx=$2
    if ! command -v "$cc" >/dev/null; then
        echo "$cc not found: skipped"
        continue
    fi
    if ! command -v "$cxx" >/dev/null; then
        echo "$cxx not found: the C++ half is skipped"
        cxx=
    fi
    flags="-pedantic-errors -Wall -Wextra -Werror -I$tests/../include"
    # not every compiler has the option by name
    if echo 'int i;' |
            "$cc" -Werror -Wvariadic-macros -x c -fsyntax-only -; then
        flags="$flags -Wvariadic-macros"
    fi
    for strip in "" -DCLOG_STRIP; do
        "$cc" -std=c89 $flags $strip -x c -fsyntax-only "$tests/header.cpp"
        [ -z "$cxx" ] ||
            "$cxx" -std=c++98 $flags $strip -fsyntax-only "$tests/header.cpp"
    done
    printf '#include "clog.h"\nvoid f(void) { CLOG_ERR("%%d", "x"); }\n' \
        >"$out/wrong.c"
    if "$cc" -std=c89 $flags -fsyntax-only "$out/wrong.c" 2>"$out/wrong.txt" ||
            ! grep -q format "$out/wrong.txt"; then
        echo "$cc: no warning of a wrong format argument"
        exit 1
    fi
    # without extern "C" this does not link
    if [ -n "$cxx" ]; then
        "$cxx" -std=c++98 $flags "$tests/header.cpp" "$lib" -o "$out/cpp"
        "$out/cpp"
    fi
    checked=1
done
[ $checked = 1 ]
