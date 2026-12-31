"""Shared data contracts. Every record is a dataclass that round-trips through JSON.

Times are ISO-8601 UTC strings (see `utc_iso`). Callers pass `now` explicitly so the
policy code stays deterministic and testable.
"""

from dataclasses import asdict, dataclass, field, fields
from datetime import datetime, timezone
from typing import Optional


def utc_iso(value: datetime) -> str:
    return value.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def parse_iso(text: str) -> datetime:
    return datetime.strptime(text, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc)


class Record:
    """Mixin: JSON round-trip that ignores unknown keys (forward compatible)."""

    def to_dict(self) -> dict:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict):
        names = {f.name for f in fields(cls)}
        return cls(**{k: v for k, v in data.items() if k in names})


# Run result vocabulary (spec §19: binary run result).
RESULT_PASS = "pass"
RESULT_FAIL = "fail"

# Failure types (spec §19, §21). "product" covers build and test failures caused by code.
FAILURE_BUILD = "build"
FAILURE_TEST = "test"
FAILURE_INFRA = "infra"
PRODUCT_FAILURES = (FAILURE_BUILD, FAILURE_TEST)


@dataclass
class StagingCommit(Record):
    """One squash commit on staging; one agent PR (or revert/sync PR)."""
    sha: str
    pr: int
    title: str = ""
    author: str = ""            # GitHub login of the PR author (requesting engineer)
    owner: str = ""             # accountable PR owner (defaults to author)
    agent: str = ""
    model: str = ""
    files: list = field(default_factory=list)       # repo-relative paths
    dependsOn: list = field(default_factory=list)   # PR numbers declared with "Depends-On: #N"
    tests: list = field(default_factory=list)       # change-specific TAEF selectors
    labels: list = field(default_factory=list)
    mergedAt: str = ""
    kind: str = "agent"         # agent | revert | sync | fix
    # Sync merges only: files whose merged content matches neither parent (conflict resolutions or combined edits).
    resolvedFiles: list = field(default_factory=list)
    # Revert commits only: the shas named by "This reverts commit <sha>" lines in the commit message.
    reverts: list = field(default_factory=list)


@dataclass
class TestFailure(Record):
    test: str
    arch: str
    signature: str = ""         # normalized assert/exception/stack signature
    attempts: int = 0
    passes: int = 0
    message: str = ""


@dataclass
class LegResult(Record):
    build: str = ""             # pass | fail | skipped | ""
    bvt: str = ""
    changeTests: str = ""


@dataclass
class ValidationRun(Record):
    """Output of one WinUI-Staging-Validation run (the run-state JSON artifact)."""
    runId: str
    sha: str                    # staging head that was validated
    lkgSha: str                 # baseline LKG for the window
    result: str                 # pass | fail
    failureType: Optional[str] = None   # build | test | infra | None
    window: list = field(default_factory=list)      # StagingCommit dicts, oldest first
    legs: dict = field(default_factory=dict)        # arch -> LegResult dict
    failures: list = field(default_factory=list)    # TestFailure dicts
    buildErrors: list = field(default_factory=list) # {"arch","file","line","message"}
    infraReason: str = ""
    selectorsRun: list = field(default_factory=list)
    knownFailures: list = field(default_factory=list)   # change-test failures the LKG has (baseline.split)
    changeTestsRun: list = field(default_factory=list)  # reported names of the change tests that ran
    baselinePending: bool = False   # change tests failed that the LKG has no evidence for; its probe decides
    incompleteJobs: list = field(default_factory=list)  # test jobs that did not finish (canceled, abandoned)
    startedAt: str = ""
    finishedAt: str = ""
    url: str = ""


@dataclass
class LkgRecord(Record):
    sha: str
    tag: str
    runId: str
    createdAt: str
    prs: list = field(default_factory=list)
    artifacts: dict = field(default_factory=dict)   # arch -> artifact name/url
    invalidated: bool = False
    invalidatedReason: str = ""
    promotable: bool = True
    notPromotableReason: str = ""
    knownFailures: list = field(default_factory=list)   # {test, arch, signature, evidence, since}: fail here too


@dataclass
class PipelineState(Record):
    """Singleton controller state for the staging validation pipeline (spec §19)."""
    consecutiveFailures: int = 0
    frozen: bool = False            # intake limited to fix/revert PRs
    stalled: bool = False           # schedule disabled until /staging resume
    killSwitch: bool = False        # intake and automation stopped
    killSwitchReason: str = ""
    lastValidatedSha: str = ""
    lastRunId: str = ""
    lastResult: str = ""
    lkgSha: str = ""
    lkgTag: str = ""
    lkgAt: str = ""
    validationIntervalHours: int = 1
    promotionPaused: bool = False
    promotionAttempts: int = 0
    promotionStaleNotifiedOn: str = ""  # IST date of the last "no promotion for N working days" alert
    frozenBy: str = ""              # controller | baseline-hold | operator: only the LKG baseline lifts its own hold
    operatorUnfrozenAt: str = ""    # last /staging unfreeze; an automatic verdict never refreezes over it
    baselineLiftedRuns: list = field(default_factory=list)  # runs whose failure an LKG verdict no longer counts


# Incident states. Transitions are enforced by incidents.py.
INCIDENT_OPEN = "open"
INCIDENT_CULPRIT_SEARCH = "culprit-search"
INCIDENT_CULPRIT_CONFIRMED = "culprit-confirmed"
INCIDENT_UNCONFIRMED = "unconfirmed"
INCIDENT_REVERT_PENDING = "revert-pending"
INCIDENT_REVERTING = "reverting"
INCIDENT_RESOLVED = "resolved"
INCIDENT_SUPERSEDED = "superseded"


@dataclass
class Incident(Record):
    id: str
    kind: str                   # staging-break | infra | promotion-break
    state: str
    openedAt: str
    runId: str = ""
    sha: str = ""
    failureType: str = ""
    clusterKey: str = ""        # stage|arch|signature used to attach repeats
    suspects: list = field(default_factory=list)    # ranked PR numbers
    culprits: list = field(default_factory=list)    # confirmed PR numbers
    revertPlan: dict = field(default_factory=dict)
    adoTaskId: Optional[int] = None
    notifications: list = field(default_factory=list)  # dedupe keys already sent
    history: list = field(default_factory=list)        # {"at","from","to","by","reason"}
    resolvedAt: str = ""
    promotionPr: Optional[int] = None


@dataclass
class AuditEntry(Record):
    at: str
    actor: str                  # GitHub login or "gatekeeper"
    action: str                 # e.g. "staging.resume", "agent-review.override"
    target: str = ""            # PR number, incident id, sha ...
    reason: str = ""
    source: str = ""            # github-comment | dashboard | pipeline
    result: str = "ok"          # ok | denied | error
    details: dict = field(default_factory=dict)


@dataclass
class Finding(Record):
    """Normalized Cortex winui-pr-review finding."""
    id: str
    severity: str               # P0..P3
    title: str
    path: str = ""
    line: int = 0


@dataclass
class ReviewRun(Record):
    """Normalized result of one Cortex winui-pr-review run (primary or verifier)."""
    role: str                   # primary | verifier
    headSha: str
    baseSha: str
    policyHash: str
    complete: bool
    findings: list = field(default_factory=list)    # Finding dicts
    coverageGaps: list = field(default_factory=list)
    reason: str = ""
    url: str = ""


@dataclass
class CheckVerdict(Record):
    """GitHub check-run conclusion published by the Gatekeeper App."""
    name: str
    conclusion: str             # success | failure | action_required | neutral | pending
    title: str
    summary: str = ""
    headSha: str = ""
