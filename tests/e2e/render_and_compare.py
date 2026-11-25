#!/usr/bin/env python3
"""Draws the demo scene on the GPU with lens_offscreen and compares the picture with the golden one.

Usage: render_and_compare.py <lens_offscreen> <golden.png> <image_diff.py> <output.png>
Exit code 77 (skipped) where there is no usable GPU, 1 if the picture is too different from the golden one.
"""
import os
import re
import subprocess
import sys

offscreen, golden, diff, output = sys.argv[1:5]
if os.path.exists(output):
    os.remove(output)
drawn = subprocess.run([offscreen, "--output", output, "--width", "320", "--height", "180", "--time", "1.0"], capture_output=True, text=True)
if drawn.returncode != 0:
    if re.search(r"vulkan|gpu|device|display", drawn.stderr, re.I):
        print("no usable GPU, skipped:", drawn.stderr.strip())
        sys.exit(77)
    print("lens_offscreen failed:", drawn.stderr)
    sys.exit(1)
compared = subprocess.run([sys.executable, "-I", diff, output, golden], capture_output=True, text=True)
print(compared.stdout.strip())
if compared.returncode != 0:
    print(f"the picture differs from the golden one {golden}; the new picture is {output}")
sys.exit(compared.returncode)
