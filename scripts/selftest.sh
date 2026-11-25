#!/usr/bin/env bash
# Runs the app headlessly-in-spirit: it resizes itself, closes itself, and we check the result.
# Fails if the exit code is not 0 or if the validation layer reported anything.
#
# Usage: scripts/selftest.sh [executable]
set -uo pipefail

exe=${1:-build/lens_demo}
log=$(mktemp)

LENS_RESIZE_AT_FRAME=60 LENS_EXIT_AFTER_FRAMES=240 "$exe" >"$log" 2>&1
code=$?

# The loader prints harmless "duplicate layer" notices when the SDK is installed twice.
problems=$(grep -E 'Validation Layer|VUID|ERROR|error' "$log" | grep -v 'Removing layer\|VK_INSTANCE_LAYERS' || true)
recreated=$(grep -c 'Swapchain recreated' "$log" || true)

echo "exit code: $code"
echo "swapchain recreations: $recreated"
if [ -n "$problems" ]; then
    echo "validation output:"
    echo "$problems"
fi

if [ "$code" -ne 0 ] || [ -n "$problems" ] || [ "$recreated" -lt 1 ]; then
    echo "SELFTEST FAILED (full log: $log)"
    exit 1
fi
echo "SELFTEST PASSED"
rm -f "$log"
