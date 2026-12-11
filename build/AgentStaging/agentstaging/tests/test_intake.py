from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.intake import evaluate_intake  # noqa: E402
from agentstaging.models import PipelineState  # noqa: E402

POLICY = {
    "stagingBranch": "staging/agentic_signoff",
    "sizeLimits": {"maxChangedLines": 100, "maxFiles": 3},
    "humanRequiredGlobs": [".github/workflows/**", "build/**", "**/*.nuspec"],
    "securitySensitive": {
        "label": "security-sensitive",
        "signoffLabel": "security-signoff",
        "globs": ["**/*Crypto*", "dxaml/xcp/components/parser/**"],
        "textPatterns": ["CVE-\\d{4}-\\d+", "MSRC", "\\bsecurity\\b"],
    },
}


def make_pr(files=None, labels=("agent-authored",), **overrides):
    pr = {
        "number": 1, "author": "dev", "title": "Fix ListView scroll", "body": "Fixes a layout bug.",
        "labels": list(labels), "baseRef": "staging/agentic_signoff", "headRef": "user/dev/x",
        "files": files if files is not None else [file("dxaml/xcp/core/a.cpp")],
        "authorAllowlisted": True, "headSha": "abc",
    }
    pr.update(overrides)
    return pr


def file(path, patch="", additions=1, deletions=0, status="modified"):
    return {"path": path, "status": status, "additions": additions, "deletions": deletions, "patch": patch}


class IntakeTests(unittest.TestCase):
    def run_intake(self, pr, state=None, banned=()):
        return evaluate_intake(pr, POLICY, state or PipelineState(), list(banned))

    def test_clean_agent_pr_passes(self):
        verdict = self.run_intake(make_pr())
        self.assertEqual(verdict.name, "staging-intake-policy")
        self.assertEqual(verdict.conclusion, "success")
        self.assertEqual(verdict.headSha, "abc")

    def test_wrong_base_missing_label_and_not_allowlisted_all_reported(self):
        verdict = self.run_intake(make_pr(labels=(), baseRef="main", authorAllowlisted=False))
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("Base branch", verdict.summary)
        self.assertIn("agent-authored", verdict.summary)
        self.assertIn("not allowlisted", verdict.summary)
        self.assertEqual(verdict.summary.count("\n- ") + 1, 3)

    def test_fix_label_admits_without_agent_label(self):
        self.assertEqual(self.run_intake(make_pr(labels=("staging-fix",))).conclusion, "success")

    def test_kill_switch_blocks_even_fix_prs(self):
        state = PipelineState(killSwitch=True, killSwitchReason="incident 7")
        verdict = self.run_intake(make_pr(labels=("revert",)), state)
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("incident 7", verdict.summary)

    def test_frozen_allows_only_fix_and_revert(self):
        state = PipelineState(frozen=True)
        self.assertEqual(self.run_intake(make_pr(), state).conclusion, "failure")
        self.assertEqual(self.run_intake(make_pr(labels=("agent-authored", "revert")), state).conclusion, "success")
        self.assertEqual(self.run_intake(make_pr(labels=("Staging-Fix",)), state).conclusion, "success")

    def test_size_limits(self):
        big = self.run_intake(make_pr([file("a.cpp", additions=60, deletions=41)]))
        self.assertIn("101 lines", big.summary)
        at_limit = self.run_intake(make_pr([file("a.cpp", additions=60, deletions=40)]))
        self.assertEqual(at_limit.conclusion, "success")
        many = self.run_intake(make_pr([file(f"f{i}.cpp") for i in range(4)]))
        self.assertIn("4 files", many.summary)

    def test_human_required_path_tells_author_to_recreate_from_main(self):
        verdict = self.run_intake(make_pr([file("build\\AzurePipelines\\x.yml")]))
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("build/AzurePipelines/x.yml", verdict.summary)
        self.assertIn("branch cut from main", verdict.summary)

    def test_rename_out_of_human_required_path_is_caught(self):
        moved = file("src/x.nuspec.bak")
        moved["previousPath"] = "src/pkg/x.nuspec"
        self.assertEqual(self.run_intake(make_pr([moved])).conclusion, "failure")

    def test_security_sensitive_needs_signoff_label(self):
        for pr in (make_pr([file("dxaml/xcp/core/CryptoHelper.cpp")]),
                   make_pr(title="Fix for CVE-2026-1234"),
                   make_pr(labels=("agent-authored", "security-sensitive")),
                   make_pr(body="Hardening for Security review")):
            verdict = self.run_intake(pr)
            self.assertEqual(verdict.conclusion, "action_required", pr)
            self.assertIn("security-signoff", verdict.summary)
        signed = make_pr([file("dxaml/xcp/core/CryptoHelper.cpp")], labels=("agent-authored", "security-signoff"))
        self.assertEqual(self.run_intake(signed).conclusion, "success")

    def test_test_disabling_patterns_fail(self):
        patches = [
            "+    [Ignore]\n",
            '+        TEST_METHOD_PROPERTY(L"Ignore", L"True")\n',
            '+    [TestProperty("Ignore", "True")]\n',
            "+        Assert.Inconclusive(\"flaky\");\n",
            "-    TEST_METHOD(VerifyScroll);\n",
        ]
        for patch in patches:
            verdict = self.run_intake(make_pr([file("dxaml/test/a.cpp", patch)]))
            self.assertEqual(verdict.conclusion, "failure", patch)
            self.assertIn("Test-disabling", verdict.summary)

    def test_moved_or_reformatted_test_method_is_not_disabling(self):
        patch = "-    TEST_METHOD(VerifyScroll);\n+    TEST_METHOD(VerifyScroll); // moved\n"
        self.assertEqual(self.run_intake(make_pr([file("dxaml/test/a.cpp", patch)])).conclusion, "success")

    def test_removed_ignore_and_diff_headers_are_not_flagged(self):
        patch = "--- a/x.cs\n+++ b/x.cs\n-    [Ignore]\n+    [IgnoreDataMember]\n"
        self.assertEqual(self.run_intake(make_pr([file("dxaml/test/a.cs", patch)])).conclusion, "success")

    def test_bvt_edits_are_human_required(self):
        by_path = self.run_intake(make_pr([file("test/bvt/bvt-manifest.json")]))
        self.assertIn("BVT", by_path.summary)
        self.assertEqual(by_path.conclusion, "failure")
        removed = self.run_intake(make_pr([file("dxaml/test/a.cpp", '-        TEST_METHOD_PROPERTY(L"BVT", L"True")\n')]))
        self.assertEqual(removed.conclusion, "failure")
        self.assertIn("removes a BVT test property", removed.summary)

    def test_public_api_changes_fail(self):
        for path in ("controls/dev/ItemsView/ItemsView.idl", "dxaml/xcp/dxaml/idl/winrt/core/x.json"):
            verdict = self.run_intake(make_pr([file(path)]))
            self.assertEqual(verdict.conclusion, "failure", path)
            self.assertIn("Public API", verdict.summary)

    def test_x86_only_code_is_action_required(self):
        patch = "+#if defined(_M_IX86)\n+ x();\n+#endif\n"
        verdict = self.run_intake(make_pr([file("dxaml/xcp/core/a.cpp", patch)]))
        self.assertEqual(verdict.conclusion, "action_required")
        self.assertIn("x86-only", verdict.summary)

    def test_banned_words_are_whole_word_case_insensitive(self):
        self.assertEqual(self.run_intake(make_pr(title="HACK around layout"), banned=["hack"]).conclusion, "failure")
        self.assertEqual(self.run_intake(make_pr(title="Fix hackathon sample"), banned=["hack"]).conclusion, "success")

    def test_failure_outranks_action_required_and_lists_every_reason(self):
        verdict = self.run_intake(make_pr([file("build/x.yml"), file("a/Crypto.cpp")], title="todo"), banned=["todo"])
        self.assertEqual(verdict.conclusion, "failure")
        for text in ("Human-required", "Banned words", "security-signoff"):
            self.assertIn(text, verdict.summary)


if __name__ == "__main__":
    unittest.main()


class HumanPrTests(unittest.TestCase):
    def _pr(self, approvals):
        return {"number": 5, "author": "alice", "title": "Fix staging pipeline", "body": "", "labels": [],
                "baseRef": "staging/agentic_signoff", "headRef": "user/alice/x", "authorAllowlisted": False,
                "files": [{"path": "build/AgentStaging/WinUI-Staging-Validation.yml", "status": "modified",
                           "additions": 3, "deletions": 1, "patch": ""}],
                "humanApprovals": approvals, "headSha": "h"}

    def test_human_pr_needs_approval_from_someone_else(self):
        from agentstaging import config, intake
        from agentstaging.models import PipelineState

        policy = config.load_policy()
        self.assertEqual(intake.evaluate_intake(self._pr([]), policy, PipelineState(), []).conclusion,
                         "action_required")
        self.assertEqual(intake.evaluate_intake(self._pr(["alice"]), policy, PipelineState(), []).conclusion,
                         "action_required")
        self.assertEqual(intake.evaluate_intake(self._pr(["bob"]), policy, PipelineState(), []).conclusion,
                         "success")

    def test_human_pr_to_other_base_still_fails(self):
        from agentstaging import config, intake
        from agentstaging.models import PipelineState

        pr = dict(self._pr(["bob"]), baseRef="main")
        self.assertEqual(intake.evaluate_intake(pr, config.load_policy(), PipelineState(), []).conclusion, "failure")
