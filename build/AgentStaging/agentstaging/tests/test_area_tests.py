from pathlib import Path
import re
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import config  # noqa: E402
from agentstaging.area_tests import (  # noqa: E402
    ado_area_path, areas_for_files, controls_for_files, selectors_for_files)

AREA_OWNERS = config.load_area_owners()
AREA_TESTS = config.load_area_tests()
REPO = config.REPO_ROOT


class AreasForFilesTests(unittest.TestCase):
    def test_union_of_matching_areas_in_file_order(self):
        files = ["controls/dev/NumberBox/NumberBox.cpp", ".github/area-owners.yml", "docs/x.md"]
        self.assertEqual(areas_for_files(files, AREA_OWNERS), ["C8", "M1", "M2", "M3"])

    def test_backslashes_and_root_only_globs(self):
        self.assertEqual(areas_for_files(["controls\\dev\\TabView\\TabView.cpp"], AREA_OWNERS), ["C4"])
        self.assertEqual(areas_for_files(["MUXControls.sln"], AREA_OWNERS), ["T3"])
        self.assertEqual(areas_for_files(["controls/dev/x.sln"], AREA_OWNERS), [])
        self.assertEqual(areas_for_files(["a/b/dirs.proj"], AREA_OWNERS), ["T3"])

    def test_unmapped_and_empty(self):
        self.assertEqual(areas_for_files(["nowhere/file.txt"], AREA_OWNERS), [])
        self.assertEqual(areas_for_files([], AREA_OWNERS), [])


class SelectorsForFilesTests(unittest.TestCase):
    def test_control_rule_and_area_tests_are_unioned_sorted(self):
        selectors = selectors_for_files(["controls/dev/SplitButton/SplitButton.cpp"], AREA_OWNERS, AREA_TESTS)
        self.assertEqual(selectors, sorted(set(selectors)))
        for s in ("*.SplitButtonTests.*", "*.SplitButtonInteractionTests.*", "*.SplitButtonCoverageTests.*"):
            self.assertIn(s, selectors)

    def test_excluded_control_folders_use_area_tests_only(self):
        selectors = selectors_for_files(["controls/dev/CommonStyles/Button_themeresources.xaml"],
                                        AREA_OWNERS, AREA_TESTS)
        self.assertNotIn("*.CommonStylesInteractionTests.*", selectors)
        self.assertIn("*.CommonStylesTests.*", selectors)

    def test_controls_outside_any_area_still_get_rule_selectors(self):
        self.assertEqual(controls_for_files(["controls/dev/Charts/x.cpp", "controls/dev/dll/x.cpp"], AREA_TESTS),
                         ["Charts"])
        self.assertIn("*.ChartsTests.*", selectors_for_files(["controls/dev/Charts/x.cpp"], AREA_OWNERS, AREA_TESTS))

    def test_platform_and_unmapped_files(self):
        self.assertIn("*::Tests::Framework::Parser::*",
                      selectors_for_files(["dxaml/xcp/core/Parser/x.cpp"], AREA_OWNERS, AREA_TESTS))
        self.assertEqual(selectors_for_files(["docs/readme.md", "nowhere.txt"], AREA_OWNERS, AREA_TESTS), [])

    def test_control_rule_selectors_name_real_test_classes(self):
        # Every control folder with a {control}Tests class must be reachable by the rule.
        rule = AREA_TESTS["controlRule"]
        excluded = {e.lower() for e in rule["exclude"]}
        for folder in (REPO / "controls" / "dev").iterdir():
            if not folder.is_dir() or folder.name.lower() in excluded:
                continue
            classes = _test_classes(folder)
            selectors = selectors_for_files([f"controls/dev/{folder.name}/x.cpp"], AREA_OWNERS, AREA_TESTS)
            if classes:
                self.assertTrue(any(_selected(s, c) for s in selectors for c in classes), folder.name)

    def test_configured_managed_selectors_match_a_test_class(self):
        classes = set()
        for folder in (REPO / "controls" / "dev").iterdir():
            if folder.is_dir():
                classes |= _test_classes(folder)
        for area_id, area in AREA_TESTS["areas"].items():
            for s in area["tests"]:
                if "::" not in s:
                    self.assertTrue(any(_selected(s, c) for c in classes), f"{area_id}: {s}")


class AdoAreaPathTests(unittest.TestCase):
    def test_first_area_else_default(self):
        tests = {"defaultAdoAreaPath": "Default", "areas": {"A": {"adoAreaPath": "A\\Path"}, "B": {}}}
        self.assertEqual(ado_area_path(["B", "A"], tests), "A\\Path")
        self.assertEqual(ado_area_path(["Z"], tests), "Default")
        from unittest import mock

        with mock.patch.dict("os.environ", {"ADO_AREA_PATH": "Env\\Path"}):
            self.assertEqual(ado_area_path([], {"defaultAdoAreaPath": ""}), "Env\\Path")


def _test_classes(folder) -> set:
    found = set()
    for path in folder.rglob("*.cs"):
        if not any("Test" in part for part in path.relative_to(folder).parts[:-1]):
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        for m in re.finditer(r"\[TestClass\][^\n]*\n(?:\s*\[[^\n]*\n)*\s*(?:public\s+)?(?:sealed\s+)?"
                             r"(?:partial\s+)?class\s+(\w+)", text):
            found.add(m.group(1))
    return found


def _selected(selector, class_name) -> bool:
    regex = "^" + ".*".join(re.escape(p) for p in selector.split("*")) + "$"
    return re.match(regex, f"Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.{class_name}.Method") is not None


if __name__ == "__main__":
    unittest.main()
