"""Validators and guards for the agentic staging branch infrastructure.

Stdlib only. Usage:
    python agent_staging_checks.py validate
    python agent_staging_checks.py guard --base origin/main [--head HEAD]
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

REPO = Path(__file__).resolve().parents[3]
POLICY_PATH = ".github/agent-staging/agent-review-policy.json"
OWNERS_PATH = ".github/agent-staging/pipeline-owners.json"
MANIFEST_PATH = "test/bvt/bvt-manifest.json"

STAGING_BRANCH = "staging/agentic_signoff"
ALLOWED_ARCHITECTURES = {"x64fre", "arm64fre"}
PRIORITIES = {"P0", "P1", "P2"}
MAX_BVT_TESTS = 50
TIME_RE = re.compile(r"^(?:[01]\d|2[0-3]):[0-5]\d$")

BVT_SCAN_ROOTS = ("controls", "dxaml/test", "test", "src")
BVT_SCAN_EXTENSIONS = (".cs", ".cpp", ".h")
NATIVE_BVT_RE = re.compile(r'TEST_METHOD_PROPERTY\(\s*L"BVT"\s*,\s*L"True"\s*\)', re.IGNORECASE)
MANAGED_BVT_RE = re.compile(r'\[\s*TestProperty\(\s*"BVT"\s*,\s*"True"\s*\)\s*\]', re.IGNORECASE)
NATIVE_METHOD_RE = re.compile(r"\bBEGIN_TEST_METHOD\s*\(\s*(\w+)\s*\)")
NATIVE_END_RE = re.compile(r"\bEND_TEST_METHOD\s*\(")
MANAGED_METHOD_RE = re.compile(r"\bvoid\s+(\w+)\s*\(")


def glob_to_regex(pattern):
    """Translate a repo-relative glob ('*' within a segment, '**' across segments)."""
    out, i = [], 0
    while i < len(pattern):
        if pattern.startswith("**/", i):
            out.append("(?:.*/)?")
            i += 3
        elif pattern.startswith("**", i):
            out.append(".*")
            i += 2
        elif pattern[i] == "*":
            out.append("[^/]*")
            i += 1
        elif pattern[i] == "?":
            out.append("[^/]")
            i += 1
        else:
            out.append(re.escape(pattern[i]))
            i += 1
    return re.compile("^" + "".join(out) + "$")


def matches_any(path, globs):
    return any(glob_to_regex(g).match(path) for g in globs)


def _require_str_list(obj, key, errors, prefix, min_len=1):
    value = obj.get(key)
    if not isinstance(value, list) or len(value) < min_len or not all(isinstance(v, str) and v for v in value):
        errors.append(f"{prefix}{key} must be a list of at least {min_len} non-empty strings")
        return []
    return value


def _require_positive_int(obj, key, errors, prefix):
    value = obj.get(key)
    if not isinstance(value, int) or isinstance(value, bool) or value <= 0:
        errors.append(f"{prefix}{key} must be a positive integer")


def validate_review_policy(policy):
    errors = []
    if policy.get("version") != 1:
        errors.append("version must be 1")
    if policy.get("stagingBranch") != STAGING_BRANCH:
        errors.append(f"stagingBranch must be '{STAGING_BRANCH}'")

    review = policy.get("review") or {}
    if not isinstance(review.get("workflow"), str) or not review.get("workflow"):
        errors.append("review.workflow must be set")
    runs = _require_str_list(review, "runs", errors, "review.", min_len=2)
    if runs and len(set(runs)) != len(runs):
        errors.append("review.runs must be distinct")
    if review.get("consensus") != "both-approve":
        errors.append("review.consensus must be 'both-approve'")
    _require_str_list(review, "blockingSeverities", errors, "review.")

    limits = policy.get("sizeLimits") or {}
    for key in ("maxChangedLines", "maxFiles"):
        _require_positive_int(limits, key, errors, "sizeLimits.")
    intake = policy.get("intake") or {}
    for key in ("maxMergesPerDay", "maxConcurrentReviewPairs"):
        _require_positive_int(intake, key, errors, "intake.")

    for key in ("protectedPipelineGlobs", "allowedNewPipelineGlobs"):
        _require_str_list(policy, key, errors, "")

    infra_only = policy.get("infrastructureOnly") or {}
    infra_globs = _require_str_list(infra_only, "infraGlobs", errors, "infrastructureOnly.")
    approved_globs = _require_str_list(infra_only, "approvedGlobs", errors, "infrastructureOnly.")
    # Approved files are themselves infrastructure; every protected pipeline path must count as infrastructure.
    for glob in approved_globs:
        if glob not in infra_globs and not matches_any(glob.replace("**", "x").replace("*", "x"), infra_globs):
            errors.append(f"infrastructureOnly.approvedGlobs: {glob!r} is not covered by infraGlobs")
    for glob in policy.get("protectedPipelineGlobs") or []:
        if isinstance(glob, str) and infra_globs and glob not in infra_globs:
            errors.append(f"infrastructureOnly.infraGlobs must include protectedPipelineGlobs entry {glob!r}")

    security = policy.get("securitySensitive") or {}
    for key in ("label", "signoffLabel"):
        if not isinstance(security.get(key), str) or not security.get(key):
            errors.append(f"securitySensitive.{key} must be set")
    _require_str_list(security, "globs", errors, "securitySensitive.")
    for pattern in _require_str_list(security, "textPatterns", errors, "securitySensitive."):
        try:
            re.compile(pattern)
        except re.error as exc:
            errors.append(f"securitySensitive.textPatterns: invalid regex {pattern!r}: {exc}")
    return errors


def validate_pipeline_owners(owners):
    errors = []
    if owners.get("version") != 1:
        errors.append("version must be 1")
    for key in ("group", "namedContact", "accountable", "timezone"):
        if not isinstance(owners.get(key), str) or not owners.get(key):
            errors.append(f"{key} must be a non-empty string")
    roles = owners.get("roles") or {}
    for key in ("pipelineOwner", "operator", "killSwitchOwner", "metricsOwner", "viewer"):
        if not isinstance(roles.get(key), str) or not roles.get(key):
            errors.append(f"roles.{key} must be a non-empty string")

    schedules = owners.get("schedules") or {}
    for key in ("syncFromMainIst", "promotionIst"):
        if not isinstance(schedules.get(key), str) or not TIME_RE.match(schedules[key]):
            errors.append(f"schedules.{key} must be HH:MM (24h)")
    interval = schedules.get("validationIntervalHours")
    if not isinstance(interval, int) or isinstance(interval, bool) or interval not in (1, 2, 3, 4, 6):
        errors.append("schedules.validationIntervalHours must be 1, 2, 3, 4 or 6")
    # Checks main requires; the Promotion Monitor merges through a ruleset bypass, so it enforces them itself.
    required_checks = _require_str_list(owners, "promotionRequiredChecks", errors, "")
    if len(set(required_checks)) != len(required_checks):
        errors.append("promotionRequiredChecks must be distinct")

    starts = []
    for index, entry in enumerate(owners.get("rotation", [])):
        if not isinstance(entry, dict) or not re.match(r"^\d{4}-\d{2}-\d{2}$", str(entry.get("start", ""))) \
                or not entry.get("owner"):
            errors.append(f"rotation[{index}] must have start (YYYY-MM-DD) and owner")
        else:
            starts.append(entry["start"])
    if len(set(starts)) != len(starts):
        errors.append("rotation start dates must be unique")

    failure = owners.get("failurePolicy") or {}
    for key in ("bvtAttempts", "consecutiveFailuresToStall"):
        _require_positive_int(failure, key, errors, "failurePolicy.")
    if failure.get("infraFailureAction") != "notify":
        errors.append("failurePolicy.infraFailureAction must be 'notify'")
    if not isinstance(failure.get("createAdoTaskOnFailure"), bool):
        errors.append("failurePolicy.createAdoTaskOnFailure must be true or false (false: Teams notifications only)")
    return errors


def validate_bvt_manifest(manifest):
    errors = []
    if manifest.get("version") != 1:
        errors.append("version must be 1")
    if manifest.get("maxTests") != MAX_BVT_TESTS:
        errors.append(f"maxTests must be {MAX_BVT_TESTS}")
    archs = manifest.get("architectures")
    if not isinstance(archs, list) or not archs:
        errors.append("architectures must be a non-empty list")
    else:
        for arch in archs:
            if arch not in ALLOWED_ARCHITECTURES:
                errors.append(f"architecture {arch!r} is not allowed (only {sorted(ALLOWED_ARCHITECTURES)})")

    tests = manifest.get("tests")
    if not isinstance(tests, list) or not tests:
        return errors + ["tests must be a non-empty list"]
    known = {t.get("name") for t in tests if isinstance(t, dict)}
    quarantined = set()
    for index, entry in enumerate(manifest.get("quarantine") or []):
        if not isinstance(entry, dict) or entry.get("name") not in known:
            errors.append(f"quarantine[{index}] must name a test in the manifest")
        elif not entry.get("reason") or not entry.get("since"):
            errors.append(f"quarantine[{index}] needs reason and since")
        elif entry["name"] in quarantined:
            errors.append(f"quarantine[{index}] duplicates {entry['name']}")
        else:
            quarantined.add(entry["name"])
    if len(tests) > MAX_BVT_TESTS:
        errors.append(f"BVT has {len(tests)} tests; the limit is {MAX_BVT_TESTS}")
    seen = set()
    for index, test in enumerate(tests):
        name = test.get("name") if isinstance(test, dict) else None
        if not isinstance(name, str) or "." not in name:
            errors.append(f"tests[{index}].name must be a fully qualified test name")
            continue
        if name in seen:
            errors.append(f"duplicate test {name}")
        seen.add(name)
        if test.get("priority") not in PRIORITIES:
            errors.append(f"tests[{index}].priority must be one of {sorted(PRIORITIES)}")
        if not isinstance(test.get("scenario"), str) or not test.get("scenario"):
            errors.append(f"tests[{index}].scenario must be set")
        source = test.get("source")
        if source is not None and (
            not isinstance(source, str) or not source or "\\" in source
            or source.startswith("/") or ":" in source or ".." in source.split("/")
        ):
            errors.append(f"tests[{index}].source must be null or a repo-relative path using '/'")
    return errors


def bvt_method_name(name):
    """Return the method name: the last segment of a '.' or '::' qualified test name."""
    return re.split(r"::|\.", name)[-1]


def find_bvt_methods(text, path):
    """Return the method name for each BVT=True property in a test source file (one entry per property)."""
    methods = []
    if path.endswith(".cs"):
        for match in MANAGED_BVT_RE.finditer(text):
            method = MANAGED_METHOD_RE.search(text, match.end())
            methods.append(method.group(1) if method else None)
    else:
        for match in NATIVE_BVT_RE.finditer(text):
            before = text[:match.start()]
            begins = list(NATIVE_METHOD_RE.finditer(before))
            if begins and not NATIVE_END_RE.search(before, begins[-1].end()):
                methods.append(begins[-1].group(1))
            else:
                methods.append(None)
    return methods


def _scan_bvt_files(repo_root):
    """Yield (repo-relative path, text) for every scanned source file that mentions BVT."""
    root = Path(repo_root)
    for scan_root in BVT_SCAN_ROOTS:
        base = root / scan_root
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if path.suffix.lower() not in BVT_SCAN_EXTENSIONS or not path.is_file():
                continue
            try:
                text = path.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            if "BVT" in text:
                yield path.relative_to(root).as_posix(), text


def check_bvt_sources(manifest, repo_root):
    """Cross-check the BVT manifest against the BVT=True properties in test sources."""
    errors = []
    expected = {}
    for index, test in enumerate(manifest.get("tests") or []):
        if not isinstance(test, dict) or not isinstance(test.get("name"), str):
            continue
        source = test.get("source")
        if not isinstance(source, str):
            continue
        key = (source, bvt_method_name(test["name"]))
        expected.setdefault(key, []).append(test["name"])

    tagged = {}
    for rel, text in _scan_bvt_files(repo_root):
        for method in find_bvt_methods(text, rel):
            tagged[(rel, method)] = tagged.get((rel, method), 0) + 1

    for (source, method), names in sorted(expected.items()):
        path = Path(repo_root) / source
        if not path.is_file():
            errors.append(f"{names[0]}: source file {source} does not exist")
            continue
        if (source, method) not in tagged:
            # The file may lie outside the scanned roots; check it directly.
            text = path.read_text(encoding="utf-8", errors="ignore")
            count = find_bvt_methods(text, source).count(method)
        else:
            count = tagged[(source, method)]
        if count < len(names):
            errors.append(f"{names[0]}: {source} has no BVT=True property on method {method}")

    for (rel, method), count in sorted(tagged.items(), key=lambda item: (item[0][0], item[0][1] or "")):
        if method is None:
            errors.append(f"{rel}: BVT=True property is not attached to a test method")
        elif count > len(expected.get((rel, method), [])):
            errors.append(f"{rel}: method {method} has BVT=True but is not in {MANIFEST_PATH}")
    return errors


DOC_GLOBS = ["docs/agent-staging/**/*.md", ".github/agent-staging/**/*.md", "build/AgentStaging/**/*.md",
             "test/bvt/**/*.md"]
DOC_RULES = [
    ("credential", re.compile(r"\b(ghp|gho|ghs|ghu|ghr)_[A-Za-z0-9]{16,}|github_pat_[A-Za-z0-9_]{16,}|AKIA[0-9A-Z]{16}"
                              r"|-----BEGIN [A-Z ]*PRIVATE KEY|AccountKey=|SharedAccessSignature|[?&]sig=[A-Za-z0-9%]{16,}"
                              r"|eyJ[A-Za-z0-9_-]{15,}\.[A-Za-z0-9_-]{15,}\.")),
    ("email address", re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+")),
    ("GUID (service connection, subscription or resource id)",
     re.compile(r"\b[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\b|\b[0-9a-f]{8}-…")),
    ("internal URL", re.compile(r"dev\.azure\.com/microsoft|[a-z0-9-]+\.visualstudio\.com|\btask\.ms/|portal\.azure\.com")),
    ("internal numeric id", re.compile(r"(?i)\b(definition|ruleset|variable group|group|queue|work item|deliverable|"
                                       r"build|pipeline|connection)\s*(id)?\s*[`(#]?\s*\d{4,}\b|\(\s*\d{5,}\s*[,)]")),
]


def scan_doc_text(text):
    """Return (line, kind, match) for content that must not be published in public docs."""
    findings = []
    for number, line in enumerate(text.splitlines(), 1):
        for kind, pattern in DOC_RULES:
            for match in pattern.finditer(line):
                value = match.group(0)
                if kind == "email address" and value.lower().endswith(("@example.com", "@users.noreply.github.com")):
                    continue
                findings.append((number, kind, value))
    return findings


def check_public_docs(repo_root):
    errors = []
    root = Path(repo_root)
    for path in sorted(root.rglob("*.md")):
        rel = path.relative_to(root).as_posix()
        if not matches_any(rel, DOC_GLOBS):
            continue
        for number, kind, value in scan_doc_text(path.read_text(encoding="utf-8")):
            errors.append(f"{rel}:{number}: {kind} must not be published ({value[:40]})")
    return errors


def parse_name_status(text):
    """Parse `git diff --name-status` output into (status, path) pairs.

    Renames and copies become a removal of the old path ('R') and an addition of the new path ('A').
    """
    changes = []
    for line in text.splitlines():
        if not line.strip():
            continue
        parts = line.split("\t")
        status = parts[0][:1]
        if status in ("R", "C") and len(parts) >= 3:
            if status == "R":
                changes.append(("R", parts[1]))
            changes.append(("A", parts[2]))
        else:
            changes.append((status, parts[-1]))
    return changes


def find_untouched_violations(changes, policy):
    """Return a message for each change that touches an existing (protected) pipeline file."""
    protected = policy["protectedPipelineGlobs"]
    allowed = policy["allowedNewPipelineGlobs"]
    violations = []
    for status, path in changes:
        path = path.replace("\\", "/")
        if matches_any(path, protected) and not matches_any(path, allowed):
            violations.append(
                f"{status} {path}: existing pipeline files must not be changed; "
                f"put staging infrastructure under {', '.join(allowed)}"
            )
    return violations


def _load(rel):
    return json.loads((REPO / rel).read_text(encoding="utf-8"))


def cmd_validate():
    failures = 0
    for rel, validator in (
        (POLICY_PATH, validate_review_policy),
        (OWNERS_PATH, validate_pipeline_owners),
        (MANIFEST_PATH, validate_bvt_manifest),
    ):
        try:
            errors = validator(_load(rel))
        except (OSError, json.JSONDecodeError) as exc:
            errors = [str(exc)]
        for error in errors:
            print(f"::error file={rel}::{error}")
        failures += len(errors)
        print(f"{rel}: {'OK' if not errors else f'{len(errors)} error(s)'}")

    try:
        errors = check_bvt_sources(_load(MANIFEST_PATH), REPO)
    except (OSError, json.JSONDecodeError) as exc:
        errors = [str(exc)]
    for error in errors:
        print(f"::error file={MANIFEST_PATH}::{error}")
    failures += len(errors)
    print(f"BVT source cross-check: {'OK' if not errors else f'{len(errors)} error(s)'}")

    errors = check_public_docs(REPO)
    for error in errors:
        print(f"::error::{error}")
    failures += len(errors)
    print(f"Public docs (no secrets, credentials, personal data or internal ids): {'OK' if not errors else f'{len(errors)} error(s)'}")
    return 1 if failures else 0


def cmd_guard(base, head):
    diff = subprocess.run(
        ["git", "diff", "--name-status", "-M", f"{base}...{head}"],
        cwd=REPO, check=True, capture_output=True, text=True,
    ).stdout
    violations = find_untouched_violations(parse_name_status(diff), _load(POLICY_PATH))
    for violation in violations:
        print(f"::error::{violation}")
    print(f"untouched-pipelines guard: {'OK' if not violations else f'{len(violations)} violation(s)'}")
    return 1 if violations else 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("validate", help="validate agent-staging config files")
    guard = sub.add_parser("guard", help="fail if existing pipeline files changed")
    guard.add_argument("--base", required=True)
    guard.add_argument("--head", default="HEAD")
    args = parser.parse_args(argv)
    if args.command == "validate":
        return cmd_validate()
    return cmd_guard(args.base, args.head)


if __name__ == "__main__":
    sys.exit(main())
