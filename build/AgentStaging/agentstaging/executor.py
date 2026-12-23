"""Executes the actions returned by the policy modules (the only module with side effects on GitHub,
ADO and Teams). Every action type emitted by controller, promotion, monitor and cli is handled here;
unknown types fail loudly so a new action can't be silently dropped.
"""

import json
import os

from . import LKG_POINTER_TAG, STAGING_BRANCH
from .models import LkgRecord, PipelineState, utc_iso

STATUS_MARKER = "<!-- agent-staging-status -->"


class UnknownActionError(Exception):
    pass


def _resolve_recipients(action, owners):
    names = list(action.get("to") or []) + list(action.get("recipients") or [])
    out = []
    for name in names:
        if name in ("pipeline-owner", "pipelineOwner"):
            out.append(owners.get("currentPipelineOwner") or owners.get("namedContact", ""))
        elif name:
            out.append(name)
    return sorted({n for n in out if n})


def describe(action):
    """Human-readable one-paragraph text for actions that carry no rendered body."""
    if action.get("body"):
        return action["body"]
    parts = [f"**{action.get('stage') or action.get('reason') or action['type']}**"]
    for key in ("runId", "sha", "failureType", "consecutiveFailures", "reason", "reasons", "pr", "buildId", "url"):
        if action.get(key) not in (None, "", []):
            parts.append(f"{key}: {action[key]}")
    return " | ".join(str(p) for p in parts)


class Executor:
    def __init__(self, dry_run, github=None, ado=None, teams=None, store=None, owners=None, now=None,
                 pipelines=None, log=print):
        self.dry_run = dry_run
        self.github = github
        self.ado = ado
        self.teams = teams
        self.store = store
        self.owners = owners or {}
        self.now = now
        self.pipelines = pipelines or {}
        self.log = log
        self.executed = []

    # ---------------------------------------------------------------- dispatch

    def run(self, actions):
        for action in actions or []:
            kind = action.get("type", "")
            handler = getattr(self, "_" + kind.replace("-", "_"), None)
            if handler is None:
                raise UnknownActionError(kind)
            if not self._candidate_is_live(action):
                continue
            self.executed.append(action)
            if self.dry_run and kind not in self.STATE_ONLY:
                self.log(f"[dry-run] {kind}: {json.dumps(action, sort_keys=True, default=str)}")
                continue
            handler(action)

    # Actions that only touch the state store still run in dry-run mode (the store is a scratch copy).
    STATE_ONLY = {"freeze", "disable-schedule", "pause-promotion", "update-promotion-record", "stop-monitoring",
                  "record-staging-escape", "recut-promotion", "requeue-when-main-green", "resolve-incidents",
                  "mark-lkgs-not-promotable", "record-validation-escalation"}

    def _candidate_is_live(self, action):
        """Actions bound to a promotion merge candidate run only if the PR still has that candidate."""
        candidate, pr = action.get("candidate"), action.get("pr")
        if not candidate or not pr or self.github is None:
            return True
        live = (self.github.get_pr(pr) or {}).get("merge_commit_sha")
        if live == candidate:
            return True
        self.log(f"skipping {action.get('type')} for PR {pr}: merge candidate moved from {candidate} to {live}")
        return False

    def _state(self, mutate):
        if self.store is not None:
            self.store.update("state", "pipeline", lambda v: mutate(PipelineState.from_dict(v)).to_dict(),
                              default=PipelineState().to_dict())

    def _promotion(self, pr, mutate):
        if self.store is None:
            return
        for key, stored in self.store.list("promotions"):
            if stored.value.get("pr") == pr:
                self.store.update("promotions", key, mutate)
                return

    # ---------------------------------------------------------------- notifications

    def _notify(self, action):
        recipients = _resolve_recipients(action, self.owners)
        text = describe(action)
        if recipients:
            text += "\n\ncc " + " ".join("@" + r.lstrip("@") for r in recipients)
        if self.teams is not None:
            card = action.get("card") or {
                "type": "AdaptiveCard", "version": "1.5",
                "body": [{"type": "TextBlock", "text": action.get("title") or "WinUI agentic staging",
                          "weight": "Bolder", "wrap": True},
                         {"type": "TextBlock", "text": text, "wrap": True}]}
            self.teams.post_card(card)
        if action.get("pr") and action.get("channel", "pr-comment") in ("pr-comment", None) and self.github:
            self.github.create_comment(action["pr"], text)

    def _remind_reviewers(self, action):
        self._promotion(action["pr"], lambda v: dict(v, reminded=True))
        if self.github:
            self.github.create_comment(action["pr"], f"Reminder: {action.get('reason', '')}. This promotion PR needs "
                                                     "2 approvals from the requested area experts.")

    def _escalate(self, action):
        self._promotion(action["pr"], lambda v: dict(v, escalated=True))
        self._notify(dict(action, title="Promotion PR escalation"))

    def _create_ado_task(self, action):
        from . import notify

        if (self.owners or {}).get("failurePolicy", {}).get("createAdoTaskOnFailure", True) is False:
            self.log(f"ADO tasks are off (failurePolicy.createAdoTaskOnFailure); Teams only for {action.get('incident') or action.get('key')}")
            return

        key = action.get("key") or action.get("incident") or f"run-{action.get('runId', '')}"
        existing = self.store.get("adotasks", key) if self.store else None
        # ADO needs a corporate identity; GitHub logins stay in the description via culprits/suspects.
        assignee = action.get("assignee") if "@" in str(action.get("assignee", "")) else os.environ.get("ADO_DEFAULT_ASSIGNEE", "")
        patch = action.get("patch") or notify.ado_task_payload(
            _task_incident(action), assignee, action.get("areaPath") or self._default_area(), action.get("tags", []))
        if action.get("title") and not action.get("patch"):
            patch = [dict(op, value=action["title"]) if op["path"] == "/fields/System.Title" else op for op in patch]
        if existing:
            self.ado.update_work_item(existing.value["id"], patch)
            return
        created = self.ado.create_work_item("Task", patch) or {}
        if self.store is not None and created.get("id"):
            self.store.create("adotasks", key, {"id": created["id"], "createdAt": utc_iso(self.now)})

    _create_or_update_ado_task = _create_ado_task

    def _default_area(self):
        from . import config
        return config.load_area_tests().get("defaultAdoAreaPath", "") or os.environ.get("ADO_AREA_PATH", "")

    def _update_status_comment(self, action):
        if not self.github or not action.get("pr"):
            return
        body = f"{STATUS_MARKER}\n**Promotion monitor** ({utc_iso(self.now)})\n\n{action.get('summary', '')}"
        self.github.upsert_marked_comment(action["pr"], STATUS_MARKER, body)

    # ---------------------------------------------------------------- staging pipeline

    def _tag_lkg(self, action):
        try:
            self.github.create_ref(f"refs/tags/{action['tag']}", action["sha"])
        except Exception:
            # A resumed Finish may have created the tag already; only a tag on another commit is an error.
            existing = (self.github.get_ref(f"tags/{action['tag']}") or {}).get("object", {}).get("sha")
            if existing != action["sha"]:
                raise
        try:
            self.github.update_ref(f"tags/{LKG_POINTER_TAG}", action["sha"], force=True)
        except Exception:  # first LKG: pointer tag does not exist yet
            self.github.create_ref(f"refs/tags/{LKG_POINTER_TAG}", action["sha"])

    def _freeze(self, action):
        self._state(lambda s: _set(s, frozen=True))
        self._set_variable({"name": "STAGING_FROZEN", "value": "true"})

    def _disable_schedule(self, action):
        self._state(lambda s: _set(s, stalled=True))
        self.log("##vso[task.logissue type=warning]Staging validation stalled; runs skip until /staging resume")

    def _set_variable(self, action):
        if self.github and not self.dry_run:
            self.github.set_actions_variable(action["name"], action["value"])

    def _resolve_incidents(self, action):
        from . import incidents

        if self.store is not None:
            incidents.reconcile(self.store, action.get("sha", ""), set(), self.now,
                                green_after=utc_iso(self.now))

    def _culprit_search(self, action):
        from . import incidents
        from .models import INCIDENT_CULPRIT_SEARCH, INCIDENT_OPEN

        incident = action.get("incident")
        if incident and self.store is not None:
            stored = self.store.get("incidents", incident)
            if stored and stored.value.get("state") == INCIDENT_OPEN:
                incidents.transition(self.store, incident, INCIDENT_CULPRIT_SEARCH, "controller", "culprit search", self.now)
        definition = self.pipelines.get("culprit")
        params = {k: str(v) for k, v in (("incidentId", action.get("incident")), ("promotionPr", action.get("pr")),
                                         ("lkgSha", action.get("lkgSha")), ("runId", action.get("runId"))) if v}
        if not incident:
            # WinUI-Staging-Culprit searches a staging incident's window and requires its id; a promotion failure has
            # no incident, so Azure would reject the run. Its ADO task and notifications carry the investigation.
            self.log(f"culprit search not queued without a staging incident: {params}")
        elif definition and self.ado:
            self._queue_once(definition, params, action)
        else:
            self.log(f"culprit search requested but no culprit pipeline configured: {params}")

    def _queue_once(self, definition, params, action):
        """Queue a staging pipeline for a recorded validation action at most once. The action's durable `actionKey`
        (run id and action index) goes in as the `actionKey` parameter, and every run queued since the action was
        recorded (`actionAt`) is checked for it, so a resumed action never queues twice while a new action always
        queues."""
        key, since = action.get("actionKey"), action.get("actionAt")
        if key and since:
            params = dict(params, actionKey=key)
            builds = self.ado.list_builds_since(definition, since)
            for build in builds if isinstance(builds, list) else []:
                if str((build.get("templateParameters") or {}).get("actionKey", "")) == key:
                    self.log(f"run {build.get('id')} of pipeline {definition} already serves action {key}")
                    return build
        return self.ado.queue_build(definition, STAGING_BRANCH, params)

    def _revert(self, action):
        from . import incidents
        from .models import INCIDENT_REVERT_PENDING

        incident = action.get("incident")
        if incident and self.store is not None:
            try:
                incidents.transition(self.store, incident, INCIDENT_REVERT_PENDING, "controller",
                                     "second consecutive failure", self.now)
            except ValueError as error:
                self.log(f"revert for {incident} not pending: {error}")
        if action.get("approvalRequired", True):
            self._notify(dict(action, stage="revert-approval-needed",
                              body=f"Staging is still red. A pipeline owner must approve the revert with "
                                   f"`/approve-revert {incident}` (incident {incident})."))
        elif self.ado and self.pipelines.get("revert"):
            self._queue_once(self.pipelines["revert"], {"incidentId": incident or ""}, action)

    # ---------------------------------------------------------------- promotion

    def _rerun_failed_jobs(self, action):
        due = action.get("notBefore", "") <= utc_iso(self.now)
        if not action.get("buildId") or not due:
            # Deferred (e.g. infra rerun after 1 h): the monitor runs it when due against the latest build.
            self._promotion(action.get("pr"), lambda v: dict(v, deferred=v.get("deferred", []) + [action]))
            return
        self.ado.retry_build_failed_jobs(action["buildId"])
        if action.get("pr") is not None:
            key = str(action["buildId"])
            self._promotion(action["pr"], lambda v: dict(v, reruns=dict(v.get("reruns") or {},
                                                                         **{key: (v.get("reruns") or {}).get(key, 0) + 1})))

    def _merge(self, action):
        # The merge is bound to the head SHA that was validated; GitHub rejects it if the head moved (WI-53).
        method = action.get("method", "merge")
        self.github.merge_pr(action["pr"], action.get("sha") or action["expectedHeadSha"], method)
        if self.store is not None and method == "squash":
            self.store.append("merges", {"pr": action["pr"], "sha": action.get("sha"), "at": utc_iso(self.now)},
                              utc_iso(self.now))

    def _update_branch(self, action):
        self.github.update_branch(action["pr"], action["sha"])

    def _request_pr_validation(self, action):
        # The PR pipeline requires an /azp run comment for in-repo PRs. The monitor retries if no run appears.
        self.github.create_comment(action["pr"], "/azp run")
        candidate, attempt, at = action.get("candidate", ""), int(action.get("attempt") or 1), utc_iso(self.now)
        self._promotion(action["pr"], lambda v: dict(v, validationRequestedFor=candidate, validationRequests=attempt,
                                                     validationRequestedAt=at))

    def _record_validation_escalation(self, action):
        self._promotion(action["pr"], lambda v: dict(v, validationEscalatedFor=action.get("candidate", "")))

    def _add_label(self, action):
        self.github.add_labels(action["pr"], [action["label"]] if "label" in action else action["labels"])

    _add_labels = _add_label

    def _close_pr(self, action):
        self.github.create_comment(action["pr"], f"Closing: {action.get('reason', '')}")
        self.github.close_pr(action["pr"])
        self._promotion(action["pr"], lambda v: dict(v, state="closed"))

    def _pause_promotion(self, action):
        self._state(lambda s: _set(s, promotionPaused=True))

    def _update_promotion_record(self, action):
        record = action.get("record") or {}
        build = action.get("failureKey") or action.get("buildId")
        self._promotion(action["pr"], lambda v: dict(v, promotion=record,
                                                     classified=v.get("classified", []) + [build]))
        if "attempts" in record:
            self._state(lambda s: _set(s, promotionAttempts=int(record["attempts"])))

    def _stop_monitoring(self, action):
        self._promotion(action["pr"], lambda v: dict(v, state="stopped", stopReason=action.get("reason", "")))

    def _record_staging_escape(self, action):
        if self.store is not None:
            self.store.append("escapes", {"pr": action.get("pr"), "at": utc_iso(self.now)}, utc_iso(self.now))

    def _recut_promotion(self, action):
        self._promotion(action.get("manifestDeltaFrom"), lambda v: dict(v, recutRequested=True))

    def _requeue_when_main_green(self, action):
        self._promotion(action["pr"], lambda v: dict(v, waitingForMain=True))

    def _mark_lkgs_not_promotable(self, action):
        if self.store is None:
            return
        start = action.get("fromLkgSha")
        reason = action.get("reason") or f"promotion PR #{action.get('pr')} failed (batch-caused)"
        records = sorted((LkgRecord.from_dict(s.value) for _, s in self.store.list("lkg")), key=lambda r: r.createdAt)
        marking = start is None
        for record in records:
            if record.sha == start:
                marking = True
            if marking:
                self.store.update("lkg", record.tag, lambda v: dict(v, promotable=False, notPromotableReason=reason))

    def _open_sync_pr(self, action):
        self.log(f"sync conflict PR for {action.get('branch')}")


def _task_incident(action):
    """Incident view of an action so notify.ado_task_payload can render tasks for any failure."""
    from .models import Incident

    kind = "promotion-break" if any("promotion" in str(t) for t in action.get("tags", [])) else "staging-break"
    return Incident(id=str(action.get("key") or action.get("incident") or f"run-{action.get('runId', '')}"),
                    kind=kind, state="open", openedAt="", runId=str(action.get("runId", "")),
                    sha=action.get("sha", ""), failureType=action.get("failureType", ""),
                    culprits=action.get("culprits", []), suspects=action.get("suspects", []),
                    promotionPr=action.get("pr"))

def _set(state, **changes):
    for key, value in changes.items():
        setattr(state, key, value)
    return state
