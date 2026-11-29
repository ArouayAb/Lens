#!/usr/bin/env python3
"""Tests of codemap.py: what it reads from a header, that the same tree gives the same text, and that a stale committed map is found."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).parent))
import codemap  # noqa: E402

HEADER = """#pragma once
// The thing that does the work.
// A second line of the same block.
class Worker {
public:
    struct Inner {};
};

struct Plain;                       // a forward declaration is not a type of this file
enum class Mode { A };
// Holds a value.
struct Holder : Base {
    int x;
};
class [[nodiscard]] Marked final {};
"""


class Reading(unittest.TestCase):
    def types(self, text):
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(codemap, "ROOT", Path(folder)):
            (Path(folder) / "h.hpp").write_text(text)
            return codemap.types_in("h.hpp")

    def test_top_level_types_are_found_with_the_first_line_of_the_comment_above(self):
        found = dict(self.types(HEADER))
        self.assertEqual(found["Worker"], "The thing that does the work.")
        self.assertEqual(found["Holder"], "Holds a value.")
        self.assertIn("Marked", found)

    def test_a_forward_declaration_and_an_enum_are_not_types_of_the_file(self):
        names = [name for name, _ in self.types(HEADER)]
        self.assertNotIn("Plain", names)
        self.assertNotIn("Mode", names)

    def test_a_long_comment_is_cut(self):
        found = dict(self.types("// " + "x" * 300 + "\nclass Long {};\n"))
        self.assertEqual(len(found["Long"]), codemap.MAX_COMMENT)

    def test_a_file_with_no_type_has_none(self):
        self.assertEqual(self.types("int f();\n"), [])


class Whole(unittest.TestCase):
    def test_the_same_tree_gives_the_same_text(self):
        self.assertEqual(codemap.render(), codemap.render())

    def test_every_area_of_the_map_of_areas_has_a_section_and_nothing_machine_specific_is_in_it(self):
        text = codemap.render()
        self.assertIn("### lighting", text)
        self.assertIn("### zoom-analyze", text)
        self.assertNotIn(str(codemap.ROOT), text)

    def test_a_stale_map_is_found_and_a_current_one_is_not(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "map.md"
            with mock.patch.object(codemap, "MAP_FILE", target), mock.patch.object(codemap, "render", lambda: "current\n"):
                target.write_text("old\n")
                self.assertEqual(codemap.main(["--check"]), 1)
                target.unlink()
                self.assertEqual(codemap.main(["--check"]), 1)  # no map at all is stale too
                target.write_text("current\n")
                self.assertEqual(codemap.main(["--check"]), 0)

    def test_the_committed_map_is_current(self):
        self.assertEqual(codemap.main(["--check"]), 0, "run `mise run map` and commit docs/map.md")


if __name__ == "__main__":
    unittest.main()
