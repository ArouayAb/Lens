#!/usr/bin/env python3
"""Builds and tests the presets and says the result in a few lines.

    tools/verify.py [--presets debug,release,sanitize] [--build-only] [--logs DIR]

For each preset: configure, build and run ctest, all quiet. The whole output of every step goes to a file in the logs folder (default build-logs/);
the screen gets one line for each preset, and for a build that fails the compiler's diagnostics (file:line: message), at most MAX_DIAGNOSTICS of them.
One failing preset does not stop the others. The exit code is 0 only when every preset built and every test passed.
"""
import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_PRESETS = ["debug", "release", "sanitize"]
MAX_DIAGNOSTICS = 8   # the lines of compiler errors shown for one preset
MAX_FAILED_NAMES = 5  # the failing tests named on the screen for one preset

DIAGNOSTIC = re.compile(r"^(?:\S+?:\d+(?::\d+)?: (?:fatal )?error:.*|.*\bld: .*|.*undefined symbols?.*|.*CMake Error.*)$", re.IGNORECASE)
CTEST_SUMMARY = re.compile(r"tests passed(?:, (\d+) tests failed)? out of (\d+)")
CTEST_FAILED_LINE = re.compile(r"^\s*\d+ - (.+?) \((?:Failed|Timeout|SEGFAULT|Subprocess aborted|Not Run|Exception.*?)\)\s*$")


def diagnostics(log: str) -> list[str]:
    """The lines of a build log that say what is wrong, in order, without repeats."""
    seen: list[str] = []
    for line in log.splitlines():
        line = line.strip()
        if DIAGNOSTIC.match(line) and line not in seen:
            seen.append(line)
    return seen


def test_result(log: str) -> tuple[int, int, list[str]]:
    """(passed, total, names of the failing tests) from the output of ctest; total 0 when ctest said nothing."""
    summary = CTEST_SUMMARY.search(log)
    if not summary:
        return 0, 0, []
    failed, total = int(summary.group(1) or 0), int(summary.group(2))
    names = [m.group(1) for m in map(CTEST_FAILED_LINE.match, log.splitlines()) if m]
    return total - failed, total, names


def run(command: list[str], log_file: Path) -> tuple[int, str]:
    """Runs a command, keeps all of its output in the log file and gives it back."""
    process = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    log_file.write_text(process.stdout)
    return process.returncode, process.stdout


def verify(preset: str, logs: Path, build_only: bool) -> tuple[bool, list[str]]:
    """Runs one preset. Returns whether it is fine, and the lines to print."""
    started = time.time()
    lines: list[str] = []
    for step, command in (("configure", ["cmake", "--preset", preset]), ("build", ["cmake", "--build", "--preset", preset])):
        code, output = run(command, logs / f"{preset}-{step}.log")
        if code != 0:
            found = diagnostics(output)[:MAX_DIAGNOSTICS] or output.strip().splitlines()[-MAX_DIAGNOSTICS:]
            lines.append(f"{preset:<9} {step} FAILED ({time.time() - started:.0f}s), log: {logs / f'{preset}-{step}.log'}")
            lines.extend(f"    {line}" for line in found)
            return False, lines
    if build_only:
        return True, [f"{preset:<9} build ok ({time.time() - started:.0f}s)"]
    code, output = run(["ctest", "--preset", preset], logs / f"{preset}-test.log")
    passed, total, names = test_result(output)
    if total == 0:  # ctest said nothing we can read: never call that a pass
        lines.append(f"{preset:<9} tests did not run ({time.time() - started:.0f}s), log: {logs / f'{preset}-test.log'}")
        return False, lines
    ok = code == 0 and passed == total
    lines.append(f"{preset:<9} build ok, tests {passed}/{total} {'ok' if ok else 'FAILED'} ({time.time() - started:.0f}s)")
    if not ok:
        lines.extend(f"    failed: {name}" for name in names[:MAX_FAILED_NAMES])
        if len(names) > MAX_FAILED_NAMES:
            lines.append(f"    ... and {len(names) - MAX_FAILED_NAMES} more, see {logs / f'{preset}-test.log'}")
    return ok, lines


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--presets", default=",".join(DEFAULT_PRESETS), help="comma separated; also profile, tsan")
    parser.add_argument("--build-only", action="store_true", help="configure and build only (a quiet build)")
    parser.add_argument("--logs", default="build-logs", help="where the whole output of each step is kept")
    options = parser.parse_args(arguments)
    logs = Path(options.logs)
    logs.mkdir(parents=True, exist_ok=True)
    everything_fine = True
    for preset in [p for p in options.presets.split(",") if p]:
        fine, lines = verify(preset, logs, options.build_only)
        print("\n".join(lines), flush=True)
        everything_fine = everything_fine and fine
    print("verdict: " + ("all fine" if everything_fine else "FAILED"))
    return 0 if everything_fine else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
