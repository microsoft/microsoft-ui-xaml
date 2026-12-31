from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import baseline, lkg  # noqa: E402
from agentstaging.models import ValidationRun  # noqa: E402

GREEN = {"build": "pass", "bvt": "pass", "changeTests": "pass"}
IMG = {"test": "T::img", "arch": "x64fre", "signature": "master"}
NEW = {"test": "T::new", "arch": "x64fre", "signature": "assert"}


def failed(failures, legs=None):
    return ValidationRun(runId="r1", sha="s1", lkgSha="lkg", result="fail", failures=[dict(f) for f in failures],
                         legs=legs or {"x64fre": dict(GREEN), "arm64fre": dict(GREEN)})


class SplitTests(unittest.TestCase):
    def test_only_the_same_test_arch_and_signature_is_known(self):
        known = [IMG]
        other_signature = dict(IMG, signature="crash")
        other_arch = dict(IMG, arch="arm64fre")
        blocking, hits = baseline.split([IMG, other_signature, other_arch, NEW], known)
        self.assertEqual(hits, [IMG])
        self.assertEqual(blocking, [other_signature, other_arch, NEW])


class ApplyTests(unittest.TestCase):
    def test_known_change_test_failures_alone_pass_the_run_and_it_still_qualifies_as_lkg(self):
        run = baseline.apply(failed([IMG]), [IMG])
        self.assertEqual((run.result, run.failures, run.knownFailures, run.baselinePending), ("pass", [], [IMG], False))
        self.assertTrue(lkg.qualifies(run)[0])

    def test_unknown_change_test_failures_wait_for_the_lkg_baseline(self):
        run = baseline.apply(failed([IMG, NEW]), [IMG])
        self.assertEqual((run.result, run.failures, run.knownFailures, run.baselinePending),
                         ("fail", [NEW], [IMG], True))

    def test_build_and_bvt_failures_always_block(self):
        for legs in ({"x64fre": dict(GREEN, bvt="fail"), "arm64fre": dict(GREEN)},
                     {"x64fre": dict(GREEN, build="fail"), "arm64fre": dict(GREEN)}):
            run = baseline.apply(failed([IMG], legs), [IMG])
            self.assertEqual((run.result, run.failures, run.knownFailures, run.baselinePending),
                             ("fail", [IMG], [], False))


    def test_known_failures_from_an_unfinished_job_do_not_pass_the_run(self):
        run = failed([IMG])
        run.incompleteJobs = ["changeTests job 'RunDev_x64fre 2' ended 'Canceled'"]
        run = baseline.apply(run, [IMG])
        self.assertEqual(run.result, "fail")
        self.assertIn("did not finish", run.infraReason)
        self.assertFalse(lkg.qualifies(run)[0])

    def test_a_failure_without_a_signature_is_never_known(self):
        blank = dict(IMG, signature="")
        self.assertEqual(baseline.split([blank], [blank]), ([blank], []))


class InheritTests(unittest.TestCase):
    def test_a_new_lkg_keeps_known_failures_until_they_run_and_pass(self):
        gone = {"test": "T::fixed", "arch": "x64fre", "signature": "x"}
        untouched = {"test": "T::other", "arch": "x64fre", "signature": "y"}
        out = baseline.inherit([IMG, gone, untouched], [IMG], ["T::img", "T::fixed"])
        self.assertEqual(out, [IMG, untouched])

    def test_merge_adds_only_new_entries(self):
        self.assertEqual(baseline.merge([IMG], [dict(IMG, evidence="again"), NEW]), [IMG, NEW])


if __name__ == "__main__":
    unittest.main()
