#!/usr/bin/env bash
# Verifies that the CMake target added for CORE-026 configures, builds with the
# project's warning flags and passes through CTest. Portable subset only.
set -u
PROJ="/mnt/c/Users/jotam/.config/freebuff-desktop/local-projects/e82d407e-b437-4e86-859b-5071d6658bfd/vanilla-core-plus"
BUILD="/tmp/vcp-core026-cmake"
rm -rf "$BUILD"
status=0

cmake -S "$PROJ" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    > "$BUILD.configure.log" 2>&1 || { echo "CONFIGURE_EXIT=$?"; tail -20 "$BUILD.configure.log"; exit 1; }
echo "CONFIGURE_EXIT=0"

cmake --build "$BUILD" --target vcp_core026_identity_tests -j 2 \
    > "$BUILD.build.log" 2>&1 || { echo "BUILD_EXIT=$?"; tail -30 "$BUILD.build.log"; exit 1; }
echo "BUILD_EXIT=0"

ctest --test-dir "$BUILD" -R vcp_core026_identity_tests --output-on-failure \
    > "$BUILD.ctest.log" 2>&1 || status=1
grep -E "tests passed|tests failed|Test #" "$BUILD.ctest.log" | head -5
echo "CTEST_EXIT=$status"
exit $status
