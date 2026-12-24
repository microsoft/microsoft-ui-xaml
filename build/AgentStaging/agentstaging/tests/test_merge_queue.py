from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import merge_queue  # noqa: E402
from agentstaging.models import PipelineState  # noqa: E402

GREEN = {c: "success" for c in merge_queue.DEFAULT_REQUIRED_CHECKS}
POLICY = {"intake": {"maxMergesPerDay": 3}}


def pr(number, body="", labels=("agent-authored",), state="clean", checks=None, **extra):
    return dict({"number": number, "body": body, "labels": list(labels), "headSha": f"sha{number}", "draft": False,
                 "baseRef": "staging/agentic_signoff", "mergeableState": state,
                 "checks": GREEN if checks is None else checks}, **extra)


def plan(prs, state=None, merged=(), closed=(), merged_today=0, policy=POLICY):
    return merge_queue.plan_merges(prs, state or PipelineState(), policy, set(merged), set(closed), merged_today)


class MergeQueueTests(unittest.TestCase):
    def test_depends_on_parses_footer(self):
        self.assertEqual(merge_queue.depends_on("text\nDepends-On: #12, #7\nDepends-on: #12"), [7, 12])

    def test_dependency_merges_first_and_only_one_merge_per_pass(self):
        actions, decisions = plan([pr(20, "Depends-On: #30"), pr(30), pr(10)])
        self.assertEqual(actions, [{"type": "merge", "pr": 10, "sha": "sha10", "method": "squash"}])
        reasons = dict(decisions)
        self.assertIn("waiting for open dependency #30", reasons[20])
        self.assertEqual(reasons[30], "eligible; waiting for the next pass")

    def test_merged_dependency_unblocks(self):
        actions, _ = plan([pr(20, "Depends-On: #30")], merged={30})
        self.assertEqual(actions[0]["pr"], 20)

    def test_closed_dependency_blocks(self):
        actions, decisions = plan([pr(20, "Depends-On: #30")], closed={30})
        self.assertEqual(actions, [])
        self.assertIn("closed, unmerged", dict(decisions)[20])

    def test_kill_switch_merges_nothing(self):
        actions, decisions = plan([pr(1)], state=PipelineState(killSwitch=True))
        self.assertEqual((actions, decisions[0][1]), ([], "kill switch is on"))

    def test_freeze_admits_only_fix_and_revert(self):
        actions, _ = plan([pr(1), pr(2, labels=("staging-fix",))], state=PipelineState(frozen=True))
        self.assertEqual([a["pr"] for a in actions], [2])

    def test_red_or_missing_check_blocks(self):
        checks = dict(GREEN, **{"winui-agent-review/verifier": "action_required"})
        actions, decisions = plan([pr(1, checks=checks), pr(2, checks={})])
        self.assertEqual(actions, [])
        self.assertIn("winui-agent-review/verifier", dict(decisions)[1])

    def test_behind_pr_gets_branch_update_not_merge(self):
        actions, _ = plan([pr(1, state="behind")])
        self.assertEqual(actions, [{"type": "update-branch", "pr": 1, "sha": "sha1"}])

    def test_daily_cap(self):
        actions, decisions = plan([pr(1)], merged_today=3)
        self.assertEqual(actions, [])
        self.assertEqual(decisions[0][1], "daily merge cap reached")

    def test_human_pr_is_merged_like_agent_pr_and_drafts_are_skipped(self):
        actions, _ = plan([pr(1, labels=()), pr(2, draft=True)])
        self.assertEqual([a["pr"] for a in actions], [1])

    def test_dependency_cycle_does_not_hang(self):
        actions, decisions = plan([pr(1, "Depends-On: #2"), pr(2, "Depends-On: #1")])
        self.assertEqual(actions, [])
        self.assertEqual(len(decisions), 2)

    def test_main_sync_pr_is_never_squash_merged(self):
        actions, decisions = plan([pr(1, labels=(), headRef="sync/main-20260101-0000")])
        self.assertEqual(actions, [])
        self.assertIn("merge commit", dict(decisions)[1])

    def test_generated_revert_needs_verify_branch_success_on_head(self):
        frozen = PipelineState(frozen=True)
        for conclusion in (None, "pending", "failure"):
            checks = dict(GREEN, **({"staging-verify-branch": conclusion} if conclusion else {}))
            actions, decisions = plan([pr(1, labels=("revert",), headRef="revert/INC-1", checks=checks)], state=frozen)
            self.assertEqual(actions, [], conclusion)
            self.assertIn("staging-verify-branch", dict(decisions)[1])
        checks = dict(GREEN, **{"staging-verify-branch": "success"})
        actions, _ = plan([pr(1, labels=("revert",), headRef="revert/INC-1", checks=checks)], state=frozen)
        self.assertEqual([a["pr"] for a in actions], [1])


if __name__ == "__main__":
    unittest.main()
