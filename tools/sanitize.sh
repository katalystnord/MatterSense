#!/bin/sh
# sanitize.sh -- the suite again, under address and undefined-behaviour
# sanitizers, in its own build directory (the instrumentation changes the
# object code, so it never shares a tree with the binaries anyone runs).
#
# Leak detection is off: Qt and VTK keep singletons alive to exit by design,
# and their housekeeping would bury anything of ours. The target here is
# memory errors and undefined arithmetic, which ASan and UBSan report exactly.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build="$here/build-sanitize"
cmake -S "$here" -B "$build" -G Ninja -DMS_SANITIZE=ON >/dev/null
# An option CMake does not know is only a remark to it: after the rename this
# script set the old name and ran the suite with no sanitizer at all.
grep -q '^MS_SANITIZE:BOOL=ON' "$build/CMakeCache.txt" && grep -q 'fsanitize=address' "$build/build.ninja" \
    || { echo "sanitize.sh: the build is not sanitized" >&2; exit 1; }
cmake --build "$build"
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)
[ "$jobs" -le 8 ] || jobs=8
( cd "$build" && ASAN_OPTIONS=detect_leaks=0 ctest -j "$jobs" --output-on-failure )
