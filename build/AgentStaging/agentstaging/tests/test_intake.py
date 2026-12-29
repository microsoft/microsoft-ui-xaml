import json
from pathlib import Path
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli, clients  # noqa: E402
from agentstaging.intake import evaluate_intake  # noqa: E402
from agentstaging.models import PipelineState  # noqa: E402

CHECKED_IN_POLICY = json.loads((Path(__file__).resolve().parents[4] / ".github/agent-staging/agent-review-policy.json")
                               .read_text(encoding="utf-8"))

POLICY = {
    "stagingBranch": "staging/agentic_signoff",
    "sizeLimits": {"maxChangedLines": 100, "maxFiles": 3},
    "securitySensitive": {
        "label": "security-sensitive",
        "signoffLabel": "security-signoff",
        "globs": ["**/*Crypto*", "dxaml/xcp/components/parser/**"],
        "textPatterns": ["CVE-\\d{4}-\\d+", "MSRC", "\\bsecurity\\b"],
    },
    "infrastructureOnly": CHECKED_IN_POLICY["infrastructureOnly"],
}


def make_pr(files=None, labels=("agent-authored",), **overrides):
    pr = {
        "number": 1, "author": "dev", "title": "Fix ListView scroll", "body": "Fixes a layout bug.",
        "labels": list(labels), "baseRef": "staging/agentic_signoff", "headRef": "user/dev/x",
        "files": files if files is not None else [file("dxaml/xcp/core/a.cpp")],
        "authorAllowlisted": True, "headSha": "abc",
    }
    pr.update(overrides)
    pr.setdefault("changedFiles", len(pr["files"]))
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

    def test_wrong_base_and_untrusted_author_all_reported(self):
        verdict = self.run_intake(make_pr(baseRef="main", authorAllowlisted=False, authorAssociation="CONTRIBUTOR"))
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("Base branch", verdict.summary)
        self.assertIn("not a member of the repository's organization", verdict.summary)
        self.assertEqual(verdict.summary.count("\n- ") + 1, 2)

    def test_human_pr_without_label_from_member_passes_without_human_review(self):
        verdict = self.run_intake(make_pr(labels=(), authorAllowlisted=False, authorAssociation="MEMBER"))
        self.assertEqual(verdict.conclusion, "success")

    def test_only_org_members_and_owners_or_allowlisted_accounts_pass(self):
        for association in ("MEMBER", "OWNER", "member"):
            verdict = self.run_intake(make_pr(authorAllowlisted=False, authorAssociation=association))
            self.assertEqual(verdict.conclusion, "success", association)
        for association in ("COLLABORATOR", "CONTRIBUTOR", "NONE", ""):
            verdict = self.run_intake(make_pr(authorAllowlisted=False, authorAssociation=association))
            self.assertEqual(verdict.conclusion, "failure", association)
            self.assertIn("not a member of the repository's organization", verdict.summary)
        allowlisted = self.run_intake(make_pr(authorAllowlisted=True, authorAssociation="COLLABORATOR"))
        self.assertEqual(allowlisted.conclusion, "success")

    def test_fork_pr_is_rejected(self):
        verdict = self.run_intake(make_pr(repo="microsoft/microsoft-ui-xaml", headRepo="someone/microsoft-ui-xaml"))
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("fork", verdict.summary)

    def test_deleted_fork_is_rejected_and_repo_case_is_ignored(self):
        deleted = self.run_intake(make_pr(repo="microsoft/microsoft-ui-xaml", headRepo=""))
        self.assertEqual(deleted.conclusion, "failure")
        self.assertIn("fork", deleted.summary)
        same = self.run_intake(make_pr(repo="microsoft/microsoft-ui-xaml", headRepo="Microsoft/Microsoft-UI-Xaml"))
        self.assertEqual(same.conclusion, "success")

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

    def test_sync_pr_size_limits_apply_to_its_diff_against_main(self):
        # 3000 lines over 58 files against staging, almost all of it main's already-validated content.
        pr_files = [file(f"dxaml/xcp/core/f{i}.cpp", additions=50, deletions=2) for i in range(58)]
        small = make_pr(pr_files, labels=(), headRef="sync/main-20261224-0130",
                        mainDiffFiles=[file("dxaml/xcp/core/f3.cpp", additions=20, deletions=5),
                                       file("dxaml/xcp/core/staging_only.cpp", additions=900)])
        verdict = self.run_intake(small)
        self.assertEqual(verdict.conclusion, "success", verdict.summary)
        self.assertIn("differ from main", verdict.summary)
        resolutions = [file(f"dxaml/xcp/core/f{i}.cpp", additions=30) for i in range(4)]
        large = self.run_intake(make_pr(pr_files, labels=(), headRef="sync/main-20261224-0130",
                                        mainDiffFiles=resolutions))
        self.assertEqual(large.conclusion, "failure")
        self.assertIn("120 lines", large.summary)
        self.assertIn("4 files", large.summary)

    def test_non_sync_pr_size_limits_ignore_the_diff_against_main(self):
        pr_files = [file(f"f{i}.cpp", additions=50) for i in range(4)]
        verdict = self.run_intake(make_pr(pr_files, headRef="user/dev/sync/main-x", mainDiffFiles=[]))
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("200 lines", verdict.summary)
        self.assertIn("4 files", verdict.summary)

    def test_sync_pr_without_a_complete_diff_against_main_fails_closed(self):
        for overrides in ({"mainDiffError": "502 Bad Gateway"}, {},
                          {"mainDiffFiles": [file(f"f{i}.cpp") for i in range(300)]}):
            verdict = self.run_intake(make_pr(labels=(), headRef="sync/main-20261224-0130", **overrides))
            self.assertEqual(verdict.conclusion, "failure", overrides)
            self.assertIn("fails closed", verdict.summary)

    def test_approved_infrastructure_only_pr_passes(self):
        verdict = self.run_intake(make_pr([file("build\\AgentStaging\\agentstaging\\intake.py"),
                                           file(".github/workflows/staging-intake-policy.yml"),
                                           file(".github/agent-staging/agent-review-policy.json")]))
        self.assertEqual(verdict.conclusion, "success")
        self.assertEqual(self.run_intake(make_pr([file("docs/agent-staging/admin-setup.md")])).conclusion, "success")

    def test_infrastructure_pr_with_non_approved_files_fails(self):
        cases = [
            [file("build/AgentStaging/agentstaging/intake.py"), file("dxaml/xcp/core/a.cpp")],
            [file("docs/agent-staging/README.md"), file("controls/dev/NumberBox/NumberBox.cpp")],
            [file("build/WinUI-PR.yml")],
            [file("build\\AzurePipelinesTemplates\\x.yml"), file(".github/workflows/y.yml")],
            [file("dxaml/xcp/core/a.cpp"), file("Build.cmd")],
            [file("dxaml/xcp/core/a.cpp"), file(".github/workflows/staging-docs.yml")],
        ]
        for files in cases:
            verdict = self.run_intake(make_pr(files))
            self.assertEqual(verdict.conclusion, "failure", files)
            self.assertIn("only approved infrastructure files", verdict.summary)

    def test_rename_out_of_infrastructure_counts_both_paths(self):
        moved = dict(file("dxaml/xcp/core/a.ps1"), previousPath="build/PipelineScripts/a.ps1", status="renamed")
        verdict = self.run_intake(make_pr([moved]))
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("build/PipelineScripts/a.ps1", verdict.summary)

    def test_product_only_pr_is_not_infrastructure(self):
        verdict = self.run_intake(make_pr([file("dxaml/xcp/core/a.cpp"), file("test/bvt/bvt-manifest.json")]))
        self.assertEqual(verdict.conclusion, "success")

    def test_missing_infrastructure_policy_fails_closed(self):
        policy = {k: v for k, v in POLICY.items() if k != "infrastructureOnly"}
        verdict = evaluate_intake(make_pr(), policy, PipelineState(), [])
        self.assertEqual(verdict.conclusion, "failure")
        self.assertIn("fails closed", verdict.summary)

    def test_incomplete_or_unreadable_file_list_fails_closed(self):
        for overrides in ({"changedFiles": 3001}, {"changedFiles": None}, {"filesError": "502 Bad Gateway"}):
            verdict = self.run_intake(make_pr(**overrides))
            self.assertEqual(verdict.conclusion, "failure", overrides)
            self.assertIn("fails closed", verdict.summary)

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

    def test_bvt_edits_pass_with_a_note_for_the_agent_reviewers(self):
        by_path = self.run_intake(make_pr([file("test/bvt/bvt-manifest.json")]))
        self.assertEqual(by_path.conclusion, "success")
        self.assertIn("BVT definition changed", by_path.summary)
        removed = self.run_intake(make_pr([file("dxaml/test/a.cpp", '-        TEST_METHOD_PROPERTY(L"BVT", L"True")\n')]))
        self.assertEqual(removed.conclusion, "success")
        self.assertIn("removes a BVT test property", removed.summary)

    def test_public_api_changes_pass_with_a_note(self):
        for path in ("controls/dev/ItemsView/ItemsView.idl", "dxaml/xcp/dxaml/idl/winrt/core/x.json"):
            verdict = self.run_intake(make_pr([file(path)]))
            self.assertEqual(verdict.conclusion, "success", path)
            self.assertIn("Public API", verdict.summary)

    def test_x86_only_code_is_a_note(self):
        patch = "+#if defined(_M_IX86)\n+ x();\n+#endif\n"
        verdict = self.run_intake(make_pr([file("dxaml/xcp/core/a.cpp", patch)]))
        self.assertEqual(verdict.conclusion, "success")
        self.assertIn("x86-only", verdict.summary)

    def test_banned_words_are_whole_word_case_insensitive(self):
        self.assertEqual(self.run_intake(make_pr(title="HACK around layout"), banned=["hack"]).conclusion, "failure")
        self.assertEqual(self.run_intake(make_pr(title="Fix hackathon sample"), banned=["hack"]).conclusion, "success")

    def test_failure_outranks_action_required_and_lists_every_reason(self):
        verdict = self.run_intake(make_pr([file("a/Crypto.cpp")], title="todo", authorAllowlisted=False),
                                  banned=["todo"])
        self.assertEqual(verdict.conclusion, "failure")
        for text in ("not a member of the repository's organization", "Banned words", "security-signoff"):
            self.assertIn(text, verdict.summary)


class IntakeCommandTests(unittest.TestCase):
    def run_command(self, list_files, changed_files=1, head_ref="user/dev/x", compare=None):
        event = {"pull_request": {
            "number": 7, "title": "Fix", "body": "", "labels": [], "user": {"login": "dev"},
            "author_association": "MEMBER", "changed_files": changed_files,
            "base": {"ref": "staging/agentic_signoff"},
            "head": {"ref": head_ref, "sha": "abc", "repo": {"full_name": "o/r"}},
        }}
        args = mock.Mock(event="event.json", repo="o/r")
        summaries = []

        def no_compare(base, head):
            raise AssertionError("compare must only be read for sync PRs")

        with mock.patch.object(cli, "_read_json", return_value=event), \
                mock.patch.object(clients.GitHub, "list_pr_files", side_effect=list_files), \
                mock.patch.object(clients.GitHub, "compare", side_effect=compare or no_compare) as compared, \
                mock.patch.object(cli, "_summary", side_effect=summaries.append), \
                mock.patch.object(cli.config, "load_policy", return_value=CHECKED_IN_POLICY), \
                mock.patch.dict("os.environ", {"STAGING_INTAKE_ENABLED": "true", "STAGING_FROZEN": "false"}):
            code = cli.cmd_intake(args)
        self.compare_calls = compared.call_args_list
        return code, summaries[-1]

    def test_complete_file_list_passes(self):
        code, _ = self.run_command(lambda number: [{"filename": "dxaml/xcp/core/a.cpp", "additions": 1}])
        self.assertEqual(code, 0)

    def test_api_error_or_truncated_list_fails_closed(self):
        def boom(number):
            raise clients.ClientError(502, "Bad Gateway", "files")

        for list_files, changed in ((boom, 1), (lambda number: [{"filename": "a.cpp"}], 3001),
                                    (lambda number: [{"unexpected": True}], 1)):
            code, summary = self.run_command(list_files, changed)
            self.assertEqual(code, 1)
            self.assertIn("fails closed", summary)

    def sync_files(self, number):
        return [{"filename": f"dxaml/xcp/core/f{i}.cpp", "additions": 50, "deletions": 2} for i in range(58)]

    def test_sync_pr_is_sized_by_its_diff_against_main(self):
        small = lambda base, head: {"files": [{"filename": "dxaml/xcp/core/f1.cpp", "additions": 12}]}
        code, summary = self.run_command(self.sync_files, 58, "sync/main-20261224-0130", small)
        self.assertEqual(code, 0, summary)
        self.assertEqual([c.args for c in self.compare_calls], [("main", "abc")])
        large = lambda base, head: {"files": [{"filename": f"dxaml/xcp/core/f{i}.cpp", "additions": 400}
                                              for i in range(5)]}
        code, summary = self.run_command(self.sync_files, 58, "sync/main-20261224-0130", large)
        self.assertEqual(code, 1)
        self.assertIn("2000 lines", summary)

    def test_sync_pr_compare_error_or_malformed_response_fails_closed(self):
        def boom(base, head):
            raise clients.ClientError(404, "Not Found", "compare")

        for compare in (boom, lambda base, head: {"status": "ahead"},
                        lambda base, head: {"files": [{"unexpected": True}]}):
            code, summary = self.run_command(self.sync_files, 58, "sync/main-20261224-0130", compare)
            self.assertEqual(code, 1)
            self.assertIn("fails closed", summary)


if __name__ == "__main__":
    unittest.main()

