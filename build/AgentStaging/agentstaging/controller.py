"""Staging pipeline controller: binary run result, failure ladder, stall (WI-46, WI-56, spec §19, §21)."""

from datetime import datetime

from . import classifier, lkg
from .models import (
    FAILURE_INFRA,
    PRODUCT_FAILURES,
    RESULT_PASS,
    PipelineState,
    ValidationRun,
    parse_iso,
)

DEFAULT_STALL_AT = 3


def _copy(state) -> PipelineState:
    data = state.to_dict() if isinstance(state, PipelineState) else dict(state)
    return PipelineState.from_dict(data)


def _as_run(run) -> ValidationRun:
    return run if isinstance(run, ValidationRun) else ValidationRun.from_dict(run)


def _policy(owners: dict) -> dict:
    return (owners or {}).get("failurePolicy", {}) or {}


def _pipeline_owner(owners: dict) -> str:
    owners = owners or {}
    return owners.get("roles", {}).get("pipelineOwner") or owners.get("group", "")


def _revert_approval_required(owners: dict) -> bool:
    policy = _policy(owners)
    if "revertApprovalRequired" in policy:
        return bool(policy["revertApprovalRequired"])
    return int((owners or {}).get("phase", 0)) < 3


def _run_time(run: ValidationRun):
    for value in (run.finishedAt, run.startedAt):
        if value:
            return parse_iso(value)
    return None


def on_run_finished(state: PipelineState, run: ValidationRun, owners: dict):
    """Return (new_state, actions) for one finished validation run."""
    run = _as_run(run)
    new = _copy(state)
    previous_failures = new.consecutiveFailures
    new.lastValidatedSha = run.sha
    new.lastRunId = run.runId
    new.lastResult = run.result
    owner = _pipeline_owner(owners)
    base = {"runId": run.runId, "sha": run.sha}
    actions = []

    if run.result == RESULT_PASS:
        new.consecutiveFailures = 0
        new.frozen = False
        new.frozenBy = ""
        ok, reasons = lkg.qualifies(run)
        if ok:
            new.lkgSha = run.sha
            new.lkgAt = run.finishedAt or run.startedAt
            at = _run_time(run)
            new.lkgTag = lkg.tag_name(at) if at else ""
            actions.append(dict(base, type="tag-lkg", tag=new.lkgTag))
        else:
            actions.append(dict(base, type="notify", stage="lkg-not-qualified", to=[owner], reasons=reasons))
        actions.append(dict(base, type="resolve-incidents"))
        if previous_failures > 0:
            actions.append(dict(base, type="notify", stage="recovered", to=[owner],
                                previousFailures=previous_failures))
        return new, actions

    failure_type = run.failureType or classifier.classify_run(run)
    new.consecutiveFailures += 1
    count = new.consecutiveFailures
    stall_at = int(_policy(owners).get("consecutiveFailuresToStall", DEFAULT_STALL_AT))
    # A run whose only failures await the LKG baseline does not stall staging: they may be pre-existing.
    stalling = count >= stall_at and run.baselinePending is not True
    task_enabled = _policy(owners).get("createAdoTaskOnFailure", True)
    failure = dict(base, failureType=failure_type, consecutiveFailures=count)

    if failure_type == FAILURE_INFRA:
        actions.append(dict(failure, type="notify", stage="infra", to=[owner]))
        if task_enabled:
            actions.append(dict(failure, type="create-ado-task", tags=["staging-break", "infra"],
                                assignee=owner))
    elif failure_type in PRODUCT_FAILURES:
        # Change tests failing without LKG evidence: the LKG probe decides pre-existing (no freeze) or regression.
        # By default staging holds intake meanwhile and is unfrozen if they turn out pre-existing.
        hold = run.baselinePending is not True or _policy(owners).get("holdWhileBaselinePending", True)
        if not new.frozen:
            if hold:
                new.frozen = True
                new.frozenBy = "baseline-hold" if run.baselinePending is True else "controller"
                actions.append(dict(failure, type="freeze"))
            actions.append(dict(failure, type="culprit-search", lkgSha=run.lkgSha))
            actions.append(dict(failure, type="notify", stage="failure", to=[owner]))
        elif not stalling and run.baselinePending is not True:
            # A run whose failures await the LKG baseline proposes no revert: they may be pre-existing.
            actions.append(dict(failure, type="revert", approvalRequired=_revert_approval_required(owners)))
            actions.append(dict(failure, type="notify", stage="revert", to=[owner]))
        if task_enabled:
            actions.append(dict(failure, type="create-ado-task", tags=["staging-break", "product"]))
    else:
        raise ValueError(f"unknown failure type {failure_type!r}")

    if stalling:
        new.stalled = True
        actions.append(dict(failure, type="disable-schedule"))
        actions.append(dict(failure, type="notify", stage="stalled", to=[owner]))
    return new, actions


def resume(state: PipelineState) -> PipelineState:
    new = _copy(state)
    new.stalled = False
    new.consecutiveFailures = 0
    return new


def set_kill_switch(state: PipelineState, on: bool, reason: str) -> PipelineState:
    new = _copy(state)
    new.killSwitch = bool(on)
    new.killSwitchReason = reason if on else ""
    return new


def should_run(state: PipelineState, head_sha: str, now: datetime, force: bool = False):
    state = _copy(state)
    if state.killSwitch:
        return False, f"kill switch on: {state.killSwitchReason}".rstrip(": ")
    if state.stalled:
        return False, "pipeline stalled; waiting for /staging resume"
    if not head_sha:
        return False, "no staging head"
    if head_sha == state.lastValidatedSha and not force:
        return False, f"head {head_sha} already validated"
    return True, "forced" if force and head_sha == state.lastValidatedSha else "new commits"
