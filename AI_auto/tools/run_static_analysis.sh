#!/usr/bin/env bash
#
# Static analysis of the UniShop sources and the AI_auto test suite:
#   1) GCC   with -Wall -Wextra -Wpedantic -Wconversion -Wshadow
#   2) Clang with the same flags
#   3) GCC   -fanalyzer
#   4) cppcheck --enable=all --inconclusive --check-level=exhaustive
#   5) Clang Static Analyzer through scan-build
#
# All raw output is stored in AI_auto/reports/static-analysis/.
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
AI_DIR="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$AI_DIR/.." && pwd)"
OUT="$AI_DIR/reports/static-analysis"
BUILD="$AI_DIR/build-analyzer"
FLAGS=(-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

mkdir -p "$OUT"

{
    echo "gcc: $(gcc --version | head -1)"
    echo "clang: $(clang --version | head -1)"
    echo "cppcheck: $(cppcheck --version)"
    echo "scan-build: $(scan-build --version 2>&1 | head -1)"
} > "$OUT/versions.txt"

run_compiler() {
    local compiler="$1" log="$2"
    : > "$log"
    local failed=0
    for source in "$ROOT"/src/*.c; do
        if ! "$compiler" "${FLAGS[@]}" -I"$ROOT/include" -c "$source" \
                -o "/tmp/sa_$(basename "$source" .c).o" 2>> "$log"; then
            failed=1
        fi
    done
    for source in "$AI_DIR"/tests/*.c; do
        if ! "$compiler" "${FLAGS[@]}" -D_POSIX_C_SOURCE=200809L \
                -I"$ROOT/include" -I"$AI_DIR/tests" -c "$source" \
                -o "/tmp/sa_t_$(basename "$source" .c).o" 2>> "$log"; then
            failed=1
        fi
    done
    echo "compiler exit: $failed" >> "$log"
}

run_compiler gcc "$OUT/gcc-strict.log"
run_compiler clang "$OUT/clang-strict.log"

: > "$OUT/gcc-analyzer.log"
for source in "$ROOT"/src/*.c; do
    gcc -fanalyzer "${FLAGS[@]}" -I"$ROOT/include" -c "$source" \
        -o "/tmp/sa_an_$(basename "$source" .c).o" 2>> "$OUT/gcc-analyzer.log"
done

cppcheck --enable=all --inconclusive --check-level=exhaustive \
    --std=c11 --platform=unix64 --inline-suppr \
    --suppress=missingIncludeSystem \
    -I"$ROOT/include" -I"$AI_DIR/tests" \
    "$ROOT/src" "$ROOT/include" "$AI_DIR/tests" \
    2> "$OUT/cppcheck.log" > /dev/null

rm -rf "$BUILD"
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_C_COMPILER=clang \
      -DBUILD_TESTING=OFF -DBUILD_FUZZERS=OFF > /dev/null
scan-build --status-bugs cmake --build "$BUILD" -j \
    > "$OUT/scan-build.log" 2>&1 || true

echo "raw reports: $OUT"
grep -c "warning:" "$OUT/gcc-strict.log" "$OUT/clang-strict.log" 2>/dev/null || true
grep -E "warning:|error:" "$OUT/cppcheck.log" | head -20
tail -2 "$OUT/scan-build.log"