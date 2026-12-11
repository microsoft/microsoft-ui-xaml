import copy
import json
from pathlib import Path
import sys
import unittest

SCRIPTS = Path(__file__).resolve().parents[1]
REPO = SCRIPTS.parents[2]
sys.path.insert(0, str(SCRIPTS))

import agent_staging_checks as checks  # noqa: E402


def load(rel):
    return json.loads((REPO / rel).read_text(encoding="utf-8"))


POLICY = load(".github/agent-staging/agent-review-policy.json")
OWNERS = load(".github/agent-staging/pipeline-owners.json")
MANIFEST = load("test/bvt/bvt-manifest.json")


class ReviewPolicyTests(unittest.TestCase):
    def test_checked_in_policy_is_valid(self):
        self.assertEqual(checks.validate_review_policy(POLICY), [])

    def test_requires_two_independent_review_runs(self):
        p = copy.deepcopy(POLICY)
        p["review"]["runs"] = ["primary"]
        self.assertTrue(any("runs" in e for e in checks.validate_review_policy(p)))

    def test_rejects_wrong_staging_branch(self):
        p = copy.deepcopy(POLICY)
        p["stagingBranch"] = "main"
        self.assertTrue(any("stagingBranch" in e for e in checks.validate_review_policy(p)))

    def test_rejects_non_positive_size_limits(self):
        p = copy.deepcopy(POLICY)
        p["sizeLimits"]["maxFiles"] = 0
        self.assertTrue(any("maxFiles" in e for e in checks.validate_review_policy(p)))

    def test_rejects_invalid_security_regex(self):
        p = copy.deepcopy(POLICY)
        p["securitySensitive"]["textPatterns"] = ["("]
        self.assertTrue(any("textPatterns" in e for e in checks.validate_review_policy(p)))


class PipelineOwnersTests(unittest.TestCase):
    def test_checked_in_owners_is_valid(self):
        self.assertEqual(checks.validate_pipeline_owners(OWNERS), [])

    def test_rejects_missing_named_contact(self):
        o = copy.deepcopy(OWNERS)
        o["namedContact"] = ""
        self.assertTrue(any("namedContact" in e for e in checks.validate_pipeline_owners(o)))

    def test_rejects_bad_schedule_time(self):
        o = copy.deepcopy(OWNERS)
        o["schedules"]["promotionIst"] = "8am"
        self.assertTrue(any("promotionIst" in e for e in checks.validate_pipeline_owners(o)))

    def test_rejects_validation_interval_out_of_range(self):
        o = copy.deepcopy(OWNERS)
        o["schedules"]["validationIntervalHours"] = 5
        self.assertTrue(any("validationIntervalHours" in e for e in checks.validate_pipeline_owners(o)))


class BvtManifestTests(unittest.TestCase):
    def test_checked_in_manifest_is_valid(self):
        self.assertEqual(checks.validate_bvt_manifest(MANIFEST), [])

    def test_rejects_more_than_50_tests(self):
        m = copy.deepcopy(MANIFEST)
        m["tests"] = [dict(m["tests"][0], name=f"T.t{i}") for i in range(51)]
        self.assertTrue(any("50" in e for e in checks.validate_bvt_manifest(m)))

    def test_rejects_duplicate_test(self):
        m = copy.deepcopy(MANIFEST)
        m["tests"].append(copy.deepcopy(m["tests"][0]))
        self.assertTrue(any("duplicate" in e for e in checks.validate_bvt_manifest(m)))

    def test_rejects_x86_architecture(self):
        m = copy.deepcopy(MANIFEST)
        m["architectures"] = ["x64fre", "x86fre"]
        self.assertTrue(any("x86fre" in e for e in checks.validate_bvt_manifest(m)))

    def test_rejects_bad_priority(self):
        m = copy.deepcopy(MANIFEST)
        m["tests"][0]["priority"] = "P9"
        self.assertTrue(any("priority" in e for e in checks.validate_bvt_manifest(m)))


class UntouchedPipelinesGuardTests(unittest.TestCase):
    def guard(self, *changes):
        return checks.find_untouched_violations(list(changes), POLICY)

    def test_modifying_existing_template_is_a_violation(self):
        self.assertEqual(len(self.guard(("M", "build/AzurePipelinesTemplates/WinUI-RunTests-Stage.yml"))), 1)

    def test_modifying_helix_script_is_a_violation(self):
        self.assertEqual(len(self.guard(("M", "Helix/common/test/RunHelixWorkItem.ps1"))), 1)

    def test_modifying_existing_workflow_is_a_violation(self):
        self.assertEqual(len(self.guard(("M", ".github/workflows/area-owners.yml"))), 1)

    def test_deleting_existing_pipeline_file_is_a_violation(self):
        self.assertEqual(len(self.guard(("D", "build/WinUI-GitHub-PR.yml"))), 1)

    def test_adding_unapproved_new_pipeline_file_is_a_violation(self):
        self.assertEqual(len(self.guard(("A", "build/NewThing.yml"))), 1)

    def test_agent_staging_files_are_allowed(self):
        self.assertEqual(self.guard(
            ("A", "build/AgentStaging/Templates/Staging-Build-Stage.yml"),
            ("M", "build/AgentStaging/scripts/agent_staging_checks.py"),
            ("A", ".github/workflows/staging-infra-checks.yml"),
            ("A", ".github/agent-staging/pipeline-owners.json"),
            ("A", "docs/agent-staging/README.md"),
        ), [])

    def test_modifying_existing_staging_named_workflow_is_allowed(self):
        self.assertEqual(self.guard(("M", ".github/workflows/staging-infra-checks.yml")), [])

    def test_product_code_is_not_a_pipeline_violation(self):
        self.assertEqual(self.guard(("M", "dxaml/xcp/core/core/elements/framework.cpp")), [])

    def test_rename_out_of_protected_path_is_a_violation(self):
        self.assertEqual(len(self.guard(("R", "Helix/foo.ps1"))), 1)

    def test_root_yml_is_protected(self):
        self.assertEqual(len(self.guard(("M", "azure-pipelines.yml"))), 1)


class ParseNameStatusTests(unittest.TestCase):
    def test_parses_add_modify_and_rename(self):
        text = "A\tbuild/AgentStaging/x.yml\nM\tREADME.md\nR100\tHelix/a.ps1\tbuild/AgentStaging/a.ps1\n"
        self.assertEqual(checks.parse_name_status(text), [
            ("A", "build/AgentStaging/x.yml"),
            ("M", "README.md"),
            ("R", "Helix/a.ps1"),
            ("A", "build/AgentStaging/a.ps1"),
        ])


if __name__ == "__main__":
    unittest.main()
