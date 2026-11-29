#!/usr/bin/env python3
"""Tests of verify.py: reading a compiler's and ctest's output, and one failing preset not hiding the others."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).parent))
import verify  # noqa: E402

BROKEN_BUILD = """[1/9] Building CXX object a.o
/src/internal/Foo.cpp:12:5: error: use of undeclared identifier 'bar'
   12 |     bar();
      |     ^
/src/internal/Foo.cpp:12:5: error: use of undeclared identifier 'bar'
/src/internal/Baz.cpp:7:1: warning: unused
ninja: build stopped: subcommand failed.
"""

CTEST_BAD = """Test project /x
99% tests passed, 2 tests failed out of 300

The following tests FAILED:
\t  12 - unit:a thing (Failed)
\t  40 - api:other thing (Timeout)
Errors while running CTest
"""


class Parsing(unittest.TestCase):
    def test_a_broken_file_shows_its_error_once_and_in_few_lines(self):
        found = verify.diagnostics(BROKEN_BUILD)
        self.assertEqual(found, ["/src/internal/Foo.cpp:12:5: error: use of undeclared identifier 'bar'"])
        self.assertLess(len(found), 10)

    def test_a_clean_log_has_no_diagnostics(self):
        self.assertEqual(verify.diagnostics("[1/2] Building\n[2/2] Linking\n"), [])

    def test_ctest_failures_are_counted_and_named(self):
        self.assertEqual(verify.test_result(CTEST_BAD), (298, 300, ["unit:a thing", "api:other thing"]))

    def test_ctest_all_passed(self):
        self.assertEqual(verify.test_result("100% tests passed, 0 tests failed out of 12\n"), (12, 12, []))

    def test_ctest_prints_the_short_form_when_everything_passed(self):
        self.assertEqual(verify.test_result("100% tests passed out of 2219\n"), (2219, 2219, []))

    def test_silence_is_zero_tests(self):
        self.assertEqual(verify.test_result(""), (0, 0, []))


class Presets(unittest.TestCase):
    def run_main(self, outcomes):
        """outcomes: preset -> (build code, ctest code, ctest text). Returns the exit code and what was printed."""
        def fake_run(command, log_file):
            preset = command[command.index("--preset") + 1]
            build_code, test_code, test_text = outcomes[preset]
            if command[0] == "ctest":
                return test_code, test_text
            return (build_code, BROKEN_BUILD) if command[1] == "--build" else (0, "")
        printed = []
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(verify, "run", fake_run), mock.patch("builtins.print", lambda *a, **k: printed.append(" ".join(map(str, a)))):
            code = verify.main(["--presets", ",".join(outcomes), "--logs", folder])
        return code, "\n".join(printed)

    def test_one_failing_preset_does_not_hide_the_others_and_the_exit_code_says_so(self):
        good = (0, 0, "100% tests passed, 0 tests failed out of 5\n")
        code, text = self.run_main({"debug": good, "release": (1, 0, ""), "sanitize": good})
        self.assertEqual(code, 1)
        self.assertIn("debug", text)
        self.assertIn("release   build FAILED", text)
        self.assertIn("sanitize  build ok, tests 5/5 ok", text)
        self.assertIn("error: use of undeclared identifier", text)

    def test_a_failing_test_is_named(self):
        code, text = self.run_main({"debug": (0, 8, CTEST_BAD)})
        self.assertEqual(code, 1)
        self.assertIn("failed: unit:a thing", text)

    def test_unreadable_ctest_output_is_not_a_pass(self):
        code, text = self.run_main({"debug": (0, 0, "something else\n")})
        self.assertEqual(code, 1)
        self.assertIn("tests did not run", text)

    def test_everything_fine_is_exit_zero(self):
        code, text = self.run_main({"debug": (0, 0, "100% tests passed, 0 tests failed out of 5\n")})
        self.assertEqual(code, 0)
        self.assertIn("verdict: all fine", text)


if __name__ == "__main__":
    unittest.main()
