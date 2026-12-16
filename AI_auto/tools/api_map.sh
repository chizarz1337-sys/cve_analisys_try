#!/usr/bin/env bash
#
# Prints the UniShop API map (public headers), the data-flow summary and the
# exact commands used to build and run the AI_auto test suite.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
INCLUDE="$ROOT/include/unishop"

echo "UniShop API map ($INCLUDE)"
echo "==============================================================="
for header in common product cart pricing auth order storage files; do
    echo
    echo "--- $header.h"
    echo "---------------------------------------------------------------"
    sed -e '/^#include/d' \
        -e '/^#ifndef/d' \
        -e '/^#define UNISHOP_/d' \
        -e '/^#endif/d' \
        "$INCLUDE/$header.h"
done

echo
echo "Data flow"
echo "==============================================================="
cat <<'FLOW'
product -> cart -> pricing -> order -> order state machine
   |                   |          |
   |                   |          +-- NEW -> PAID -> SHIPPED
   |                   |              NEW -> CANCELLED (stock released)
   |                   +-- us_price_t (subtotal, discount, tax, shipping, total)
   +-- repository (find/put/search) -> save/load (binary) / export_csv

auth: register -> login (lock after 6 failures)
              -> issue_reset (token, 900 s, single use) -> reset_password

files: parse_product_line -> product -> repository -> export_csv
       backup_file (no shell metacharacters allowed)
FLOW

echo
echo "Commands"
echo "==============================================================="
cat <<'CMDS'
Build tests : cmake -S AI_auto -B AI_auto/build && cmake --build AI_auto/build -j
Run all     : ./AI_auto/build/unishop_tests_ai
Run one     : ./AI_auto/build/unishop_tests_ai --test <test_name>
Run suite   : ./AI_auto/build/unishop_tests_ai --suite unit|table|integration|order
List tests  : ./AI_auto/build/unishop_tests_ai --list
API map     : cat AI_auto/api_map.md && ./AI_auto/tools/api_map.sh
Conditions  : cat AI_auto/test_conditions.md
Sanitizers  : ./AI_auto/tools/run_sanitizers.sh
Valgrind    : ./AI_auto/tools/run_valgrind.sh
Coverage    : ./AI_auto/tools/run_coverage.sh AI_auto/reports/coverage-after
Memory notes: cat AI_auto/memory_analysis.md
Coverage md : cat AI_auto/coverage_analysis.md
Fuzz        : python3 fuzz/gen_corpus.py AI_auto/fuzz-corpus && ./AI_auto/build-fuzz/fuzz_import AI_auto/fuzz-corpus -max_total_time=900
Mull        : ./AI_auto/tools/run_mull.sh
Static      : cat AI_auto/static_analysis.md
Fuzz report : cat AI_auto/fuzz_analysis.md
Mutation md : cat AI_auto/mutation_analysis.md
CMDS