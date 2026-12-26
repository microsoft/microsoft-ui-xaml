from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.models import StagingCommit  # noqa: E402
from agentstaging.revert import dependents, plan_revert, plan_rollback  # noqa: E402


def c(i, files=(), deps=(), kind="agent"):
    return StagingCommit(sha=f"s{i}", pr=i, files=list(files), dependsOn=list(deps), kind=kind)


WINDOW = [
    c(1, ["a.cpp"]),
    c(2, ["a.cpp"]),                # file overlap with culprit 1
    c(3, ["b.cpp"], deps=[2]),      # depends on a dependent
    c(4, ["c.cpp"]),                # unrelated
    c(5, ["b.cpp"]),                # file overlap with dependent 3
    c(6, ["a.cpp"], kind="sync"),   # sync merges are never dependents
]


class DependentsTests(unittest.TestCase):
    def test_transitive_by_files_and_depends_on_newest_first(self):
        self.assertEqual(dependents(WINDOW, {1}), [5, 3, 2])

    def test_earlier_commits_are_not_dependents(self):
        self.assertEqual(dependents(WINDOW, {2}), [5, 3])

    def test_unrelated_culprit_has_no_dependents(self):
        self.assertEqual(dependents(WINDOW, {4}), [])

    def test_declared_dependency_without_file_overlap(self):
        w = [c(1, ["x"]), c(2, ["y"], deps=[1])]
        self.assertEqual(dependents(w, {1}), [2])


class PlanRevertTests(unittest.TestCase):
    def test_plan(self):
        plan = plan_revert(WINDOW, {1})
        self.assertEqual(plan["revert"], [5, 3, 2, 1])
        self.assertEqual(plan["shas"], ["s5", "s3", "s2", "s1"])
        self.assertTrue(plan["requiresBuildValidation"])
        self.assertEqual(plan["title"], "Revert #5, #3, #2, #1 (staging-break)")
        self.assertIn("#1", plan["reason"])

    def test_unknown_culprit_rejected(self):
        with self.assertRaises(ValueError):
            plan_revert(WINDOW, {42})

    def test_sync_merge_culprit_rejected(self):
        w = [c(1, ["a.cpp"]), StagingCommit(sha="m", pr=0, kind="sync")]
        with self.assertRaises(ValueError):
            plan_revert(w, {0})


class PlanRollbackTests(unittest.TestCase):
    def test_reverts_tail_after_lkg_newest_first(self):
        plan = plan_rollback(WINDOW, "s3")
        self.assertEqual(plan["revert"], [5, 4])
        self.assertEqual(plan["shas"], ["s6", "s5", "s4"])
        self.assertEqual(plan["mergeReverts"], [{"sha": "s6", "pr": 6, "mainline": 1}])
        self.assertTrue(plan["requiresBuildValidation"])

    def test_lkg_outside_window_reverts_whole_window(self):
        self.assertEqual(plan_rollback(WINDOW, "lkg")["revert"], [5, 4, 3, 2, 1])


if __name__ == "__main__":
    unittest.main()
