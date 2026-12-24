"""`area-expert-signoff` check for promotion PRs (WI-50, spec §7)."""

from pathlib import Path
import sys

from .models import CheckVerdict

_SCRIPTS = str(Path(__file__).resolve().parents[1] / "scripts")
if _SCRIPTS not in sys.path:
    sys.path.insert(0, _SCRIPTS)

from agent_staging_checks import glob_to_regex  # noqa: E402

CHECK_NAME = "area-expert-signoff"
REQUIRED_APPROVALS = 2


def _login(name):
    return str(name).lstrip("@").strip().lower()


def touched_areas(changed_files, area_owners):
    areas = []
    for area in area_owners.get("areas") or []:
        patterns = [glob_to_regex(p) for p in area.get("paths") or []]
        if any(rx.match(f.replace("\\", "/")) for f in changed_files for rx in patterns):
            areas.append(area)
    return areas


def area_expert_signoff(changed_files, area_owners, approvals, tier1_strict=True, author="gatekeeper",
                        is_promotion=True, head=""):
    if not is_promotion:
        return CheckVerdict(CHECK_NAME, "success", "Not applicable (not a promotion PR)", headSha=head)

    approvers = {_login(a) for a in approvals} - {_login(author)}
    areas = touched_areas(changed_files, area_owners)
    union = {_login(r) for a in areas for r in a.get("reviewers") or []}

    if union:
        counted = approvers & union
        scope = "area experts of " + ", ".join(a.get("id", a.get("name", "?")) for a in areas)
    else:
        counted = approvers
        scope = "No area matched the changed files; any approvers"

    missing_areas = []
    if tier1_strict:
        for a in areas:
            if str(a.get("tier", "")).startswith("Tier 1"):
                reviewers = {_login(r) for r in a.get("reviewers") or []}
                if not approvers & reviewers:
                    missing_areas.append(f"{a.get('id', '?')} ({a.get('name', '')})")

    problems = []
    if len(counted) < REQUIRED_APPROVALS:
        problems.append(f"{len(counted)}/{REQUIRED_APPROVALS} approvals from {scope}")
    if missing_areas:
        problems.append("Tier 1 areas without an approval: " + ", ".join(missing_areas))

    lines = [f"Scope: {scope}.", f"Counted approvals: {', '.join(sorted(counted)) or 'none'}."]
    if problems:
        return CheckVerdict(CHECK_NAME, "action_required", "Area expert approvals missing",
                            "\n".join(lines + problems), headSha=head)
    return CheckVerdict(CHECK_NAME, "success", f"{len(counted)} area expert approvals", "\n".join(lines),
                        headSha=head)
