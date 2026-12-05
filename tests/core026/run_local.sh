#!/usr/bin/env bash
# Local runner for the CORE-026 suite. Not part of the build; no network, no GTA.
set -u
PROJ="/mnt/c/Users/jotam/.config/freebuff-desktop/local-projects/e82d407e-b437-4e86-859b-5071d6658bfd/vanilla-core-plus"
cd "$PROJ" || exit 1
SRC="tests/core026/core_026_tests.cpp"
FLAGS="-std=c++17 -Wall -Wextra -Wpedantic -Werror -pthread"
status=0

echo "=== g++ version ==="
g++ --version | head -1

echo
echo "=== BUILD release (-O2 -DNDEBUG) ==="
if g++ $FLAGS -O2 -DNDEBUG "$SRC" -o /tmp/core026_release; then
    echo "BUILD_RELEASE_EXIT=0"
else
    echo "BUILD_RELEASE_EXIT=1"
    status=1
fi

echo
echo "=== BUILD debug (-O0) ==="
if g++ $FLAGS -O0 -g "$SRC" -o /tmp/core026_debug; then
    echo "BUILD_DEBUG_EXIT=0"
else
    echo "BUILD_DEBUG_EXIT=1"
    status=1
fi

echo
echo "=== RUN release ==="
if /tmp/core026_release; then
    echo "RUN_RELEASE_EXIT=0"
else
    echo "RUN_RELEASE_EXIT=$?"
    status=1
fi

echo
echo "=== RUN debug (last lines) ==="
if /tmp/core026_debug > /tmp/core026_debug.log 2>&1; then
    echo "RUN_DEBUG_EXIT=0"
else
    echo "RUN_DEBUG_EXIT=$?"
    status=1
fi
tail -3 /tmp/core026_debug.log

echo
echo "OVERALL_EXIT=$status"
exit $status
