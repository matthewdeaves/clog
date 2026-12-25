#!/bin/sh
# Build and run clog with a GCC from before 4.6, in a throwaway container of
# the matching old Debian (see .github/workflows/ci.yml).  Run it as
#   sh tests/old_gcc.sh SUITE COMPILER "FLAGS"
# from the clog folder.  It installs packages: not for your own computer.
# The flags are meant to split into words.
# shellcheck disable=SC2086
set -e

suite=$1
cc=$2
flags="$3 -Wall -Werror -Iinclude"
out=$(mktemp -d)

# The archive is frozen: its signatures, where it has any, have expired
echo "deb http://archive.debian.org/debian $suite main" >/etc/apt/sources.list
apt="apt-get -o Acquire::http::Pipeline-Depth=0"
$apt update -qq
DEBIAN_FRONTEND=noninteractive $apt install -y -qq --force-yes \
    "$cc" libc6-dev >/dev/null
$cc --version | head -1

mac="-Wno-multichar -Itests/mac_stubs"
$cc $flags $mac tests/test_clog_mac.c src/clog_mac.c -o "$out/mac"
$cc $flags $mac -DTARGET_API_MAC_CARBON=1 \
    tests/test_clog_mac.c src/clog_mac.c -o "$out/carbon"
for def in -DCLOG_STRIP -DCLOG_MIN_LEVEL=2; do
    $cc $flags $def tests/test_strip.c src/clog_posix.c -o "$out/strip"
    "$out/strip"
done

# test_clog.c fakes the library's clock and some of its stdio
$cc $flags -Dgettimeofday=fake_gettimeofday -Dfsync=fake_fsync \
    -Dfflush=fake_fflush -Dfclose=fake_fclose -Dfwrite=fake_fwrite \
    -Dftell=fake_ftell -Dfopen=fake_fopen -Dvsnprintf=fake_vsnprintf \
    -c src/clog_posix.c -o "$out/faked.o"
$cc $flags tests/test_clog.c "$out/faked.o" -o "$out/posix"

cd "$out"
for t in posix mac carbon; do
    ./$t >$t.log 2>&1 || { cat $t.log; exit 1; }
    echo "$t tests passed"
done
