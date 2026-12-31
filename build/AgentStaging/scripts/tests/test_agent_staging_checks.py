import copy
import json
from pathlib import Path
import sys
import tempfile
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

    def test_infrastructure_only_rule_is_required_and_covers_protected_pipelines(self):
        p = copy.deepcopy(POLICY)
        del p["infrastructureOnly"]
        self.assertTrue(any("infrastructureOnly.infraGlobs" in e for e in checks.validate_review_policy(p)))
        p = copy.deepcopy(POLICY)
        p["infrastructureOnly"]["infraGlobs"].remove("Helix/**")
        self.assertTrue(any("'Helix/**'" in e for e in checks.validate_review_policy(p)))
        p = copy.deepcopy(POLICY)
        p["infrastructureOnly"]["approvedGlobs"].append("dxaml/**")
        self.assertTrue(any("'dxaml/**' is not covered" in e for e in checks.validate_review_policy(p)))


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

    def test_ado_task_flag_accepts_teams_only_and_rejects_non_boolean(self):
        for value in (True, False):
            o = copy.deepcopy(OWNERS)
            o["failurePolicy"]["createAdoTaskOnFailure"] = value
            self.assertEqual(checks.validate_pipeline_owners(o), [])
        o["failurePolicy"]["createAdoTaskOnFailure"] = "no"
        self.assertTrue(any("createAdoTaskOnFailure" in e for e in checks.validate_pipeline_owners(o)))

    def test_promotion_required_checks_must_be_distinct_non_empty_names(self):
        self.assertIn("license/cla", OWNERS["promotionRequiredChecks"])
        for bad in (None, [], ["license/cla", ""], ["a", "a"], "license/cla"):
            o = copy.deepcopy(OWNERS)
            o["promotionRequiredChecks"] = bad
            self.assertTrue(any("promotionRequiredChecks" in e for e in checks.validate_pipeline_owners(o)), bad)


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

    def test_quarantine_must_name_a_manifest_test_with_reason(self):
        m = copy.deepcopy(MANIFEST)
        m["quarantine"] = [{"name": m["tests"][0]["name"], "reason": "flaky", "since": "2026-12-11"}]
        self.assertEqual(checks.validate_bvt_manifest(m), [])
        m["quarantine"].append({"name": "Not.A.Test", "reason": "x", "since": "2026-12-11"})
        self.assertTrue(any("quarantine[1]" in e for e in checks.validate_bvt_manifest(m)))
        m["quarantine"] = [{"name": m["tests"][0]["name"]}]
        self.assertTrue(any("reason" in e for e in checks.validate_bvt_manifest(m)))

    def test_rejects_bad_priority(self):
        m = copy.deepcopy(MANIFEST)
        m["tests"][0]["priority"] = "P9"
        self.assertTrue(any("priority" in e for e in checks.validate_bvt_manifest(m)))

    def test_accepts_null_source(self):
        m = copy.deepcopy(MANIFEST)
        m["tests"][0]["source"] = None
        self.assertEqual(checks.validate_bvt_manifest(m), [])

    def test_rejects_non_repo_relative_source(self):
        for bad in ("", "C:/repo/a.h", "dxaml\\test\\a.h", "../a.h", 5):
            m = copy.deepcopy(MANIFEST)
            m["tests"][0]["source"] = bad
            self.assertTrue(any("source" in e for e in checks.validate_bvt_manifest(m)), bad)


NATIVE_HEADER = """
        BEGIN_TEST_METHOD(Tagged)
            TEST_METHOD_PROPERTY(L"Description", L"d")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(Untagged)
        END_TEST_METHOD()
"""

MANAGED_TESTS = """
        [TestMethod]
        [TestProperty("BVT", "True")]
        [Description("d")]
        public void Tagged()
        {
        }

        [TestMethod]
        public void Untagged()
        {
        }
"""


class BvtSourceCrossCheckTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.write("dxaml/test/native/FooTests.h", NATIVE_HEADER)
        self.write("controls/dev/Foo/APITests/FooTests.cs", MANAGED_TESTS)

    def tearDown(self):
        self._tmp.cleanup()

    def write(self, rel, text):
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def manifest(self, *tests):
        return {"tests": [{"name": name, "source": source} for name, source in tests]}

    def valid_manifest(self):
        return self.manifest(
            ("WPF.Microsoft::UI::Xaml::Tests::FooTests::Tagged", "dxaml/test/native/FooTests.h"),
            ("Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.FooTests.Tagged", "controls/dev/Foo/APITests/FooTests.cs"),
        )

    def test_matching_manifest_and_sources_pass(self):
        self.assertEqual(checks.check_bvt_sources(self.valid_manifest(), self.root), [])

    def test_missing_source_file_is_reported(self):
        m = self.valid_manifest()
        m["tests"][0]["source"] = "dxaml/test/native/Missing.h"
        errors = checks.check_bvt_sources(m, self.root)
        self.assertTrue(any("does not exist" in e for e in errors))

    def test_untagged_manifest_method_is_reported(self):
        m = self.valid_manifest()
        m["tests"].append({"name": "WPF.Microsoft::UI::Xaml::Tests::FooTests::Untagged",
                           "source": "dxaml/test/native/FooTests.h"})
        errors = checks.check_bvt_sources(m, self.root)
        self.assertEqual(len(errors), 1)
        self.assertIn("no BVT=True property on method Untagged", errors[0])

    def test_tagged_method_missing_from_manifest_is_reported(self):
        m = self.valid_manifest()
        del m["tests"][1]
        errors = checks.check_bvt_sources(m, self.root)
        self.assertEqual(len(errors), 1)
        self.assertIn("controls/dev/Foo/APITests/FooTests.cs: method Tagged has BVT=True but is not in", errors[0])

    def test_null_source_is_skipped_but_its_tag_is_unlisted(self):
        m = self.valid_manifest()
        m["tests"][0]["source"] = None
        errors = checks.check_bvt_sources(m, self.root)
        self.assertEqual(errors, [
            f"dxaml/test/native/FooTests.h: method Tagged has BVT=True but is not in {checks.MANIFEST_PATH}"])

    def test_same_method_name_in_two_classes_of_one_file_needs_two_tags(self):
        self.write("controls/test/ScenarioTests.cs", MANAGED_TESTS + MANAGED_TESTS.replace('        [TestProperty("BVT", "True")]\n', ""))
        m = self.valid_manifest()
        m["tests"] += [{"name": "A.ClassOne.Tagged", "source": "controls/test/ScenarioTests.cs"},
                       {"name": "A.ClassTwo.Tagged", "source": "controls/test/ScenarioTests.cs"}]
        errors = checks.check_bvt_sources(m, self.root)
        self.assertEqual(len(errors), 1)
        self.assertIn("no BVT=True property on method Tagged", errors[0])

    def test_property_outside_a_test_method_is_reported(self):
        self.write("test/Stray.h", 'TEST_METHOD_PROPERTY(L"BVT", L"True")\n')
        errors = checks.check_bvt_sources(self.valid_manifest(), self.root)
        self.assertEqual(errors, ["test/Stray.h: BVT=True property is not attached to a test method"])

    def test_files_outside_scan_roots_and_extensions_are_ignored(self):
        self.write("build/Other.h", NATIVE_HEADER)
        self.write("dxaml/test/native/notes.txt", NATIVE_HEADER)
        self.assertEqual(checks.check_bvt_sources(self.valid_manifest(), self.root), [])

    def test_checked_in_manifest_matches_repo_sources(self):
        self.assertEqual(checks.check_bvt_sources(MANIFEST, REPO), [])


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


class PublicDocsTests(unittest.TestCase):
    def kinds(self, text):
        return [kind for _, kind, _ in checks.scan_doc_text(text)]

    def test_clean_text_passes(self):
        self.assertEqual(self.kinds("Run `WinUI-GitHub-PR` on #13175; see docs/agent-staging/runbooks.md."), [])

    def test_flags_credentials_emails_guids_urls_and_ids(self):
        text = "\n".join([
            "token ghp_" + "a" * 36,
            "mail someone@contoso.com",
            "connection 12345678-90ab-cdef-1234-567890abcdef",
            "connection abcdef12-… shortened",
            "https://contoso.visualstudio.com/project/_apis/x",
            "group 1234 and ruleset 9876543 and `SomePipeline` (123456)",
        ])
        kinds = self.kinds(text)
        for kind in ("credential", "email address", "internal URL", "internal numeric id"):
            self.assertIn(kind, kinds)
        self.assertEqual(sum(k.startswith("GUID") for k in kinds), 2)

    def test_allowed_example_and_noreply_emails(self):
        self.assertEqual(self.kinds("t@example.com and 1+bot@users.noreply.github.com"), [])

    def test_checked_in_docs_are_clean(self):
        self.assertEqual(checks.check_public_docs(REPO), [])


class CredentialUsageTests(unittest.TestCase):
    STAGING = REPO / "build/AgentStaging"

    def pipeline_files(self):
        for path in self.STAGING.rglob("*"):
            if path.suffix in (".yml", ".ps1", ".py", ".cmd") and "tests" not in path.relative_to(self.STAGING).parts:
                yield path

    def test_no_bot_pat_is_read(self):
        users = [p.relative_to(REPO).as_posix() for p in self.pipeline_files()
                 if "STAGING_GITHUB_PAT" in p.read_text(encoding="utf-8", errors="ignore")]
        self.assertEqual(users, [])

    def test_cortex_connection_is_only_a_read_only_checkout_in_agent_review(self):
        users = [p.relative_to(REPO).as_posix() for p in self.pipeline_files()
                 if "AgentStaging-Cortex" in p.read_text(encoding="utf-8", errors="ignore")]
        self.assertEqual(users, ["build/AgentStaging/WinUI-Staging-AgentReview.yml"])
        # Text checks: the staging controller is standard-library only (no PyYAML in CI), and its minimal YAML reader
        # doesn't parse block scripts.
        import re

        text = (self.STAGING / "WinUI-Staging-AgentReview.yml").read_text(encoding="utf-8")
        repos = re.findall(r"- repository: (\S+)\s+type: github\s+name: (\S+)\s+endpoint: AgentStaging-Cortex\b", text)
        self.assertEqual(repos, [("cortex", "gim-home/winui-cortex")])
        self.assertEqual(text.count("endpoint: AgentStaging-Cortex"), 1)
        checkouts = re.findall(r"- checkout: cortex\b((?:\n {8,}\S.*)*)", text)
        self.assertEqual(len(checkouts), 1)
        self.assertRegex(checkouts[0], r"persistCredentials: false\b")
        self.assertNotIn("git push", text)


if __name__ == "__main__":
    unittest.main()
