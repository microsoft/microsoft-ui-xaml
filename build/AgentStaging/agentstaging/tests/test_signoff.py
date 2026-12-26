from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.signoff import area_expert_signoff  # noqa: E402

AREAS = {
    "areas": [
        {"id": "P1", "name": "Core", "tier": "Tier 1 - Platform", "reviewers": ["Alice", "bob"],
         "paths": ["dxaml/xcp/core/**"]},
        {"id": "C1", "name": "Controls", "tier": "Tier 2 - Controls", "reviewers": ["carol", "dave"],
         "paths": ["controls/dev/**/*.cpp"]},
        {"id": "P2", "name": "Render", "tier": "Tier 1 - Platform", "reviewers": ["erin"],
         "paths": ["dxaml/xcp/render/**"]},
    ]
}


class SignoffTests(unittest.TestCase):
    def test_not_promotion_is_not_applicable(self):
        v = area_expert_signoff(["dxaml/xcp/core/a.cpp"], AREAS, [], is_promotion=False)
        self.assertEqual(v.name, "area-expert-signoff")
        self.assertEqual(v.conclusion, "success")
        self.assertIn("not applicable", v.title.lower())

    def test_two_area_approvals_case_insensitive(self):
        v = area_expert_signoff(["dxaml/xcp/core/a.cpp", "controls/dev/X/y.cpp"], AREAS, ["ALICE", "Carol"])
        self.assertEqual(v.conclusion, "success")

    def test_duplicate_and_outside_approvals_do_not_count(self):
        v = area_expert_signoff(["dxaml/xcp/core/a.cpp"], AREAS, ["alice", "Alice", "zed"])
        self.assertNotEqual(v.conclusion, "success")

    def test_author_approval_does_not_count(self):
        v = area_expert_signoff(["dxaml/xcp/core/a.cpp"], AREAS, ["alice", "bob"], author="bob")
        self.assertNotEqual(v.conclusion, "success")

    def test_tier1_strict_requires_each_tier1_area(self):
        files = ["dxaml/xcp/core/a.cpp", "dxaml/xcp/render/r.cpp"]
        v = area_expert_signoff(files, AREAS, ["alice", "bob"])
        self.assertNotEqual(v.conclusion, "success")
        self.assertIn("P2", v.summary)
        self.assertEqual(area_expert_signoff(files, AREAS, ["alice", "bob"], tier1_strict=False).conclusion,
                         "success")
        self.assertEqual(area_expert_signoff(files, AREAS, ["alice", "erin"]).conclusion, "success")

    def test_no_matching_area_falls_back_to_any_two_approvals(self):
        self.assertEqual(area_expert_signoff(["docs/readme.md"], AREAS, ["x", "y"]).conclusion, "success")
        self.assertNotEqual(area_expert_signoff(["docs/readme.md"], AREAS, ["x"]).conclusion, "success")

    def test_glob_does_not_cross_segments_with_single_star(self):
        v = area_expert_signoff(["controls/dev/X/y.h"], AREAS, ["carol", "dave"])
        self.assertIn("No area", v.summary)


if __name__ == "__main__":
    unittest.main()
