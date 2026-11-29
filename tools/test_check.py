#!/usr/bin/env python3
"""Tests of check.py: the area map covers every file, a change picks its area's tests and its dependents, an unknown path falls back to the full tier, and the verdict is short."""
import json
import re
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import check  # noqa: E402

ROOT = check.ROOT
AMAP = check.AreaMap(json.loads((ROOT / "tools/areas.json").read_text()))
TRACKED = subprocess.run(["git", "ls-files", "--cached", "--others", "--exclude-standard"], cwd=ROOT, capture_output=True, text=True).stdout.split()
BINARY_SUFFIXES = {".png", ".jpg", ".ktx2", ".glb", ".gltf", ".bin", ".ogg", ".wav", ".ttf", ".json", ".txt", ".md", ".scene", ".spv", ".lens", ".obj", ".mtl", ".gif", ".sh", ".ts", ".cmake", ".py", ".yml", ".yaml", ".toml", ".html", ".svg", ".mjs", ".cjs", ".ps1", ".in", ".cmd", ".license", ".csv"}


class Coverage(unittest.TestCase):
    def test_every_source_and_test_file_belongs_to_an_area_or_says_why_not(self):
        orphans = []
        for path in TRACKED:
            if Path(path).suffix not in {".cpp", ".hpp", ".mm", ".h", ".frag", ".vert", ".glsl"}:
                continue
            kind, _ = AMAP.classify(path)
            if kind not in ("area", "full", "ignore"):
                orphans.append(path)
        self.assertEqual(orphans, [], "add these to an area of tools/areas.json (or to full/ignore)")

    def test_a_test_file_belongs_to_the_area_of_its_source(self):
        self.assertIn("lighting", AMAP.classify("tests/unit/engine/lighting/LightTiles.test.cpp")[1])
        self.assertIn("lighting", AMAP.classify("internal/engine/lighting/LightTiles.cpp")[1])
        self.assertIn("zoom-analyze", AMAP.classify("zoom/server/analyze/Thumbnails.cpp")[1])


class Planning(unittest.TestCase):
    included = {"lighting": set(), "render": {"lighting"}, "passes": {"lighting"}, "audio": set()}

    def amap(self):
        return check.AreaMap({"areas": [{"name": n, "sources": [f"src/{n}/"], "tests": [f"tests/unit/{n}/"]} for n in self.included], "full": ["cmake/"], "ignore": ["docs/"]})

    def test_a_change_in_one_area_runs_that_areas_tests_and_not_the_rest(self):
        p = check.plan(["src/lighting/a.cpp"], self.amap(), "area", self.included)
        self.assertEqual(p["run"], ["lighting"])
        self.assertEqual(p["tests"], ["tests/unit/lighting/"])
        self.assertEqual(p["full"], [])

    def test_the_dependents_tier_adds_the_areas_that_include_it_directly(self):
        p = check.plan(["src/lighting/a.cpp"], self.amap(), "dependents", self.included)
        self.assertEqual(p["run"], ["lighting", "passes", "render"])
        self.assertNotIn("audio", p["run"])

    def test_an_unmapped_path_falls_back_to_the_full_tier_and_says_which(self):
        p = check.plan(["src/lighting/a.cpp", "mystery/x.cpp"], self.amap(), "area", self.included)
        self.assertEqual(p["full"], ["mystery/x.cpp is in no area"])

    def test_a_change_to_the_build_is_the_full_tier(self):
        self.assertEqual(check.plan(["cmake/Shaders.cmake"], self.amap(), "area", self.included)["full"], ["cmake/Shaders.cmake changes the build"])

    def test_documents_run_nothing_and_do_not_fall_back(self):
        p = check.plan(["docs/testing.md"], self.amap(), "dependents", self.included)
        self.assertEqual((p["tests"], p["full"]), ([], []))

    def test_the_real_map_finds_that_the_renderer_uses_the_lights(self):
        included = check.areas_included(AMAP)
        self.assertIn("lighting", included["render"])
        p = check.plan(["internal/engine/lighting/LightTiles.cpp"], AMAP, "dependents", included)
        self.assertIn("render", p["run"])
        self.assertLess(len(p["run"]), len(AMAP.areas) // 2)  # not the whole suite


class Running(unittest.TestCase):
    def test_tests_are_found_by_the_file_they_are_in_and_split_by_binary(self):
        arguments = check.doctest_arguments(["tests/unit/engine/lighting/", "tests/api/lighting/", "zoom/tests/unit/analyze/"])
        self.assertEqual(arguments, [("tests/lens_api_tests", "-sf=*tests/api/lighting/*"), ("tests/lens_unit_tests", "-sf=*tests/unit/engine/lighting/*"), ("zoom/zoom_unit_tests", "-sf=*zoom/tests/unit/analyze/*")])

    def test_doctest_output_is_read_and_a_case_that_only_prints_is_not_a_failure(self):
        text = "TEST CASE:  prints only\nMESSAGE: hi\nTEST CASE:  breaks\nERROR: CHECK( 1 == 2 ) is NOT correct!\n[doctest] test cases: 5 | 4 passed | 1 failed | 9 skipped\n"
        self.assertEqual(check.read_doctest(text), (5, 1, ["breaks"]))

    def test_the_verdict_is_at_most_20_lines_and_names_failures(self):
        names = [f"test {i}" for i in range(60)]
        lines = check.verdict("dependents", ["a"] * 3, {"areas": ["x"], "run": ["x"]}, (100, 60, names, []), [])
        self.assertLessEqual(len(lines), 20)
        self.assertIn("    failed: test 0", lines)
        self.assertTrue(any("and 52 more" in line for line in lines))

    def test_no_test_mapped_is_said_and_not_called_a_pass(self):
        lines = check.verdict("area", ["tools/x.py"], {"areas": ["tools"], "run": ["tools"]}, (0, 0, [], []), [])
        self.assertTrue(any("no test is mapped" in line for line in lines))


class Lints(unittest.TestCase):
    def test_tests_that_use_the_temp_folder_make_a_folder_of_their_own(self):
        offenders = []
        for path in TRACKED:
            if not path.endswith(".test.cpp") and not path.endswith(".hpp"):
                continue
            if not path.startswith(("tests/", "zoom/tests/", "games/")):
                continue
            text = (ROOT / path).read_text(errors="replace")
            if "temp_directory_path" in text and not re.search(r"getpid|unique|mkdtemp|SocketFolder|TempFolder|counter", text):
                offenders.append(path)
        known = {line.strip() for line in (ROOT / "tools/temp_folder_baseline.txt").read_text().splitlines() if line.strip() and not line.startswith("#")}
        self.assertEqual(sorted(set(offenders) - known), [], "a temporary folder must be unique to the process (uniqueName) so that two runs at once do not share it")
        self.assertEqual(sorted(known - set(offenders)), [], "these files are fixed: delete their lines from tools/temp_folder_baseline.txt")


if __name__ == "__main__":
    unittest.main()
