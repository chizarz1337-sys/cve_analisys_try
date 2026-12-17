#!/usr/bin/env bash
# Real Mull mutation testing inside the podman container from podman.md.
#
# Usage:
#   tooling/mull.sh [workers]
#   MULL_KDF_ITERATIONS=10000 MULL_LOG=mull-40m.log tooling/mull.sh
#
# The container is created on first use, and clang/cmake/ninja/Mull are
# installed inside it if missing. The project directory is mounted at
# /workspace, so build products and artifacts stay in the repository.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
container="mull-dev"
workers="${1:-$(nproc)}"
kdf_iterations="${MULL_KDF_ITERATIONS:-10}"
log_name="${MULL_LOG:-mull.log}"
out="$root/artifacts/mull"
mkdir -p "$out"

if ! podman container exists "$container"; then
    podman run -d --name "$container" \
        -v "$root:/workspace:Z" -w /workspace \
        docker.io/library/ubuntu:26.04 sleep infinity >/dev/null
fi
if [[ "$(podman inspect -f '{{.State.Running}}' "$container")" != "true" ]]; then
    podman start "$container" >/dev/null
fi

if ! podman exec "$container" bash -lc 'command -v clang >/dev/null 2>&1'; then
    echo "== installing build tools in $container =="
    podman exec "$container" bash -lc \
        'apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq clang cmake ninja-build curl sudo lsb-release gnupg'
fi

major="$(podman exec "$container" clang -dumpversion | cut -d. -f1)"
if ! podman exec "$container" bash -lc 'command -v mull-runner >/dev/null 2>&1'; then
    echo "== installing Mull for LLVM $major in $container =="
    podman exec "$container" bash -lc \
        "curl -1sLf 'https://dl.cloudsmith.io/public/mull-project/mull-stable/setup.deb.sh' | bash && apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq mull-$major"
fi

plugin="/usr/lib/mull-ir-frontend-$major"
echo "== build with Mull (LLVM $major) =="
podman exec "$container" bash -lc \
    "cd /workspace && cmake -S . -B build/mull -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang -DENABLE_MULL=ON -DMULL_PLUGIN=$plugin -DMULL_KDF_ITERATIONS=$kdf_iterations && cmake --build build/mull"

echo "== mull-runner =="
set +e
podman exec "$container" bash -lc \
    "cd /workspace && mull-runner --timeout 120000 --minimum-timeout 5000 --workers $workers --no-cache --allow-surviving --ide-reporter-show-killed build/mull/unishop_tests 2>&1 | tee artifacts/mull/$log_name"
status=${PIPESTATUS[0]}
set -e

grep -E "Killed mutants|Survived mutants|Mutation score|Surviving mutants|Total execution" \
    "$out/$log_name" || true
exit "$status"