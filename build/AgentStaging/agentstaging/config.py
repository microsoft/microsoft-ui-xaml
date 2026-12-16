"""Loads versioned configuration from the repository."""

import json
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]

POLICY_PATH = ".github/agent-staging/agent-review-policy.json"
OWNERS_PATH = ".github/agent-staging/pipeline-owners.json"
AREA_TESTS_PATH = ".github/agent-staging/area-tests.json"
AREA_OWNERS_PATH = ".github/area-owners.yml"
BVT_MANIFEST_PATH = "test/bvt/bvt-manifest.json"


def _read_json(rel, root=None):
    return json.loads(((root or REPO_ROOT) / rel).read_text(encoding="utf-8-sig"))


def load_policy(root=None) -> dict:
    return _read_json(POLICY_PATH, root)


def load_owners(root=None, now=None) -> dict:
    """Owners config with `currentPipelineOwner` resolved from the weekly IST rotation (WI-03)."""
    owners = _read_json(OWNERS_PATH, root)
    owner = current_pipeline_owner(owners, now)
    if owner:
        owners["currentPipelineOwner"] = owner
    return owners


def current_pipeline_owner(owners: dict, now=None) -> str:
    """Latest rotation entry whose `start` (IST date, YYYY-MM-DD) is on or before today in IST."""
    from datetime import datetime, timedelta, timezone

    now = now or datetime.now(timezone.utc)
    today = (now.astimezone(timezone.utc) + timedelta(hours=5, minutes=30)).strftime("%Y-%m-%d")
    entries = sorted((e for e in owners.get("rotation", []) if e.get("start", "") <= today), key=lambda e: e["start"])
    return entries[-1]["owner"] if entries else owners.get("namedContact", "")


def load_area_tests(root=None) -> dict:
    return _read_json(AREA_TESTS_PATH, root)


def load_bvt_manifest(root=None) -> dict:
    return _read_json(BVT_MANIFEST_PATH, root)


def load_area_owners(root=None) -> dict:
    """Parse .github/area-owners.yml (read-only; the file is owned by the area-reviewers tooling)."""
    try:
        import yaml  # PyYAML, pinned in build/AgentStaging/requirements.txt
    except ImportError:  # OneBranch network isolation can block pip; the file uses a simple subset
        from . import miniyaml as yaml

    text = ((root or REPO_ROOT) / AREA_OWNERS_PATH).read_text(encoding="utf-8")
    return yaml.safe_load(text)


def policy_hash(policy: dict) -> str:
    import hashlib

    return hashlib.sha256(json.dumps(policy, sort_keys=True).encode()).hexdigest()[:16]
