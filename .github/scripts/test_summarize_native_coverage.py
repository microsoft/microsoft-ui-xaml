import importlib.util
import json
from pathlib import Path
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location(
    "native_summary", Path(__file__).with_name("summarize-native-coverage.py"))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class CoverageSummaryTests(unittest.TestCase):
    def setUp(self):
        self.base, self.head = "a" * 40, "b" * 40
        self.results = {}
        for revision in ("base", "head"):
            self.results[revision] = dict(
                schema=1, status="available", revision=revision, base=self.base,
                head=self.head, sha=self.base if revision == "base" else self.head,
                run="123", pr="42", tests=7, executable=10,
                covered=5 if revision == "base" else 6,
                image="same image", coverageTool="same tool", flavor="amd64chk",
                scope="associative")

    def render(self):
        def read(path, **_):
            return json.dumps(self.results[path.parent.name.removeprefix("native-coverage-")])
        with patch.object(Path, "read_text", read), patch.object(Path, "stat") as stat:
            stat.return_value.st_size = 100
            return module.summarize(Path("."), self.base, self.head, "123", "42")

    def test_exact_counts_and_percentage_point_delta(self):
        report = self.render()
        self.assertIn("+10.00 percentage points", report)
        self.assertIn(self.base, report)
        self.assertIn(self.head, report)
        self.assertIn("6 / 10", report)

    def test_dedicated_failure_when_coverage_is_unavailable(self):
        self.results["head"]["status"] = "unavailable"
        with self.assertRaises(ValueError):
            self.render()

    def test_wrong_revision_run_or_pr_is_rejected(self):
        for key in ("sha", "run", "pr"):
            with self.subTest(key=key):
                old = self.results["head"][key]
                self.results["head"][key] = "wrong"
                with self.assertRaises(ValueError):
                    self.render()
                self.results["head"][key] = old

    def test_zero_and_invalid_counts_are_rejected(self):
        for key, value in (("tests", 0), ("covered", 0), ("executable", 0),
                           ("covered", 11), ("covered", True)):
            with self.subTest(key=key, value=value):
                old = self.results["head"][key]
                self.results["head"][key] = value
                with self.assertRaises(ValueError):
                    self.render()
                self.results["head"][key] = old

    def test_different_configuration_is_not_comparable(self):
        for key in ("image", "coverageTool", "flavor", "scope", "tests"):
            with self.subTest(key=key):
                old = self.results["head"][key]
                self.results["head"][key] = 8 if key == "tests" else "different"
                with self.assertRaises(ValueError):
                    self.render()
                self.results["head"][key] = old


if __name__ == "__main__":
    unittest.main()
