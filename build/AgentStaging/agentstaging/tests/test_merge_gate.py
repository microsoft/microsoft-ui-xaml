from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.merge_gate import SIGNOFF_CONTEXT, gate_statuses, human_signoff  # noqa: E402

REQUIRED = ["reviewer-a", "reviewer-b"]


def review(login, state, sha="h2"):
    return {"user": {"login": login}, "state": state, "commit_id": sha}


class HumanSignoffTests(unittest.TestCase):
    def test_both_approve_latest_commit(self):
        state, text = human_signoff(REQUIRED, "agent", [review("Reviewer-A", "APPROVED"),
                                                         review("reviewer-b", "APPROVED")], "h2")
        self.assertEqual(state, "success", text)

    def test_one_missing_stays_pending_and_names_them(self):
        state, text = human_signoff(REQUIRED, "agent", [review("reviewer-a", "APPROVED")], "h2")
        self.assertEqual(state, "pending")
        self.assertEqual(text, "1 of 2 required sign-offs on the latest commit")
        self.assertNotIn("reviewer", text, "public status text never names reviewers")

    def test_approval_of_older_commit_does_not_count(self):
        state, text = human_signoff(REQUIRED, "agent", [review("reviewer-a", "APPROVED", "h1"),
                                                         review("reviewer-b", "APPROVED")], "h2")
        self.assertEqual(state, "pending")
        self.assertNotIn("reviewer", text)

    def test_later_changes_requested_or_dismissal_revokes(self):
        reviews = [review("reviewer-a", "APPROVED"), review("reviewer-b", "APPROVED"),
                   review("reviewer-a", "CHANGES_REQUESTED")]
        self.assertEqual(human_signoff(REQUIRED, "agent", reviews, "h2")[0], "pending")
        reviews[-1] = review("reviewer-a", "DISMISSED")
        self.assertEqual(human_signoff(REQUIRED, "agent", reviews, "h2")[0], "pending")

    def test_comments_do_not_override_an_approval(self):
        reviews = [review("reviewer-a", "APPROVED"), review("reviewer-a", "COMMENTED"),
                   review("reviewer-b", "APPROVED")]
        self.assertEqual(human_signoff(REQUIRED, "agent", reviews, "h2")[0], "success")

    def test_required_author_counts_as_signed_off(self):
        self.assertEqual(human_signoff(REQUIRED, "reviewer-b", [review("reviewer-a", "APPROVED")], "h2")[0],
                         "success")
        self.assertEqual(human_signoff(REQUIRED, "reviewer-b", [], "h2")[0], "pending")


class GateStatusesTests(unittest.TestCase):
    PR = {"head": {"sha": "h2"}, "user": {"login": "agent"}}

    def test_placeholder_and_signoff(self):
        policy = {"review": {"placeholderAutoApprove": True}, "humanSignoff": {"enabled": True}}
        statuses = gate_statuses(policy, self.PR, [], REQUIRED)
        self.assertEqual([(c, s) for c, s, _ in statuses], [("winui-agent-review/primary", "success"),
                                                             ("winui-agent-review/verifier", "success"),
                                                             (SIGNOFF_CONTEXT, "pending")])

    def test_no_placeholder_leaves_agent_statuses_to_the_reviewers(self):
        statuses = gate_statuses({"review": {}, "humanSignoff": {"enabled": True}}, self.PR, [], REQUIRED)
        self.assertEqual([c for c, _, _ in statuses], [SIGNOFF_CONTEXT])

    def test_empty_signoff_list_fails_closed(self):
        statuses = gate_statuses({"humanSignoff": {"enabled": True}}, self.PR, [], [])
        self.assertEqual(statuses[0][:2], (SIGNOFF_CONTEXT, "pending"))


if __name__ == "__main__":
    unittest.main()
