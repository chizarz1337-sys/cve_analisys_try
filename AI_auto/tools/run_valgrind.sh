#!/usr/bin/env bash
#
# Runs the AI_auto test suite under Valgrind memcheck with full leak checking.
# The runner is started with --no-fork so that every test executes inside the
# same Valgrind-controlled process (forked children would otherwise be invisible
# to memcheck). Any memory error or leak makes Valgrind exit with code 99.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
AI_DIR="$(cd "$HERE/.." && pwd)"
BUILD_DIR="$AI_DIR/build"

cmake -S "$AI_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$BUILD_DIR" -j

valgrind \
    --tool=memcheck \
    --leak-check=full \
    --show-leak-kinds=all \
    --errors-for-leak-kinds=all \
    --track-origins=yes \
    --error-exitcode=99 \
    "$BUILD_DIR/unishop_tests_ai" --no-fork "$@"