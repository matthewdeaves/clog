#!/bin/sh
# clog.h, and calls to it, must compile without a warning under -pedantic in C89 and C++98, with
# gcc and with clang, and a C++ program must link to the C library.  Run by
# ctest as: sh tests/header.sh path/to/libclog.a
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
    if ! command -v "$cc" >/dev/null || ! command -v "$cxx" >/dev/null; then
        echo "$cc or $cxx not found: skipped"
        continue
    fi
    flags="-pedantic -Wall -Wextra -Werror -I$tests/../include"
    # not every compiler has the option by name
    if echo 'int i;' |
            "$cc" -Werror -Wvariadic-macros -x c -fsyntax-only -; then
        flags="$flags -Wvariadic-macros"
    fi
    for strip in "" -DCLOG_STRIP; do
        "$cc" -std=c89 $flags $strip -x c -fsyntax-only "$tests/header.cpp"
        "$cxx" -std=c++98 $flags $strip -fsyntax-only "$tests/header.cpp"
    done
    # without extern "C" this does not link
    "$cxx" -std=c++98 $flags "$tests/header.cpp" "$lib" -o "$out/cpp"
    "$out/cpp"
    checked=1
done
[ $checked = 1 ]
