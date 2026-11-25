#!/usr/bin/env bash
# Runs the app for a few seconds with the Vulkan SDK screenshot layer and converts one frame to a PNG.
# Needs no screen-recording permission, because the frame is read from the GPU, not from the display.
#
# Usage: scripts/capture.sh [seconds] [frame number] [output dir] [executable]
set -euo pipefail

seconds=${1:-5}
frame=${2:-120}
out=${3:-captures}
exe=${4:-build/lens_demo}

mkdir -p "$out"
rm -f "$out"/*.ppm "$out"/frame.png

VK_INSTANCE_LAYERS=VK_LAYER_LUNARG_screenshot \
VK_SCREENSHOT_FRAMES="$frame" \
VK_SCREENSHOT_DIR="$out" \
    "$exe" >"$out/log.txt" 2>&1 &
pid=$!

sleep "$seconds"
if kill -0 "$pid" 2>/dev/null; then
    kill "$pid"
    wait "$pid" 2>/dev/null || true
else
    echo "the application exited early, see $out/log.txt" >&2
fi

if [ -f "$out/$frame.ppm" ]; then
    python3 "$(dirname "$0")/ppm2png.py" "$out/$frame.ppm" "$out/frame.png"
    # KEEP_PPM=1 keeps the full-resolution raw frame, for exact pixel comparisons.
    [ -n "${KEEP_PPM:-}" ] || rm -f "$out"/*.ppm
else
    echo "no frame was captured, see $out/log.txt" >&2
    exit 1
fi
