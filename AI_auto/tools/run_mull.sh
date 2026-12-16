#!/usr/bin/env bash
#
# Runs Mull mutation testing of src/ inside the mull-dev-try container.
# The repository is mounted at /workspace (see podman.md).
#
# Configuration: Clang 22 + Mull plugin, library-only instrumentation through
# -DENABLE_MULL=ON in AI_auto/CMakeLists.txt.
set -euo pipefail

CONTAINER="${MULL_CONTAINER:-mull-dev-try}"

podman start "$CONTAINER" > /dev/null 2>&1 || true

podman exec "$CONTAINER" bash -lc '
    set -e
    cd /workspace
    cmake -S AI_auto -B AI_auto/build-mull -DCMAKE_BUILD_TYPE=Debug \
          -DCMAKE_C_COMPILER=clang-22 -DENABLE_MULL=ON \
          -DMULL_PLUGIN=/usr/lib/mull-ir-frontend-22
    cmake --build AI_auto/build-mull -j
    mull-runner-22 AI_auto/build-mull/unishop_tests_ai \
        --workers=4 --reporters=IDE \
        --report-dir=AI_auto/reports/mull --allow-surviving --timeout=10000 \
        | tee AI_auto/reports/mull/latest.log
'