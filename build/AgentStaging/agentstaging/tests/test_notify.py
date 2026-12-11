from datetime import datetime, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import notify  # noqa: E402
from agentstaging.models import Incident, StagingCommit, ValidationRun  # noqa: E402

OWNERS = {"namedContact": "neerajmsgithub", "roles": {"pipelineOwner": "@microsoft/tm-winui"},
          "infraContacts": ["infra-bob"]}
AREA_TESTS = {"defaultAdoAreaPath": "Default", "areas": {"C8": {"adoAreaPath": "Area\\C8"}}}
AREA_OWNERS = {"areas": [{"id": "C8", "paths": ["controls/dev/NumberBox/**"]}]}
WORKDAY = datetime(2026, 12, 9, 6, 0, tzinfo=timezone.utc)      # Wed 11:30 IST
NIGHT = datetime(2026, 12, 9, 20, 0, tzinfo=timezone.utc)       # Thu 01:30 IST


def _run(**kw):
    window = [StagingCommit("a1", 101, owner="alice", files=["controls/dev/NumberBox/NumberBox.cpp"]).to_dict(),
              StagingCommit("b2", 102, author="bob").to_dict(),
              StagingCommit("c3", 103).to_dict()]
    data = dict(runId="r1", sha="c3" * 20, lkgSha="00" * 20, result="fail", failureType="test", window=window,
                failures=[{"test": "T.A", "arch": "x64fre", "signature": "assert"}], url="https://ado/run/1")
    data.update(kw)
    return ValidationRun(**data)


def _incident(**kw):
    data = dict(id="inc-1", kind="staging-break", state="culprit-confirmed", openedAt="2026-12-09T00:00:00Z",
                failureType="test", suspects=[101, 102], culprits=[101])
    data.update(kw)
    return Incident(**data)


def _by(notes, channel):
    return [n for n in notes if n.channel == channel]


class IncidentNotificationTests(unittest.TestCase):
    def test_confirmed_culprit(self):
        notes = notify.incident_notifications(_incident(), _run(), OWNERS, AREA_TESTS, AREA_OWNERS, now=WORKDAY)
        comment, = _by(notes, "pr-comment")
        self.assertEqual((comment.target, comment.audience), (101, ["alice"]))
        teams, = _by(notes, "teams")
        self.assertEqual(teams.audience, ["alice", "@microsoft/tm-winui"])
        task, = _by(notes, "ado-task")
        self.assertEqual(task.audience, ["alice"])
        self.assertEqual(task.tags, ["staging-break", "product"])
        self.assertEqual(task.areaPath, "Area\\C8")
        self.assertNotIn(notify.MANUAL_ACTIONS_NOTE, teams.body)
        self.assertEqual(teams.links, [{"title": "Validation run r1", "url": "https://ado/run/1"}])

    def test_culprit_without_known_owner_falls_back_to_named_contact(self):
        notes = notify.incident_notifications(_incident(culprits=[103, 999]), _run(), OWNERS, AREA_TESTS)
        self.assertEqual([n.audience for n in _by(notes, "pr-comment")], [["neerajmsgithub"]] * 2)
        self.assertEqual(_by(notes, "ado-task")[0].areaPath, "Default")

    def test_unconfirmed_notifies_suspects_and_assigns_pipeline_owner(self):
        notes = notify.incident_notifications(_incident(state="unconfirmed", culprits=[]), _run(), OWNERS,
                                              AREA_TESTS, AREA_OWNERS)
        self.assertEqual(_by(notes, "pr-comment"), [])
        self.assertEqual(_by(notes, "teams")[0].audience, ["alice", "bob", "@microsoft/tm-winui"])
        self.assertIn("#101, #102", _by(notes, "teams")[0].body)
        self.assertEqual(_by(notes, "ado-task")[0].audience, ["neerajmsgithub"])

    def test_infra_goes_to_pipeline_owner_and_infra_contacts_only(self):
        inc = _incident(kind="infra", failureType="infra", culprits=[], state="open")
        notes = notify.incident_notifications(inc, _run(failureType="infra", infraReason="pool"), OWNERS, AREA_TESTS)
        self.assertEqual(_by(notes, "pr-comment"), [])
        self.assertEqual(_by(notes, "teams")[0].audience, ["@microsoft/tm-winui", "infra-bob"])
        task, = _by(notes, "ado-task")
        self.assertEqual((task.audience, task.tags), (["neerajmsgithub"], ["staging-break", "infra"]))

    def test_explicit_pipeline_owner_is_assigned(self):
        owners = dict(OWNERS, currentPipelineOwner="carol")
        inc = _incident(kind="infra", failureType="infra", culprits=[])
        task, = _by(notify.incident_notifications(inc, None, owners, AREA_TESTS), "ado-task")
        self.assertEqual(task.audience, ["carol"])

    def test_stall_is_high_severity_to_pipeline_owner(self):
        notes = notify.incident_notifications(_incident(), _run(), OWNERS, AREA_TESTS, stalled=True, now=NIGHT)
        stall = [n for n in notes if n.dedupeKey.endswith("|stalled")]
        self.assertEqual(len(stall), 1)
        self.assertEqual((stall[0].severity, stall[0].audience), ("high", ["@microsoft/tm-winui"]))
        self.assertIn(notify.MANUAL_ACTIONS_NOTE, stall[0].body)

    def test_already_sent_keys_are_skipped(self):
        first = notify.incident_notifications(_incident(), _run(), OWNERS, AREA_TESTS)
        inc = _incident(notifications=[n.dedupeKey for n in first[:2]])
        again = notify.incident_notifications(inc, _run(), OWNERS, AREA_TESTS)
        self.assertEqual([n.dedupeKey for n in again], [n.dedupeKey for n in first[2:]])

    def test_dedupe_key_is_stable(self):
        self.assertEqual(notify.dedupe_key(_incident(), "teams", "open"), "inc-1|teams|open")
        self.assertEqual(notify.dedupe_key(_incident().to_dict(), "teams", "open"), "inc-1|teams|open")


class WorkingHoursTests(unittest.TestCase):
    def test_ist_working_hours(self):
        self.assertTrue(notify.is_ist_working_hours(WORKDAY))
        self.assertFalse(notify.is_ist_working_hours(NIGHT))
        self.assertFalse(notify.is_ist_working_hours(datetime(2026, 12, 12, 6, 0, tzinfo=timezone.utc)))  # Sat
        self.assertTrue(notify.is_ist_working_hours(datetime(2026, 12, 9, 3, 30, tzinfo=timezone.utc)))  # 09:00
        self.assertFalse(notify.is_ist_working_hours(datetime(2026, 12, 9, 12, 30, tzinfo=timezone.utc)))  # 18:00


class PromotionNotificationTests(unittest.TestCase):
    def test_batch_caused_assigns_culprit_owner(self):
        record = {"pr": 500, "branch": "promote/x", "attempts": 2, "culprits": [{"pr": 101, "owner": "alice"}],
                  "url": "https://github/pr/500"}
        notes = notify.promotion_notifications(record, "batch-caused", OWNERS)
        self.assertEqual([n.channel for n in notes], ["teams", "pr-comment", "ado-task"])
        task = notes[2]
        self.assertEqual((task.audience, task.tags), (["alice"], ["promotion-break", "batch-caused"]))
        self.assertEqual(notes[1].target, 500)
        self.assertEqual(task.dedupeKey, "promotion-500|ado-task|batch-caused:2")

    def test_infra_assigns_pipeline_owner_and_dedupes(self):
        record = {"pr": 500, "attempts": 1}
        notes = notify.promotion_notifications(record, "infra", OWNERS)
        self.assertEqual(notes[2].audience, ["neerajmsgithub"])
        record["notifications"] = [n.dedupeKey for n in notes]
        self.assertEqual(notify.promotion_notifications(record, "infra", OWNERS), [])
        self.assertEqual(notify.promotion_notifications(record, "paused", OWNERS)[0].severity, "high")


class PayloadTests(unittest.TestCase):
    def test_ado_task_payload(self):
        patch = notify.ado_task_payload(_incident(), "alice", "Area\\C8", ["staging-break", "product"])
        fields = {p["path"]: p["value"] for p in patch}
        self.assertTrue(all(p["op"] == "add" for p in patch))
        self.assertEqual(fields["/fields/System.Title"], "[staging-break] inc-1: #101")
        self.assertEqual(fields["/fields/System.AssignedTo"], "alice")
        self.assertEqual(fields["/fields/System.AreaPath"], "Area\\C8")
        self.assertEqual(fields["/fields/System.Tags"], "staging-break; product")
        self.assertIn("<table>", fields["/fields/System.Description"])
        self.assertNotIn("/fields/System.IterationPath", fields)

    def test_description_is_escaped(self):
        patch = notify.ado_task_payload(_incident(id="<x>"), "", "", [])
        desc = next(p["value"] for p in patch if p["path"] == "/fields/System.Description")
        self.assertIn("&lt;x&gt;", desc)
        self.assertFalse(any(p["path"] == "/fields/System.AssignedTo" for p in patch))

    def test_teams_card(self):
        n = notify.Notification("teams", ["alice"], "Title", "Body", "high", "k", "inc-1",
                                links=[{"title": "Run", "url": "https://x"}])
        card = notify.teams_card(n)
        self.assertEqual((card["type"], card["version"]), ("AdaptiveCard", "1.5"))
        self.assertEqual([b["type"] for b in card["body"]], ["TextBlock", "TextBlock", "FactSet"])
        self.assertEqual(card["body"][0]["color"], "Attention")
        self.assertIn({"title": "Owners", "value": "alice"}, card["body"][2]["facts"])
        self.assertEqual(card["actions"], [{"type": "Action.OpenUrl", "title": "Run", "url": "https://x"}])
        self.assertEqual(notify.teams_card(n.to_dict()), card)


if __name__ == "__main__":
    unittest.main()
