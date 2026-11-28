#!/usr/bin/env python3
"""Calibrates the benchmark on this machine: runs lens_bench in full several times at the reference
settings (ultra, 1080p, windowed) and writes the median of what each scene measured into
games/bench/logic/References.inc, so that this machine scores 10,000.

Run it on AC power with nothing else running, with a release build:
    python3 tools/calibrate_bench.py [--runs 3] [--binary build-release/games/bench/lens_bench]
Everything stays local; nothing is uploaded.
"""
import argparse
import json
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--binary", default=str(ROOT / "build-release/games/bench/lens_bench"))
    parser.add_argument("--output", default=str(ROOT / "games/bench/logic/References.inc"))
    parser.add_argument("--dry-run", action="store_true", help="print the table, write nothing")
    args = parser.parse_args()

    measured: dict[str, list[float]] = {}
    order: list[str] = []
    with tempfile.TemporaryDirectory() as tmp:
        for run in range(args.runs):
            results = Path(tmp) / f"run{run}.json"
            print(f"run {run + 1} of {args.runs} ...", flush=True)
            subprocess.run([args.binary, "--preset", "ultra", "--resolution", "1080p", "--window", "windowed",
                            "--results", str(results)], check=True)
            data = json.loads(results.read_text())
            for scene in data["scenes"]:
                if scene["name"] not in measured:
                    order.append(scene["name"])
                measured.setdefault(scene["name"], []).append(scene["measured"])

    lines = []
    for name in order:
        values = measured[name]
        median = statistics.median(values)
        spread = (max(values) - min(values)) / median * 100.0 if median else 0.0
        print(f"  {name:10s} median {median:9.3f}  (spread {spread:4.1f}% over {len(values)} runs)")
        lines.append(f'{{"{name}", {median:.4f}}},')
    if args.dry_run:
        return 0
    Path(args.output).write_text("\n".join(lines) + "\n")
    print(f"written {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
