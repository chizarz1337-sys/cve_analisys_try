#!/usr/bin/env bash
#
# Builds a dedicated ASan+UBSan configuration of the UniShop library and the
# AI_auto test suite, then runs it. Extra arguments are forwarded to the test
# runner (for example --suite unit or --test <name>).
#
# Any sanitizer report aborts the affected test process, so the runner turns it
# into a failed test instead of silently continuing.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
AI_DIR="$(cd "$HERE/.." && pwd)"
BUILD_DIR="$AI_DIR/build-san"

cmake -S "$AI_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build "$BUILD_DIR" -j

ASAN_OPTIONS="detect_leaks=1:abort_on_error=1:strict_string_checks=1:detect_stack_use_after_return=1" \
UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" \
    "$BUILD_DIR/unishop_tests_ai" "$@"