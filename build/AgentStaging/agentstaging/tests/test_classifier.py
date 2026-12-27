from datetime import datetime, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import classifier  # noqa: E402
from agentstaging.models import TestFailure, ValidationRun  # noqa: E402


def run(**kw):
    base = dict(runId="r1", sha="abc", lkgSha="lkg", result="fail")
    base.update(kw)
    return ValidationRun(**base)


class ClassifyRunTests(unittest.TestCase):
    def test_infra_reason_wins(self):
        r = run(infraReason="pool unavailable", buildErrors=[{"arch": "x64fre", "file": "a.cpp", "message": "C2065"}])
        self.assertEqual(classifier.classify_run(r), "infra")
        self.assertEqual(classifier.classify_run(run(infraReason="changeTests job 'RunDev 2' ended 'Failed'")), "infra")

    def test_real_test_failure_beats_an_infra_problem_in_another_shard(self):
        # Observed: shard 3 reported the failing test, shard 2 failed on a transient REST error after all its tests
        # passed. The concrete failure is product evidence.
        r = run(infraReason="changeTests job 'RunDev_x64fre 2' ended 'Failed' without test failures",
                failures=[{"test": "InfoBadgeTests.InfoBadgeDisplayKindTest", "arch": "x64fre",
                           "message": "Verify: Fail: Staging pilot drill"}])
        self.assertEqual(classifier.classify_run(r), "test")
        canceled = run(infraReason="changeTests job 'RunDev 2' ended 'Failed'",
                       failures=[{"test": "T", "arch": "x64fre", "message": "The operation was canceled."}])
        self.assertEqual(classifier.classify_run(canceled), "infra")

    def test_infra_like_row_does_not_hide_a_real_failure(self):
        rows = [{"test": "T1", "arch": "x64fre", "message": "The operation was canceled."},
                {"test": "T2", "arch": "x64fre", "message": "Verify: AreEqual failed: expected 3, got 2"}]
        self.assertEqual(classifier.classify_run(run(failures=rows)), "test")
        self.assertEqual(classifier.classify_run(run(infraReason="shard 4 timed out", failures=rows)), "test")

    def test_build_error_with_infra_signature_is_infra(self):
        r = run(buildErrors=[{"arch": "x64fre", "file": "", "message": "NuGet restore failed: 503 Service Unavailable"}])
        self.assertEqual(classifier.classify_run(r), "infra")

    def test_test_failure_matching_infra_signature(self):
        r = run(failures=[{"test": "T", "arch": "x64fre", "message": "The operation was canceled."}])
        self.assertEqual(classifier.classify_run(r), "infra")

    def test_build_error_is_build(self):
        r = run(buildErrors=[{"arch": "arm64fre", "file": "x.cpp", "message": "error C2065: undeclared"}])
        self.assertEqual(classifier.classify_run(r), "build")

    def test_unclear_is_product_test(self):
        self.assertEqual(classifier.classify_run(run()), "test")
        r = run(failures=[{"test": "T", "arch": "x64fre", "message": "Assert failed"}])
        self.assertEqual(classifier.classify_run(r, []), "test")

    def test_custom_signatures_replace_defaults(self):
        r = run(failures=[{"test": "T", "arch": "x64fre", "message": "custom outage"}])
        self.assertEqual(classifier.classify_run(r, [r"custom outage"]), "infra")
        self.assertEqual(classifier.classify_run(r, []), "test")


class NormalizeSignatureTests(unittest.TestCase):
    def test_strips_noise(self):
        a = classifier.normalize_signature(
            r"AV at 0x7ffd1234 in C:\agent\_work\1\s\dxaml\foo.cpp line 42 {0f8fad5b-d9cb-469f-a165-70867728950e}")
        b = classifier.normalize_signature(
            r"AV at 0x0000abcd in D:\a\2\s\dxaml\bar.cpp line 7 {11111111-2222-3333-4444-555555555555}")
        self.assertEqual(a, b)
        self.assertNotIn("0x", a)

    def test_empty(self):
        self.assertEqual(classifier.normalize_signature(None), "")


class ClassifyFailuresTests(unittest.TestCase):
    def test_categories(self):
        current = [
            TestFailure(test="Flaky", arch="x64fre", attempts=3, passes=1, message="x"),
            TestFailure(test="Base", arch="x64fre", attempts=3, message="Assert at 0x1234 line 5"),
            TestFailure(test="Missing", arch="x64fre", attempts=3, message="boom"),
            TestFailure(test="NewSig", arch="x64fre", attempts=3, message="Assert A"),
            TestFailure(test="PassesOnLkg", arch="x64fre", attempts=3, message="Assert B"),
        ]
        lkg = [
            TestFailure(test="Base", arch="x64fre", attempts=3, message="Assert at 0x9999 line 77"),
            TestFailure(test="NewSig", arch="x64fre", attempts=3, message="Different assert"),
            {"test": "PassesOnLkg", "arch": "x64fre", "attempts": 1, "passes": 1},
        ]
        self.assertEqual(classifier.classify_failures(current, lkg), {
            "Flaky": "flaky", "Base": "baseline", "Missing": "inconclusive",
            "NewSig": "regression", "PassesOnLkg": "regression"})

    def test_worst_arch_wins(self):
        current = [TestFailure(test="T", arch="x64fre", message="m"),
                   TestFailure(test="T", arch="arm64fre", message="m")]
        lkg = [TestFailure(test="T", arch="x64fre", message="m"),
               TestFailure(test="T", arch="arm64fre", attempts=1, passes=1)]
        self.assertEqual(classifier.classify_failures(current, lkg), {"T": "regression"})


if __name__ == "__main__":
    unittest.main()
