import copy
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import triage as t
from test_triage import FakeGitHub, MAPPING, agent_output, event


class ProjectFake:
    def __init__(self):
        self.item = {
            "id": "item_id", "isArchived": False,
            "project": {"id": "project_id"}, "fieldValueByName": None,
        }
        self.mutations = []
        self.title = "WinUI"
        self.closed = False
        self.options = [{"id": name + "_id", "name": name} for name in ("P0", "P1", "P2", "P3", "P4")]
        self.fail_update = False
        self.queries = []

    def graphql(self, query, variables):
        self.queries.append((query, variables))
        if "addProjectV2ItemById" in query:
            raise AssertionError("Triage must never insert a project item with a PAT")
        if "updateProjectV2ItemFieldValue" in query:
            self.mutations.append(("update", variables))
            if self.fail_update:
                raise t.ProjectError("Project update failed")
            self.item["fieldValueByName"] = {
                "__typename": "ProjectV2ItemFieldSingleSelectValue",
                "optionId": variables["option"], "name": variables["option"].removesuffix("_id"),
            }
            return {"updateProjectV2ItemFieldValue": {"projectV2Item": {"id": self.item["id"]}}}
        if "organization(" in query:
            return {"organization": {"projectV2": {
                "id": "project_id", "title": self.title, "closed": self.closed,
                "fields": {
                    "pageInfo": {"hasNextPage": False},
                    "nodes": [{"id": "priority_id", "name": "Priority", "options": self.options}],
                },
            }}}
        return {"node": {
            "id": variables["issue"],
            "projectItems": {
                "pageInfo": {"hasNextPage": False, "endCursor": None},
                "nodes": [copy.deepcopy(self.item)] if self.item else [],
            },
        }}


class MetadataTests(unittest.TestCase):
    def setUp(self):
        self.client = FakeGitHub()
        self.project = ProjectFake()
        self.environment = patch.dict(os.environ, {"TRIAGE_PROJECT_TOKEN": ""})
        self.environment.start()
        self.addCleanup(self.environment.stop)

    def assess(self, **changes):
        evidence = t.prepare(self.client, event(), MAPPING)
        result = t.validate(agent_output(evidence, **changes), evidence)
        return result, evidence

    def test_table_change_drives_priority_prompt_and_stale_policy_detection(self):
        policy, _ = t.load_priority_policy()
        result, evidence = self.assess(
            impact="BROKEN_FUNCTIONALITY", priority_reason="The reported common capability fails.",
        )
        changed = "\n".join(
            line.replace("| P2 | P2 |", "| P3 | P4 |")
            if line.startswith("| BROKEN_FUNCTIONALITY |") else line
            for line in policy.splitlines()
        ) + "\n"
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "priority-policy.md"
            path.write_text(changed, encoding="utf-8")
            with patch.object(t, "PRIORITY_POLICY_PATH", path):
                with self.assertRaises(t.TriageError):
                    t.publish(self.client, result, evidence, MAPPING, True)
                self.assertEqual(self.client.writes, [])
                for workaround, expected in ((False, "P3"), (True, "P4")):
                    updated, _ = self.assess(
                        impact="BROKEN_FUNCTIONALITY", workaround=workaround,
                        priority_reason="The reported capability fails.",
                    )
                    self.assertEqual(updated["priority"], expected)
                context = Path(directory) / "context.json"
                prompt = Path(directory) / "prompt.txt"
                context.write_text(t.format_model_context(evidence), encoding="utf-8")
                prompt.write_text(t.CONTEXT_MARKER, encoding="utf-8")
                t.attach_context(str(context), str(prompt))
                self.assertTrue(prompt.read_text(encoding="utf-8").startswith(
                    changed + "\n\n" + t.CONTEXT_START
                ))

    def test_invalid_policy_tables_fail_before_publication(self):
        policy, _ = t.load_priority_policy()
        first_row = next(line for line in policy.splitlines() if line.startswith("| CRASH |"))
        for invalid in (
            policy.replace("| P0 | P0 |", "| P5 | P0 |"),
            policy.replace("| P0 | P0 |", "| P0 | P5 |"),
            policy.replace(first_row, first_row + "\n" + first_row),
            policy.replace("| Impact |", "| Unknown |"),
            policy.replace("| CRASH | BUG |", "| CRASH | INVALID |"),
            "\n".join(line for line in policy.splitlines() if not line.startswith("| OTHER |")),
            policy.replace("| P0 | P0 |", "| P0 |"),
        ):
            with self.subTest(invalid=invalid[:80]), tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "priority-policy.md"
                path.write_text(invalid, encoding="utf-8")
                with patch.object(t, "PRIORITY_POLICY_PATH", path), self.assertRaises(t.TriageError):
                    self.assess()
                self.assertEqual(self.client.writes, [])

    def publish(self, changes=None, write=True):
        result, evidence = self.assess(
            impact="BROKEN_FUNCTIONALITY",
            priority_reason="Item search fails in a moderately used path and blocks the reported shipping workflow.",
            **(changes or {}),
        )
        with (
            patch.dict(os.environ, {"TRIAGE_PROJECT_TOKEN": "fixture-token"}),
            patch.object(t, "GitHub", return_value=self.project),
        ):
            return t.publish(self.client, result, evidence, MAPPING, write)

    def test_evidence_qualified_rows_support_all_tiers_without_automatic_workaround_demotion(self):
        for impact, priority in (
            ("CRASH", "P0"), ("DATA_LOSS", "P0"), ("SECURITY", "P0"),
            ("PUBLIC_API_BREAK", "P0"), ("SEVERE_RELIABILITY", "P0"),
            ("REGRESSION", "P1"), ("ADOPTION_BLOCKER", "P1"),
            ("SERIOUS_COMMON_PATH", "P1"),
            ("BROKEN_FUNCTIONALITY", "P2"), ("MATERIAL_FEATURE", "P2"),
            ("NICE_TO_HAVE", "P3"),
            ("NEEDS_VALIDATION", "P3"),
            ("NON_PRODUCTION", "P4"),
            ("OTHER", None),
        ):
            for workaround in (False, True):
                with self.subTest(impact=impact, workaround=workaround):
                    kind = "FEATURE" if impact == "MATERIAL_FEATURE" else "BUG"
                    self.client.issue["type"] = {"name": kind.title()}
                    result, _ = self.assess(
                        issue_kind=kind, impact=impact, workaround=workaround,
                        priority_reason="The report supports this row's trigger, app workflow and remaining harm.",
                    )
                    self.assertEqual(result["priority"], priority)

    def test_retired_reach_based_rows_cannot_authorize_priority(self):
        for impact in (
            "CRITICAL_WIDESPREAD", "BROAD_SERIOUS_IMPACT",
            "MAJOR_PRODUCTION_REGRESSION", "MATERIAL_IMPACT", "POLISH_OR_NICHE",
        ):
            with self.subTest(impact=impact), self.assertRaisesRegex(t.TriageError, "Invalid priority impact"):
                self.assess(impact=impact, priority_reason="The retired selector is not a current policy row.")

    def test_reported_regression_is_not_restricted_to_latest_stable_release(self):
        for affected in ("older release", "main-branch build", "latest stable release"):
            with self.subTest(affected=affected):
                result, _ = self.assess(
                    impact="REGRESSION", workaround=True,
                    priority_reason=f"A reported repro shows a major common-path responsiveness regression in the {affected}.",
                )
                self.assertEqual(result["priority"], "P1")

    def test_content_and_type_changes_invalidate_prepared_assessment(self):
        for change in ("body", "type"):
            with self.subTest(change=change):
                client = FakeGitHub()
                evidence = t.prepare(client, event(), MAPPING)
                result = t.validate(agent_output(evidence), evidence)
                if change == "body":
                    client.issue["body"] += " New failure evidence."
                else:
                    client.issue["type"] = {"id": 2, "name": "Task"}
                with self.assertRaises(t.TriageError):
                    t.publish(client, result, evidence, MAPPING, True)
                self.assertEqual(client.writes, [])

    def test_nonbugs_conflicting_types_truncation_and_missing_reason_defer_priority(self):
        for kind, source_kind, existing_type, truncated, reason in (
            ("FEATURE", "BUG", "Bug", False, "Feature request."),
            ("OTHER", "BUG", "Bug", False, "How-to question."),
            ("BUG", "FEATURE", None, False, "Contradicts feature intake."),
            ("BUG", "BUG", "Task", False, "Contradicts existing Type."),
            ("BUG", "BUG", None, True, "Omitted evidence."),
            ("BUG", "BUG", None, False, "None"),
        ):
            with self.subTest(kind=kind, source=source_kind, existing_type=existing_type, truncated=truncated):
                evidence = t.prepare(self.client, event(), MAPPING)
                evidence.update(
                    issue_kind=source_kind, existing_issue_type=existing_type,
                    context_truncated=truncated,
                )
                result = t.validate(agent_output(
                    evidence, issue_kind=kind, impact="CRASH", priority_reason=reason,
                ), evidence)
                self.assertIsNone(result["priority"])
                self.assertTrue(result["review_notes"])

    def test_priority_is_independent_of_area_and_reproduction_confidence(self):
        result, _ = self.assess(
            area="None", area_confidence="NONE", routing_reason="None",
            impact="CRASH",
            priority_reason="Reported process termination on a common input hot path prevents the mainstream app workflow.",
            reproduction="INSUFFICIENT", missing_information="Please supply the triggering steps.",
        )
        self.assertEqual(result["priority"], "P0")

    def test_malformed_or_partial_priority_fields_fail_and_legacy_cannot_authorize_priority(self):
        evidence = t.prepare(self.client, event(), MAPPING)
        for changes in (
            {"impact": "P0"}, {"workaround": "false"}, {"workaround": 1},
            {"priority_reason": ""}, {"priority_reason": "x" * 401},
            {"impact": "LATEST_RELEASE_REGRESSION"},
        ):
            with self.subTest(changes=changes), self.assertRaises(t.TriageError):
                t.validate(agent_output(evidence, **changes), evidence)
        fields = ("impact", "workaround", "priority_reason")
        for missing in fields:
            output = agent_output(evidence)
            output["items"][0].pop(missing)
            with self.subTest(missing=missing), self.assertRaises(t.TriageError):
                t.validate(output, evidence)
        output = agent_output(evidence)
        for field in fields:
            output["items"][0].pop(field)
        result = t.validate(output, evidence)
        self.assertIsNone(result["priority"])
        self.assertTrue(any("no priority assessment" in note for note in result["normalization_notes"]))

    def test_supported_feature_rows_can_receive_priority_without_bug_type(self):
        for impact, priority in (
            ("ADOPTION_BLOCKER", "P1"), ("SERIOUS_COMMON_PATH", "P1"),
            ("MATERIAL_FEATURE", "P2"), ("NICE_TO_HAVE", "P3"), ("NON_PRODUCTION", "P4"),
        ):
            for existing in (None, "Feature"):
                with self.subTest(impact=impact, existing=existing):
                    self.client = FakeGitHub()
                    self.client.issue["type"] = {"name": existing} if existing else None
                    self.client.issue["labels"] = [{"name": "feature proposal"}]
                    result, evidence = self.assess(
                        issue_kind="FEATURE", impact=impact,
                        priority_reason="The reporter describes the requested capability and its impact.",
                    )
                    self.assertEqual(result["priority"], priority)
                    self.assertFalse(t.bug_type_applies(result, evidence))
                    with (
                        patch.dict(os.environ, {"TRIAGE_PROJECT_TOKEN": "fixture-token"}),
                        patch.object(t, "GitHub", return_value=self.project),
                    ):
                        plan = t.publish(self.client, result, evidence, MAPPING, True)
                    self.assertTrue(plan["published"])
                    self.assertFalse(any(path == "issues/100" for _, path, _ in self.client.writes))
                    self.assertEqual(self.project.mutations[-1][1]["option"], priority + "_id")
                    self.project = ProjectFake()

    def test_feature_priority_conflicts_and_incomplete_context_are_deferred(self):
        for kind, existing, truncated, reason, impact in (
            ("FEATURE", "Bug", False, "Requested enhancement.", "NICE_TO_HAVE"),
            ("FEATURE", "Task", False, "Requested enhancement.", "NICE_TO_HAVE"),
            ("FEATURE", None, True, "Requested enhancement.", "NICE_TO_HAVE"),
            ("FEATURE", None, False, "None", "NICE_TO_HAVE"),
            ("OTHER", None, False, "Unclear request.", "NICE_TO_HAVE"),
            ("FEATURE", None, False, "Feature request.", "REGRESSION"),
            ("FEATURE", None, False, "Feature request.", "CRASH"),
            ("FEATURE", None, False, "Feature request.", "BROKEN_FUNCTIONALITY"),
            ("BUG", None, False, "Bug report.", "MATERIAL_FEATURE"),
            ("FEATURE", None, False, "Feature request.", "NEEDS_VALIDATION"),
            ("FEATURE", None, True, "Reviewed non-production scope.", "NON_PRODUCTION"),
        ):
            with self.subTest(kind=kind, existing=existing, truncated=truncated, impact=impact):
                evidence = t.prepare(self.client, event(), MAPPING)
                evidence.update(existing_issue_type=existing, context_truncated=truncated)
                result = t.validate(agent_output(
                    evidence, issue_kind=kind, impact=impact, priority_reason=reason,
                ), evidence)
                self.assertIsNone(result["priority"])

    def test_bug_type_is_real_issue_type_not_a_bug_label_and_is_idempotent(self):
        self.client.issue["type"] = None
        self.client.issue["labels"] = [{"name": "needs-triage"}]
        for _ in range(2):
            result, evidence = self.assess()
            t.publish(self.client, result, evidence, MAPPING, True)
        writes = [w for w in self.client.writes if w[1] == "issues/100"]
        self.assertEqual(writes, [("PATCH", "issues/100", {"type": "Bug"})])
        self.assertEqual(self.client.issue["type"]["name"], "Bug")
        self.assertNotIn("bug", t.label_names(self.client.issue))

    def test_existing_type_and_non_bug_assessments_are_not_changed(self):
        for existing, kind in (("Task", "BUG"), ("Feature", "BUG"), ("Bug", "BUG"), (None, "FEATURE"), (None, "OTHER")):
            with self.subTest(existing=existing, kind=kind):
                self.client = FakeGitHub()
                self.client.issue["type"] = {"name": existing} if existing else None
                result, evidence = self.assess(issue_kind=kind)
                t.publish(self.client, result, evidence, MAPPING, True)
                self.assertFalse(any(path == "issues/100" for _, path, _ in self.client.writes))

    def test_preview_has_type_and_priority_plan_but_no_mutations(self):
        self.client.issue["type"] = None
        plan = self.publish(write=False)
        self.assertEqual(plan["issue_type"], "Bug")
        self.assertEqual(plan["project_priority"], "P2")
        self.assertFalse(plan["published"])
        self.assertEqual(self.client.writes, [])
        self.assertEqual(self.project.mutations, [])

    def test_unconfigured_projects_keep_assessment_but_allow_bug_type_and_normal_triage(self):
        self.client.issue["type"] = None
        result, evidence = self.assess(
            impact="CRASH",
            priority_reason="A reported crash on the common app-activation hot path causes severe mainstream workflow failure.",
        )
        plan = t.publish(self.client, result, evidence, MAPPING, True)
        self.assertEqual(plan["project_priority"], "P0")
        self.assertFalse(plan["project_priority_enabled"])
        self.assertEqual(self.client.issue["type"]["name"], "Bug")
        self.assertTrue(plan["published"])

    def test_existing_project_item_priority_is_set_verified_and_idempotent(self):
        plan = self.publish()
        self.assertEqual([name for name, _ in self.project.mutations], ["update"])
        self.assertEqual(self.project.mutations[0][1]["option"], "P2_id")
        self.assertIsNone(plan["project_priority_error"])
        self.assertTrue(plan["published"])
        self.publish()
        self.assertEqual(len(self.project.mutations), 1)

    def test_existing_priority_including_a_nonstandard_value_and_archive_are_preserved(self):
        for value, archived in (
            ("P0", False), ("P2", False), ("P3", False), ("P4", False), ("Custom", False),
            (None, True), (None, False),
        ):
            with self.subTest(value=value, archived=archived):
                self.project = ProjectFake()
                self.project.item = {
                    "id": "existing", "isArchived": archived, "project": {"id": "project_id"},
                    "fieldValueByName": {"name": value, "optionId": "human"} if value else None,
                }
                self.publish()
                self.assertEqual(len(self.project.mutations), int(value is None and not archived))
                self.assertFalse(any(name == "add" for name, _ in self.project.mutations))

    def test_missing_project_membership_never_inserts_as_pat_owner(self):
        self.project.item = None
        self.client.issue["type"] = None
        plan = self.publish()
        self.assertTrue(plan["published"])
        self.assertIn("leave insertion to project automation", plan["project_priority_error"])
        self.assertEqual(self.project.mutations, [])
        self.assertEqual(self.client.issue["type"]["name"], "Bug")

    def test_project_configuration_or_access_failure_does_not_block_normal_triage(self):
        for mode in (
            "wrong_project", "closed", "wrong_option", "missing_P3", "missing_P4",
            "duplicate_P3", "renamed_P4", "access",
        ):
            with self.subTest(mode=mode):
                self.client = FakeGitHub()
                self.client.issue["type"] = None
                self.project = ProjectFake()
                if mode == "wrong_project":
                    self.project.title = "Other"
                elif mode == "closed":
                    self.project.closed = True
                elif mode == "wrong_option":
                    self.project.options[0]["name"] = "Urgent"
                elif mode.startswith("missing_"):
                    self.project.options = [
                        option for option in self.project.options if option["name"] != mode.removeprefix("missing_")
                    ]
                elif mode == "duplicate_P3":
                    self.project.options.append({"id": "duplicate", "name": "P3"})
                elif mode == "renamed_P4":
                    self.project.options[-1]["name"] = "P4 - Nice to fix"
                else:
                    self.project.graphql = lambda *_: (_ for _ in ()).throw(t.ProjectError("Forbidden"))
                plan = self.publish()
                self.assertTrue(plan["published"])
                self.assertFalse(plan["project_priority_enabled"])
                self.assertIsNotNone(plan["project_priority_error"])
                self.assertEqual(self.client.issue["type"]["name"], "Bug")
                self.assertTrue(any(path.endswith("/comments") for _, path, _ in self.client.writes))
                self.assertTrue(any(path.endswith("/labels") for _, path, _ in self.client.writes))
                self.assertEqual(self.project.mutations, [])

    def test_failed_project_mutation_is_not_retried_but_normal_triage_succeeds(self):
        self.client.issue["type"] = None
        self.project.fail_update = True
        plan = self.publish()
        self.assertTrue(plan["published"])
        self.assertEqual(plan["project_priority_error"], "Project update failed")
        self.assertEqual(self.client.issue["type"]["name"], "Bug")
        self.assertEqual([name for name, _ in self.project.mutations], ["update"])

    def test_human_type_change_during_label_write_prevents_metadata_overwrite(self):
        self.client.issue["type"] = None
        def change():
            if any(path.endswith("/labels") for _, path, _ in self.client.writes):
                self.client.issue["type"] = {"id": 2, "name": "Task"}
        self.client.after_write = change
        with self.assertRaises(t.TriageError):
            self.publish()
        self.assertFalse(any(path == "issues/100" for _, path, _ in self.client.writes))
        self.assertEqual(self.project.mutations, [])

    def test_feature_intake_and_truncated_context_cannot_set_bug_type(self):
        for feature, truncated in ((True, False), (False, True)):
            with self.subTest(feature=feature, truncated=truncated):
                self.client = FakeGitHub()
                self.client.issue["type"] = None
                if feature:
                    self.client.issue["labels"].append({"name": "feature proposal"})
                if truncated:
                    self.client.issue["body"] = "x" * (t.MAX_BODY + 1)
                result, evidence = self.assess()
                t.publish(self.client, result, evidence, MAPPING, True)
                self.assertFalse(any(path == "issues/100" for _, path, _ in self.client.writes))

    def test_project_memberships_are_paginated_and_duplicate_target_items_fail_closed(self):
        project = ProjectFake()
        original = project.graphql
        item = {
            "id": "later", "isArchived": False,
            "project": {"id": "project_id"}, "fieldValueByName": None,
        }
        def pages(query, variables):
            if "organization(" in query:
                return original(query, variables)
            more = variables["cursor"] is None
            return {"node": {
                "id": "I_example",
                "projectItems": {
                    "pageInfo": {"hasNextPage": more, "endCursor": "next" if more else None},
                    "nodes": [] if more else [item],
                },
            }}
        with patch.object(project, "graphql", side_effect=pages):
            self.assertEqual(t.project_priority_snapshot(project, "I_example")["item"]["id"], "later")
        def duplicates(query, variables):
            data = original(query, variables)
            if "organization(" not in query:
                data["node"]["projectItems"]["nodes"] = [item, item]
            return data
        with patch.object(project, "graphql", side_effect=duplicates):
            with self.assertRaisesRegex(t.TriageError, "Multiple WinUI project items"):
                t.project_priority_snapshot(project, "I_example")

    def test_graphql_errors_are_not_accepted_as_partial_success(self):
        client = t.GitHub("example/winui", "fixture-token")
        with patch.object(client, "request", return_value={"data": {"partial": True}, "errors": [{}]}):
            with self.assertRaises(t.TriageError):
                client.graphql("query { viewer { login } }", {})

    def test_expired_pat_is_isolated_before_and_after_preflight(self):
        for phase in ("preflight", "read", "write"):
            with self.subTest(phase=phase):
                self.client = FakeGitHub()
                self.client.issue["type"] = None
                self.project = ProjectFake()
                client = t.GitHub("example/winui", "expired-fixture-token")
                original = self.project.graphql
                calls = 0
                def expired(query, variables):
                    nonlocal calls
                    calls += 1
                    fails = (
                        phase == "preflight"
                        or phase == "read" and calls > 2
                        or phase == "write" and "updateProjectV2ItemFieldValue" in query
                    )
                    if fails:
                        if phase == "write":
                            self.project.mutations.append(("update", variables))
                        with patch.object(client, "request", side_effect=t.TriageError("GitHub POST failed (HTTP 401)")):
                            return client.graphql(query, variables)
                    return original(query, variables)
                self.project.graphql = expired
                plan = self.publish()
                self.assertTrue(plan["published"])
                self.assertIn("HTTP 401", plan["project_priority_error"])
                self.assertEqual(self.client.issue["type"]["name"], "Bug")
                self.assertEqual(len(self.project.mutations), int(phase == "write"))

    def test_issue_api_failure_still_fails_normal_triage(self):
        self.client.issue["type"] = None
        original = self.client.write
        def failed_type(method, path, payload):
            if path == "issues/100":
                raise t.TriageError("GitHub PATCH failed (HTTP 403)")
            return original(method, path, payload)
        self.client.write = failed_type
        with self.assertRaisesRegex(t.TriageError, "PATCH failed"):
            self.publish()
        self.assertEqual(self.project.mutations, [])

    def test_project_transport_failure_becomes_project_error(self):
        client = t.GitHub("example/winui", "fixture-token")
        with patch.object(client, "request", side_effect=t.TriageError("Expired credential")):
            with self.assertRaises(t.ProjectError):
                client.graphql("query { viewer { login } }", {})


if __name__ == "__main__":
    unittest.main()
