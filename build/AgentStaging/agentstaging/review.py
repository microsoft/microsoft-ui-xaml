"""Two-reviewer agent review verdicts for staging PRs (WI-24, WI-25b).

Primary and verifier are independent Cortex winui-pr-review runs. A finding in both runs is
confirmed; a blocker only the primary reported is disputed; a verifier-only finding is a miss.
"""

from datetime import timedelta
from difflib import SequenceMatcher
import re

from .models import CheckVerdict, Finding, ReviewRun

PRIMARY_CHECK = "winui-agent-review/primary"
VERIFIER_CHECK = "winui-agent-review/verifier"
REVIEW_CHECK = "winui-agent-review"
VERIFIER_TIMEOUT = timedelta(minutes=90)
LINE_TOLERANCE = 3
TITLE_SIMILARITY = 0.6

SEVERITY_ALIASES = {"critical": "P0", "high": "P1", "medium": "P2", "low": "P3"}
SEVERITIES = ("P0", "P1", "P2", "P3")


def _severity(value) -> str:
    text = str(value or "").strip()
    if text.upper() in SEVERITIES:
        return text.upper()
    return SEVERITY_ALIASES.get(text.lower(), "P2")


def _norm_path(path) -> str:
    return str(path or "").replace("\\", "/").lstrip("/")


def _line(value) -> int:
    try:
        return int(value)
    except (TypeError, ValueError):
        return 0


def normalize_review(raw: dict, role: str, head: str, base: str, policy_hash: str) -> ReviewRun:
    findings = []
    for index, item in enumerate(raw.get("findings") or []):
        if isinstance(item, dict) and isinstance(item.get("finding"), dict):
            item = item["finding"]
        if not isinstance(item, dict):
            continue
        anchor = item.get("anchor") or {}
        findings.append(Finding(
            id=str(item.get("id") or f"{role}-{index + 1}"),
            severity=_severity(item.get("severity")),
            title=str(item.get("title") or ""),
            path=_norm_path(anchor.get("path") or item.get("path")),
            line=_line(anchor.get("line") or item.get("line")),
        ).to_dict())
    complete = bool(raw.get("request_complete")) and bool(raw.get("operation_complete"))
    reason = "" if complete else f"run did not complete (status={raw.get('status')!r})"
    if complete and raw.get("clean") is False and not findings:
        complete, reason = False, "run reported not clean but returned no findings"
    return ReviewRun(
        role=role, headSha=head, baseSha=base, policyHash=policy_hash, complete=complete,
        findings=findings, coverageGaps=list(raw.get("coverage_gaps") or []),
        reason=reason, url=str(raw.get("url") or ""),
    )


def _blocking(policy: dict) -> set:
    configured = (policy.get("review") or {}).get("blockingSeverities") or ["critical", "high"]
    return {_severity(s) for s in configured}


def _tokens(title: str) -> str:
    return " ".join(re.findall(r"[a-z0-9]+", title.lower()))


def _same(a: dict, b: dict) -> bool:
    if a["path"] != b["path"]:
        return False
    if a["path"] and abs(a["line"] - b["line"]) > LINE_TOLERANCE:
        return False
    return SequenceMatcher(None, _tokens(a["title"]), _tokens(b["title"])).ratio() >= TITLE_SIMILARITY


def match_findings(primary: list, verifier: list):
    """Return (confirmed pairs, primary-only, verifier-only) with one-to-one greedy matching."""
    remaining = list(verifier)
    confirmed, primary_only = [], []
    for finding in primary:
        partner = next((v for v in remaining if _same(finding, v)), None)
        if partner is None:
            primary_only.append(finding)
        else:
            remaining.remove(partner)
            confirmed.append((finding, partner))
    return confirmed, primary_only, remaining


def _describe(finding: dict) -> str:
    where = f" ({finding['path']}:{finding['line']})" if finding.get("path") else ""
    return f"[{finding['severity']}] {finding['title']}{where}"


def _incomplete(name, run: ReviewRun) -> CheckVerdict:
    return CheckVerdict(name, "failure", "Review incomplete",
                        f"The {run.role} review did not complete: {run.reason or 'unknown'}. Re-run the review; "
                        "an incomplete run never signs off.", run.headSha)


def _standalone(name, run: ReviewRun, blocking: set) -> CheckVerdict:
    severities = {f["severity"] for f in run.findings}
    lines = "\n".join(f"- {_describe(f)}" for f in run.findings)
    if severities & blocking:
        return CheckVerdict(name, "failure", "Blocked by P0/P1 findings", lines, run.headSha)
    if "P2" in severities:
        return CheckVerdict(name, "action_required", "P2 findings need a fix or an answer", lines, run.headSha)
    return CheckVerdict(name, "success", "Signed off", lines or "No blocking findings.", run.headSha)


def decide(primary: ReviewRun, verifier, policy: dict, now, started_at):
    blocking = _blocking(policy)
    head = primary.headSha
    primary_check = _incomplete(PRIMARY_CHECK, primary) if not primary.complete else None

    if verifier is None:
        if primary_check is None:
            primary_check = _standalone(PRIMARY_CHECK, primary, blocking)
        if now - started_at >= VERIFIER_TIMEOUT:
            note = (f"Verifier has not reported after {int((now - started_at).total_seconds() // 60)} min "
                    "(timeout). The check stays pending; the pipeline owner is alerted.")
            return primary_check, CheckVerdict(VERIFIER_CHECK, "pending", "Verifier timed out", note, head)
        return primary_check, CheckVerdict(VERIFIER_CHECK, "pending", "Waiting for verifier",
                                           "The verifier review is running.", head)

    binding = (primary.headSha, primary.baseSha, primary.policyHash)
    if binding != (verifier.headSha, verifier.baseSha, verifier.policyHash):
        summary = (f"Primary bound to head/base/policy {binding}, verifier to "
                   f"{(verifier.headSha, verifier.baseSha, verifier.policyHash)}. Re-run both reviews.")
        return (CheckVerdict(PRIMARY_CHECK, "failure", "Review is stale", summary, head),
                CheckVerdict(VERIFIER_CHECK, "failure", "Review is stale", summary, verifier.headSha))

    verifier_check = _incomplete(VERIFIER_CHECK, verifier) if not verifier.complete else None
    if primary_check or verifier_check:
        primary_check = primary_check or _standalone(PRIMARY_CHECK, primary, blocking)
        verifier_check = verifier_check or _standalone(VERIFIER_CHECK, verifier, blocking)
        return primary_check, verifier_check

    confirmed, primary_only, misses = match_findings(primary.findings, verifier.findings)
    confirmed_blockers = [p for p, v in confirmed if p["severity"] in blocking or v["severity"] in blocking]
    disputed = [f for f in primary_only if f["severity"] in blocking]
    missed_blockers = [f for f in misses if f["severity"] in blocking]
    all_findings = primary.findings + verifier.findings
    has_p2 = any(f["severity"] == "P2" for f in all_findings)

    sections = []
    for label, items in (("Confirmed", [p for p, _ in confirmed]), ("Disputed (primary only)", disputed),
                         ("Primary only", [f for f in primary_only if f not in disputed]),
                         ("Missed by primary (verifier only)", misses)):
        if items:
            sections.append(f"**{label}**\n" + "\n".join(f"- {_describe(f)}" for f in items))
    summary = "\n\n".join(sections) or "No findings."

    if confirmed_blockers or missed_blockers:
        conclusion, title = "failure", "Blocked by confirmed or new P0/P1 findings"
    elif disputed:
        conclusion, title = "action_required", "Disputed blocker: fix and re-review, or /agent-review resolve"
    elif has_p2:
        conclusion, title = "action_required", "P2 findings need a fix or an answer"
    else:
        conclusion, title = "success", "Signed off by primary and verifier"
    return (CheckVerdict(PRIMARY_CHECK, conclusion, title, summary, head),
            CheckVerdict(VERIFIER_CHECK, conclusion, title, summary, head))


def not_applicable(head, name: str = REVIEW_CHECK) -> CheckVerdict:
    return CheckVerdict(name, "success", "Not applicable",
                        "Agent review applies only to agent PRs into staging.", head)


def revert_only_verdict(diff_is_exact_inverse: bool, head, name: str = PRIMARY_CHECK) -> CheckVerdict:
    if diff_is_exact_inverse:
        return CheckVerdict(name, "success", "Revert-only: exact inverse",
                            "The diff is the exact inverse of the reverted commits.", head)
    return CheckVerdict(name, "failure", "Revert-only: not an exact inverse",
                        "The diff changes more than the reverted commits; it needs a full review.", head)
