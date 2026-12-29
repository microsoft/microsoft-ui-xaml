from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import lkg  # noqa: E402
from agentstaging.models import LkgRecord, ValidationRun, utc_iso  # noqa: E402

NOW = datetime(2026, 12, 11, 4, 5, tzinfo=timezone.utc)
GREEN = {"build": "pass", "bvt": "pass", "changeTests": "pass"}


def green_run(**kw):
    base = dict(runId="r1", sha="abc", lkgSha="old", result="pass",
                legs={"x64fre": dict(GREEN), "arm64fre": dict(GREEN)},
                window=[{"sha": "abc", "pr": 7}, {"sha": "def", "pr": 9}])
    base.update(kw)
    return ValidationRun(**base)


def rec(tag, hours_ago, **kw):
    return LkgRecord(sha=tag, tag=tag, runId=tag, createdAt=utc_iso(NOW - timedelta(hours=hours_ago)), **kw)


class QualifiesTests(unittest.TestCase):
    def test_green_qualifies(self):
        self.assertEqual(lkg.qualifies(green_run()), (True, []))
        legs = {"x64fre": dict(GREEN, changeTests="none"), "arm64fre": dict(GREEN, changeTests="skipped-no-selectors")}
        self.assertTrue(lkg.qualifies(green_run(legs=legs))[0])

    def test_negatives(self):
        cases = [
            green_run(result="fail"),
            green_run(legs={"x64fre": dict(GREEN)}),
            green_run(legs={"x64fre": dict(GREEN, build="fail"), "arm64fre": dict(GREEN)}),
            green_run(legs={"x64fre": dict(GREEN), "arm64fre": dict(GREEN, build="fail")}),
            green_run(legs={"x64fre": dict(GREEN, bvt="skipped"), "arm64fre": dict(GREEN)}),
            green_run(legs={"x64fre": dict(GREEN, changeTests="deferred"), "arm64fre": dict(GREEN)}),
        ]
        for case in cases:
            ok, reasons = lkg.qualifies(case)
            self.assertFalse(ok, case)
            self.assertTrue(reasons)
        _, reasons = lkg.qualifies(cases[1])
        self.assertIn("arm64fre: leg missing", reasons)

    def test_arm64_is_build_only(self):
        ok, reasons = lkg.qualifies(green_run(legs={"x64fre": dict(GREEN),
                                                    "arm64fre": {"build": "pass", "bvt": "skipped", "changeTests": "none"}}))
        self.assertTrue(ok, reasons)


class RecordTests(unittest.TestCase):
    def test_tag_name_is_utc(self):
        ist = timezone(timedelta(hours=5, minutes=30))
        self.assertEqual(lkg.tag_name(NOW.astimezone(ist)), "staging-lkg/20261211-0405")

    def test_make_record(self):
        record = lkg.make_record(green_run().to_dict(), NOW)
        self.assertEqual((record.sha, record.tag, record.prs), ("abc", "staging-lkg/20261211-0405", [7, 9]))
        self.assertEqual(set(record.artifacts), {"x64fre", "arm64fre"})

    def test_latest_promotable_and_invalidate(self):
        a, b, c = rec("a", 30), rec("b", 20), rec("c", 10, promotable=False)
        self.assertEqual(lkg.latest_promotable([a, c, b]).tag, "b")
        bad = lkg.invalidate(b, "regression found")
        self.assertTrue(bad.invalidated)
        self.assertFalse(b.invalidated)
        self.assertEqual(lkg.invalidate(bad, "other").invalidatedReason, "regression found")
        self.assertEqual(lkg.latest_promotable([a, bad, c]).tag, "a")
        self.assertIsNone(lkg.latest_promotable([]))

    def test_age_alerts(self):
        self.assertEqual(lkg.age_alerts(utc_iso(NOW - timedelta(hours=8)), NOW), [])
        self.assertEqual(lkg.age_alerts(NOW - timedelta(hours=9), NOW), ["page-pipeline-owner"])
        self.assertEqual(lkg.age_alerts(utc_iso(NOW - timedelta(hours=25)), NOW),
                         ["page-pipeline-owner", "pause-intake"])
        self.assertEqual(lkg.age_alerts("", NOW), [])

    def test_retention_keeps_latest_and_protected(self):
        old_latest = rec("latest", 24 * 30)
        records = [rec("old1", 24 * 40), rec("old2", 24 * 35, invalidated=True), rec("pinned", 24 * 20, promotable=False),
                   rec("fresh", 24 * 2, promotable=False), old_latest]
        released = lkg.retention(records, NOW, keep_days=14, protected={"pinned"})
        self.assertEqual(released, ["old1", "old2"])


if __name__ == "__main__":
    unittest.main()
