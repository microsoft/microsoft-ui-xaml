"""Maps changed files to areas, change-specific TAEF selectors and ADO area paths (WI-28)."""

import importlib.util
from pathlib import Path
import re

_CHECKS_PATH = Path(__file__).resolve().parents[1] / "scripts" / "agent_staging_checks.py"
_spec = importlib.util.spec_from_file_location("agent_staging_checks", _CHECKS_PATH)
_checks = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_checks)
glob_to_regex = _checks.glob_to_regex


def _norm(path) -> str:
    return str(path or "").replace("\\", "/").lstrip("/")


def _areas(area_owners) -> list:
    if isinstance(area_owners, dict):
        return area_owners.get("areas") or []
    return list(area_owners or [])


def areas_for_files(files, area_owners) -> list:
    """Ids of every area with a glob matching any file (union, in area-owners.yml order)."""
    paths = [_norm(f) for f in files or []]
    result = []
    for area in _areas(area_owners):
        regexes = [glob_to_regex(g) for g in area.get("paths") or []]
        if any(r.match(p) for p in paths for r in regexes):
            result.append(area["id"])
    return result


def _control_rule_regex(pattern: str):
    head, _, tail = pattern.partition("{control}")
    return re.compile("^" + re.escape(head) + r"(?P<control>[^/]+)" + glob_to_regex(tail).pattern[1:])


def controls_for_files(files, area_tests) -> list:
    rule = (area_tests or {}).get("controlRule") or {}
    pattern = rule.get("pathPattern")
    if not pattern:
        return []
    regex = _control_rule_regex(pattern)
    excluded = {e.lower() for e in rule.get("exclude") or []}
    found = set()
    for f in files or []:
        m = regex.match(_norm(f))
        if m and m.group("control").lower() not in excluded:
            found.add(m.group("control"))
    return sorted(found)


def selectors_for_files(files, area_owners, area_tests) -> list:
    """Union of the matched areas' tests and the controlRule selectors, deduplicated and sorted."""
    area_tests = area_tests or {}
    configured = area_tests.get("areas") or {}
    selectors = set()
    for area_id in areas_for_files(files, area_owners):
        selectors.update((configured.get(area_id) or {}).get("tests") or [])
    templates = (area_tests.get("controlRule") or {}).get("selectors") or []
    for control in controls_for_files(files, area_tests):
        selectors.update(t.replace("{control}", control) for t in templates)
    return sorted(selectors)


def ado_area_path(areas, area_tests) -> str:
    """The first area's adoAreaPath, else defaultAdoAreaPath, else the ADO_AREA_PATH environment variable.

    Real ADO area paths are internal, so the public config leaves them empty and pipelines set ADO_AREA_PATH."""
    area_tests = area_tests or {}
    configured = area_tests.get("areas") or {}
    for area_id in areas or []:
        path = (configured.get(area_id) or {}).get("adoAreaPath")
        if path:
            return path
    import os

    return area_tests.get("defaultAdoAreaPath", "") or os.environ.get("ADO_AREA_PATH", "")
