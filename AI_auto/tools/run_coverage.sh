#!/usr/bin/env bash
#
# Builds a dedicated gcov configuration, runs the whole test suite in a single
# process (so .gcda data is written once) and produces text and HTML gcovr
# reports for src/ only.
#
# Usage: tools/run_coverage.sh [report_dir]
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
AI_DIR="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$AI_DIR/.." && pwd)"
BUILD_DIR="$AI_DIR/build-cov"
REPORT_DIR="$(realpath -m "${1:-$AI_DIR/reports/coverage}")"

cmake -S "$AI_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Debug -DENABLE_COVERAGE=ON
cmake --build "$BUILD_DIR" -j

"$BUILD_DIR/unishop_tests_ai" --no-fork

mkdir -p "$REPORT_DIR"

cd "$BUILD_DIR"
gcovr \
    "$BUILD_DIR" \
    --root "$ROOT" \
    --filter "$ROOT/src/" \
    --merge-mode-functions=merge-use-line-min \
    --txt \
    --output "$REPORT_DIR/coverage.txt"

gcovr \
    "$BUILD_DIR" \
    --root "$ROOT" \
    --filter "$ROOT/src/" \
    --merge-mode-functions=merge-use-line-min \
    --txt --txt-metric branch \
    --output "$REPORT_DIR/coverage-branches.txt"

gcovr \
    "$BUILD_DIR" \
    --root "$ROOT" \
    --filter "$ROOT/src/" \
    --merge-mode-functions=merge-use-line-min \
    --html --html-details \
    --output "$REPORT_DIR/index.html" \
    --print-summary

echo
echo "line text report  : $REPORT_DIR/coverage.txt"
echo "branch text report: $REPORT_DIR/coverage-branches.txt"
echo "html report       : $REPORT_DIR/index.html"