#!/usr/bin/env python3
"""Runs the tests that the change needs, and says the result in at most 20 lines.

    tools/check.py [area|dependents|sanitize|full] [--files PATH ...] [--preset NAME]

The changed files come from git (uncommitted, new, and not yet committed) unless --files gives them. tools/areas.json says which area each belongs to and which tests the
area has; the tiers are
    area        the tests of the areas that changed,
    dependents  and of every area that includes them directly (default),
    sanitize    the same under the sanitizer,
    full        every required preset, build and tests (tools/verify.py).
A changed path that no area knows, or one that changes the build, runs the full tier and says so. The tests are found by the file they are written in (doctest's -sf filter).
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Optional

import verify

ROOT = Path(__file__).resolve().parent.parent
MAX_LINES = 20           # the verdict
MAX_FAILED_NAMES = 8
TIERS = ["area", "dependents", "sanitize", "full"]
# Where the tests of a path are built, one binary for each kind of test (relative to the folder of the preset).
BINARIES = [("tests/unit/", "tests/lens_unit_tests"), ("tests/api/", "tests/lens_api_tests"), ("tests/integration/", "tests/lens_integration_tests"), ("tests/e2e/", "tests/e2e/lens_e2e_tests"),
            ("zoom/tests/", "zoom/zoom_unit_tests"), ("games/collector/tests/", "games/collector/collector_unit_tests"), ("games/bench/tests/", "games/bench/bench_unit_tests")]
SOURCE_FOLDERS = ["internal", "include", "zoom/server", "games", "resources", "tools"]
INCLUDE_ROOTS = ["internal", "include", "."]
INCLUDE_LINE = re.compile(r'^\s*#\s*include\s+["<]([^">]+)[">]')
DOCTEST_SUMMARY = re.compile(r"test cases:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed")
DOCTEST_FAILED = re.compile(r"^TEST (?:CASE|SUITE):\s+(.+)$")


class AreaMap:
    def __init__(self, data: dict):
        self.areas = {a["name"]: a for a in data["areas"]}
        self.full = data["full"]
        self.ignore = data["ignore"]

    @staticmethod
    def _under(path: str, prefix: str) -> bool:
        return path.startswith(prefix) if prefix.endswith("/") or "." in Path(prefix).name else path == prefix or path.startswith(prefix + "/")

    def classify(self, path: str) -> tuple[str, list[str]]:
        """('area', names) | ('full', []) | ('ignore', []) | ('unknown', []). A file may belong to an area as a source or as a test."""
        names = [n for n, a in self.areas.items() if any(self._under(path, p) for p in a["sources"] + a["tests"])]
        if names:
            return "area", names
        if any(self._under(path, p) for p in self.full):
            return "full", []
        if any(self._under(path, p) for p in self.ignore):
            return "ignore", []
        return "unknown", []

    def tests_of(self, names: list[str]) -> list[str]:
        return sorted({p for n in names for p in self.areas[n]["tests"]})


def changed_files() -> list[str]:
    tracked = subprocess.run(["git", "diff", "--name-only", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.split()
    untracked = subprocess.run(["git", "ls-files", "--others", "--exclude-standard"], cwd=ROOT, capture_output=True, text=True).stdout.split()
    return sorted(set(tracked + untracked))


def areas_included(amap: AreaMap, root: Path = ROOT) -> dict[str, set[str]]:
    """For each area, the areas whose files it includes (found from the #include lines of its sources and tests)."""
    result: dict[str, set[str]] = {name: set() for name in amap.areas}
    for folder in SOURCE_FOLDERS + ["tests", "zoom/tests"]:
        for file in (root / folder).rglob("*"):
            if file.suffix not in (".cpp", ".hpp", ".mm", ".h") or not file.is_file():
                continue
            relative = file.relative_to(root).as_posix()
            kind, owners = amap.classify(relative)
            if kind != "area":
                continue
            for line in file.read_text(errors="replace").splitlines():
                match = INCLUDE_LINE.match(line)
                if not match:
                    continue
                for base in INCLUDE_ROOTS:
                    target = (root / base / match.group(1))
                    if target.is_file():
                        _, targets = amap.classify(target.relative_to(root).as_posix())
                        for owner in owners:
                            result[owner].update(t for t in targets if t != owner)
                        break
    return result


def with_dependents(names: set[str], included: dict[str, set[str]]) -> set[str]:
    """The areas and the areas that include them directly. Only one step: the areas that include those have the dependents' tests between them and the change."""
    return set(names) | {area for area, uses in included.items() if uses & names}


def doctest_arguments(prefixes: list[str]) -> list[tuple[str, str]]:
    """(binary, -sf filter) for each kind of test among the prefixes."""
    by_binary: dict[str, list[str]] = {}
    for prefix in prefixes:
        for start, binary in BINARIES:
            if prefix.startswith(start):
                by_binary.setdefault(binary, []).append(f"*{prefix}*")
                break
    return [(binary, "-sf=" + ",".join(sorted(patterns))) for binary, patterns in sorted(by_binary.items())]


def read_doctest(output: str) -> tuple[int, int, list[str]]:
    """(test cases run, failed, names of the failing ones) from doctest's console report."""
    summary = DOCTEST_SUMMARY.search(output)
    names: list[str] = []
    current = None
    for line in output.splitlines():  # a test case is failing when an ERROR line comes under it (a case that only prints a message is not)
        match = DOCTEST_FAILED.match(line)
        if match:
            current = match.group(1).strip()
        elif current is not None and ("ERROR:" in line):
            if current not in names:
                names.append(current)
    return (int(summary.group(1)), int(summary.group(3)), names) if summary else (0, 0, names)


def build_folder(preset: str) -> Path:
    return ROOT / ("build" if preset == "debug" else f"build-{preset}")


def run_tests(prefixes: list[str], preset: str, logs: Path) -> tuple[int, int, list[str], list[str]]:
    """Builds the preset and runs the tests: (cases, failed, names, notes)."""
    code, output = verify.run(["cmake", "--build", "--preset", preset], logs / f"check-{preset}-build.log")
    if code != 0:
        return 0, 1, [], ["build FAILED: " + line for line in (verify.diagnostics(output)[:verify.MAX_DIAGNOSTICS] or ["see " + str(logs / f"check-{preset}-build.log")])]
    cases = failed = 0
    names: list[str] = []
    notes: list[str] = []
    for binary, flt in doctest_arguments(prefixes):
        path = build_folder(preset) / binary
        if not path.exists():
            notes.append(f"{binary} is not built in {preset}")
            continue
        _, text = verify.run([str(path), flt], logs / f"check-{preset}-{Path(binary).name}.log")
        ran, bad, bad_names = read_doctest(text)
        cases += ran
        failed += bad
        names += bad_names
    return cases, failed, names, notes


def plan(files: list[str], amap: AreaMap, tier: str, included: dict[str, set[str]]) -> dict:
    """What a change needs: the areas, the tests, and whether it falls back to the full tier (and why)."""
    areas: set[str] = set()
    reasons: list[str] = []
    for file in files:
        kind, owners = amap.classify(file)
        if kind == "area":
            areas.update(owners)
        elif kind == "full":
            reasons.append(f"{file} changes the build")
        elif kind == "unknown":
            reasons.append(f"{file} is in no area")
    chosen = with_dependents(areas, included) if tier != "area" else areas
    return {"areas": sorted(areas), "run": sorted(chosen), "tests": amap.tests_of(sorted(chosen)), "full": reasons}


def verdict(tier: str, files: list[str], p: dict, result: Optional[tuple], notes: list[str]) -> list[str]:
    lines = [f"check {tier}: {len(files)} changed file(s), areas: {', '.join(p['areas']) or 'none'}"]
    if tier in ("dependents", "sanitize") and len(p["run"]) > len(p["areas"]):
        extra = sorted(set(p["run"]) - set(p["areas"]))
        lines.append(f"  dependents: {', '.join(extra[:10])}{' ...' if len(extra) > 10 else ''}")
    lines.extend(f"  {n}" for n in notes)
    if result is not None:
        cases, failed, names, more = result
        lines.extend(f"  {n}" for n in more)
        lines.append(f"  tests: {cases} run, {failed} failed" + ("" if cases else " (no test is mapped to these files)"))
        lines.extend(f"    failed: {n}" for n in names[:MAX_FAILED_NAMES])
        if len(names) > MAX_FAILED_NAMES:
            lines.append(f"    ... and {len(names) - MAX_FAILED_NAMES} more")
    return lines[:MAX_LINES]


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("tier", nargs="?", choices=TIERS, default="dependents")
    parser.add_argument("--files", nargs="+", help="the changed files, instead of git's")
    parser.add_argument("--preset", help="the preset to run in (default: debug, sanitize for the sanitize tier)")
    parser.add_argument("--logs", default="build-logs")
    options = parser.parse_args(arguments)
    amap = AreaMap(json.loads((ROOT / "tools/areas.json").read_text()))
    files = options.files if options.files is not None else changed_files()
    logs = Path(options.logs)
    logs.mkdir(parents=True, exist_ok=True)
    p = plan(files, amap, options.tier, areas_included(amap))
    if options.tier == "full" or p["full"]:
        if p["full"] and options.tier != "full":
            print("check: " + "; ".join(p["full"][:3]) + " -> the full tier")
        return verify.main(["--logs", str(logs)])
    preset = options.preset or ("sanitize" if options.tier == "sanitize" else "debug")
    result = run_tests(p["tests"], preset, logs) if p["tests"] else (0, 0, [], [])
    print("\n".join(verdict(options.tier, files, p, result, [])))
    return 1 if result[1] else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
