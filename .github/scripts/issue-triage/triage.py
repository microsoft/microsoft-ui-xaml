"""Prepare bounded evidence and independently validate/publish agentic issue triage."""

from __future__ import annotations

import hashlib
import json
import math
import os
from pathlib import Path
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

from find_duplicates import (
    CONTROL_CHARS,
    FORM_HEADING,
    HTML_COMMENT,
    Issue,
    MAX_BODY,
    MAX_SUGGESTIONS,
    retrieve_candidates,
    version_fields,
)

MARKER = "<!-- winui-ai-triage:canonical:v1 -->"
MAP_PATH = Path(__file__).with_name("area-team-map.json")
TEAM_PARENT_MAP_PATH = Path(__file__).with_name("team-parent-map.json")
PRIORITY_POLICY_PATH = Path(__file__).with_name("priority-policy.md")
MAX_RESPONSE_BYTES = 8 * 1024 * 1024
MAX_COMMENTS = 1000
MAX_AUTHOR_COMMENTS = 10
MAX_REPOSITORY_COMMENTS = 6
MAX_COMMENT_BODY = 2000
MAX_CONTEXT_BYTES = 1024 * 1024
MAX_PROMPT_BYTES = 2 * 1024 * 1024
CONTEXT_MARKER = "[WINUI_TRIAGE_CONTEXT]"
CONTEXT_START = "<untrusted-issue-evidence>"
CONTEXT_END = "</untrusted-issue-evidence>"
PROJECT_NUMBER = 1868


class TriageError(RuntimeError):
    pass


class ProjectError(TriageError):
    pass


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise TriageError("GitHub redirected a request; refusing to change repository scope")


class GitHub:
    def __init__(self, repository: str, token: str):
        if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository) or not token:
            raise TriageError("GITHUB_REPOSITORY and GITHUB_TOKEN are required")
        self.repository = repository
        self.token = token
        self.last_search = 0.0
        self.opener = urllib.request.build_opener(NoRedirect)

    def request(self, method: str, path: str, payload=None):
        request = urllib.request.Request(
            "https://api.github.com/" + path,
            method=method,
            data=json.dumps(payload).encode("utf-8") if payload is not None else None,
            headers={
                "Accept": "application/vnd.github+json",
                "Authorization": "Bearer " + self.token,
                "Content-Type": "application/json",
                "User-Agent": "winui-issue-triage",
                "X-GitHub-Api-Version": "2022-11-28",
            },
        )
        for attempt in range(4):
            if path.startswith("search/"):
                time.sleep(max(0, 2.2 - (time.monotonic() - self.last_search)))
                self.last_search = time.monotonic()
            try:
                with self.opener.open(request, timeout=30) as response:
                    body = response.read(MAX_RESPONSE_BYTES + 1)
                if len(body) > MAX_RESPONSE_BYTES:
                    raise TriageError("GitHub response exceeded the response-size limit")
                return json.loads(body)
            except urllib.error.HTTPError as error:
                limited = error.code == 429 or (
                    error.code == 403
                    and (
                        error.headers.get("Retry-After")
                        or error.headers.get("x-ratelimit-remaining") == "0"
                    )
                )
                if method != "GET" or attempt == 3 or not (limited or error.code in (502, 503)):
                    raise TriageError(f"GitHub {method} failed (HTTP {error.code})") from error
                delay = retry_delay(error.headers, attempt)
                print(f"GitHub rate limit/transient error ({error.code}); retrying in {delay:.0f}s")
                time.sleep(delay)
            except (urllib.error.URLError, TimeoutError) as error:
                raise TriageError(f"GitHub {method} could not complete") from error
        raise TriageError("GitHub request exhausted its retry budget")

    def repo_path(self, suffix: str) -> str:
        return f"repos/{self.repository}/{suffix}"

    def get(self, suffix: str):
        return self.request("GET", self.repo_path(suffix))

    def write(self, method: str, suffix: str, payload: dict):
        return self.request(method, self.repo_path(suffix), payload)

    def graphql(self, query: str, variables: dict) -> dict:
        try:
            response = self.request("POST", "graphql", {"query": query, "variables": variables})
        except TriageError as error:
            raise ProjectError(str(error)) from error
        if response.get("errors") or not isinstance(response.get("data"), dict):
            raise ProjectError("GitHub Projects GraphQL request failed; no automatic retry")
        return response["data"]

    def pages(self, suffix: str, max_pages: int = 10) -> list[dict]:
        result = []
        for page in range(1, max_pages + 1):
            items = self.get(f"{suffix}?per_page=100&page={page}")
            if not isinstance(items, list):
                raise TriageError("GitHub returned an invalid collection")
            result.extend(items)
            if len(items) < 100:
                return result
        raise TriageError(f"Pagination limit reached for {suffix}; manual triage is required")

    def search(self, query: str) -> list[dict]:
        params = urllib.parse.urlencode(
            {"q": f'repo:{self.repository} is:issue -label:"WinUI OSS" {query}', "per_page": 20}
        )
        response = self.request("GET", "search/issues?" + params)
        if response.get("incomplete_results") or not isinstance(response.get("items"), list):
            raise TriageError("GitHub issue search was incomplete; refusing partial evidence")
        return response["items"]


def retry_delay(headers, attempt: int) -> float:
    for value, absolute in (
        (headers.get("Retry-After"), False),
        (
            headers.get("x-ratelimit-reset")
            if headers.get("x-ratelimit-remaining") == "0"
            else None,
            True,
        ),
    ):
        if value is not None:
            try:
                delay = float(value) - (time.time() if absolute else 0) + 1
                if math.isfinite(delay):
                    return min(max(delay, 1), 75)
            except ValueError:
                continue
    return min(8 * 2**attempt, 75)


def issue_number(event: dict, repository: str) -> int:
    if event.get("repository", {}).get("full_name") != repository:
        raise TriageError("Event repository does not match GITHUB_REPOSITORY")
    if "issue" in event:
        if "pull_request" in event["issue"]:
            raise TriageError("Pull requests are not issue-triage targets")
        number = event["issue"].get("number")
    else:
        value = event.get("inputs", {}).get("issue_number", "")
        if not isinstance(value, str) or not re.fullmatch(r"[1-9][0-9]{0,8}", value):
            raise TriageError("workflow_dispatch requires a positive integer issue_number")
        number = int(value)
    if type(number) is not int or not 0 < number < 1_000_000_000:
        raise TriageError("Invalid issue number")
    return number


def label_names(issue: dict) -> set[str]:
    return {label["name"] for label in issue.get("labels", [])}


def eligible(issue: dict) -> bool:
    labels = label_names(issue)
    return (
        "pull_request" not in issue
        and issue["state"] == "open"
        and not issue.get("locked")
        and issue["user"].get("type") != "Bot"
        and "WinUI OSS" not in labels
        and not (issue.get("title") or "").lower().startswith("[winui oss]")
        and bool(labels & {"bug", "feature proposal", "needs-triage"})
    )


def issue_kind(issue: dict) -> str:
    """Return an intake hint; legacy reports may have no reliable type metadata."""
    labels = label_names(issue)
    if "feature proposal" in labels:
        return "FEATURE"
    if "bug" in labels:
        return "BUG"
    headings = {match.lower() for match in FORM_HEADING.findall(issue.get("body") or "")}
    if {"describe the bug", "steps to reproduce the bug"} <= headings:
        return "BUG"
    if {"summary", "rationale"} <= headings:
        return "FEATURE"
    return "OTHER"


def snapshot(client: GitHub, number: int) -> dict:
    issue = client.get(f"issues/{number}")
    if issue.get("number") != number or "pull_request" in issue:
        raise TriageError("GitHub returned an unexpected issue")
    if issue.get("comments", 0) >= MAX_COMMENTS:
        raise TriageError("Comment limit reached; manual triage is required")
    comments = client.pages(f"issues/{number}/comments")
    author_comments = [
        {"id": comment["id"], "body": comment.get("body") or ""}
        for comment in comments
        if comment["user"]["id"] == issue["user"]["id"]
        and comment["user"].get("type") != "Bot"
    ]
    repository_comments = [
        {
            "id": comment["id"], "body": comment.get("body") or "",
            "author": comment["user"]["login"],
            "association": comment["author_association"],
        }
        for comment in comments
        if comment["user"]["id"] != issue["user"]["id"]
        and comment["user"].get("type") != "Bot"
        and comment.get("author_association") in {"OWNER", "MEMBER", "COLLABORATOR"}
    ]
    content = {
        "number": number,
        "node_id": issue["node_id"],
        "title": issue.get("title") or "",
        "body": issue.get("body") or "",
        "labels": sorted(label_names(issue)),
        "issue_type": issue.get("type"),
        "priority_policy_sha256": hashlib.sha256(load_priority_policy()[0].encode("utf-8")).hexdigest(),
        "author_comments": author_comments,
        "repository_comments": repository_comments,
    }
    digest = hashlib.sha256(
        json.dumps(content, sort_keys=True, ensure_ascii=True).encode("utf-8")
    ).hexdigest()
    return {"issue": issue, "comments": comments, "content": content, "input_sha256": digest}


def evidence_text(value: str, limit: int) -> str:
    return CONTROL_CHARS.sub(" ", HTML_COMMENT.sub(" ", value))[:limit]


def validate_mapping(mapping: dict, catalog: dict) -> None:
    if not isinstance(mapping, dict) or not mapping:
        raise TriageError("Routing configuration must be a nonempty object")

    def check_team(team, area, nullable=False):
        if nullable and team is None:
            return
        if not isinstance(team, str) or not team.startswith("team-") or team not in catalog:
            raise TriageError(f"Routing configuration references an invalid or missing team for {area}")

    for area, entry in mapping.items():
        if not isinstance(area, str) or (
            area != "None" and (not area.startswith("area-") or area not in catalog)
        ):
            raise TriageError("Routing configuration references an invalid or missing area")
        required = {"team", "confidence", "match"}
        if not isinstance(entry, dict) or not required <= set(entry) <= required | {"note", "overrides"}:
            raise TriageError(f"Invalid routing entry for {area}")
        check_team(entry["team"], area, nullable=True)
        if entry["confidence"] not in ("high", "medium", "low"):
            raise TriageError(f"Invalid ownership confidence for {area}")
        terms = entry["match"]
        if (
            not isinstance(terms, list) or not 1 <= len(terms) <= 30
            or any(not isinstance(term, str) or not term.strip() or len(term) > 120 for term in terms)
        ):
            raise TriageError(f"Invalid match keywords for {area}")
        if "note" in entry:
            required_string(entry, "note", 700)
        overrides = entry.get("overrides", [])
        if not isinstance(overrides, list) or len(overrides) > 10:
            raise TriageError(f"Invalid conditional routes for {area}")
        if area == "None" and (entry["team"] is not None or not overrides):
            raise TriageError("Team-only routing requires explicit conditional rules and no default owner")
        seen = {"default"}
        for rule in overrides:
            if not isinstance(rule, dict) or set(rule) != {"id", "when", "team"}:
                raise TriageError(f"Invalid conditional route for {area}")
            rule_id = required_string(rule, "id", 64)
            if (
                rule_id != rule["id"]
                or not re.fullmatch(r"[a-z][a-z0-9-]*", rule_id)
                or rule_id in seen
            ):
                raise TriageError(f"Invalid or repeated routing rule ID for {area}")
            seen.add(rule_id)
            required_string(rule, "when", 400)
            check_team(rule["team"], area)


def team_ancestors(team: str | None, parents: dict) -> set[str]:
    ancestors = set()
    parent = parents.get(team)
    while parent is not None:
        if parent == team or parent in ancestors:
            raise TriageError("Team-parent configuration contains a cycle")
        ancestors.add(parent)
        parent = parents.get(parent)
    return ancestors


def validate_team_parents(parents: dict, catalog: dict) -> None:
    if not isinstance(parents, dict):
        raise TriageError("Team-parent configuration must be an object")
    for child, parent in parents.items():
        for label in (child, parent):
            if not isinstance(label, str) or not label.startswith("team-") or label not in catalog:
                raise TriageError("Team-parent configuration references an invalid or missing team")
    for child in parents:
        team_ancestors(child, parents)


def prepare(client: GitHub, event: dict, mapping: dict) -> dict:
    number = issue_number(event, client.repository)
    current = snapshot(client, number)
    issue = current["issue"]
    if not eligible(issue):
        return {"should_process": False, "reason": "Issue is closed, locked, or outside intake scope"}
    if "comment" in event and event["comment"]["user"]["id"] != issue["user"]["id"]:
        return {"should_process": False, "reason": "Only author follow-ups trigger re-triage"}

    catalog = {label["name"]: label.get("description") or "" for label in client.pages("labels")}
    areas = {name: description for name, description in catalog.items() if name.startswith("area-")}
    if not areas:
        raise TriageError("No existing area labels were found")
    validate_mapping(mapping, catalog)
    parents = read_json(str(TEAM_PARENT_MAP_PATH))
    validate_team_parents(parents, catalog)

    content = current["content"]
    author_comments = content["author_comments"]
    selected = {comment["id"]: comment for comment in author_comments[:5] + author_comments[-5:]}
    repository_comments = content["repository_comments"]
    selected_repository = {
        comment["id"]: comment for comment in repository_comments[:3] + repository_comments[-3:]
    }
    kind = issue_kind(issue)

    def search(query):
        return [
            item for item in client.search(query)
            if issue_kind(item) in (kind, "OTHER") or kind == "OTHER"
        ]

    candidates = retrieve_candidates(Issue(number, content["title"], content["body"]), search)
    result = {
        "should_process": True,
        "repository": client.repository,
        "number": number,
        "input_sha256": current["input_sha256"],
        "issue_kind": kind,
        "existing_issue_type": (issue.get("type") or {}).get("name"),
        "title": evidence_text(content["title"], 256),
        "body": evidence_text(content["body"], MAX_BODY),
        "author_followups": [
            {"id": comment["id"], "body": evidence_text(comment["body"], MAX_COMMENT_BODY)}
            for comment in selected.values()
        ],
        "repository_followups": [
            {**comment, "body": evidence_text(comment["body"], MAX_COMMENT_BODY)}
            for comment in selected_repository.values()
        ],
        "context_truncated": (
            len(content["body"]) > MAX_BODY
            or len(author_comments) > MAX_AUTHOR_COMMENTS
            or any(len(comment["body"]) > MAX_COMMENT_BODY for comment in selected.values())
            or len(repository_comments) > MAX_REPOSITORY_COMMENTS
            or any(len(comment["body"]) > MAX_COMMENT_BODY for comment in selected_repository.values())
        ),
        "existing_labels": content["labels"],
        "allowed_areas": areas,
        "area_guidance": mapping,
        "candidates": candidates,
    }
    # Private to the deterministic publisher; never accepted from agent output.
    result["_snapshot"] = current
    result["_catalog"] = catalog
    result["_team_parents"] = parents
    return result


def required_string(item: dict, name: str, limit: int) -> str:
    value = item.get(name)
    if not isinstance(value, str) or not value.strip() or len(value) > limit:
        raise TriageError(f"Invalid or oversized {name}")
    return value.strip()


def load_priority_policy() -> tuple[str, dict]:
    text = PRIORITY_POLICY_PATH.read_text(encoding="utf-8")
    if len(text.encode("utf-8")) > 16384:
        raise TriageError("Priority policy exceeded its size limit")
    rows = [
        [cell.strip() for cell in line.strip().strip("|").split("|")]
        for line in text.splitlines() if line.startswith("|")
    ]
    if (
        len(rows) < 3
        or rows[0] != ["Impact", "Issue kinds", "Report evidence",
                       "Without reported workaround", "With reported workaround"]
        or len(rows[1]) != 5 or any(not re.fullmatch(r"-{3,}", cell) for cell in rows[1])
    ):
        raise TriageError("Invalid priority policy table")
    rules = {}
    for row in rows[2:]:
        if len(row) != 5:
            raise TriageError("Invalid priority policy row")
        impact, kinds, reason, without, with_workaround = row
        kinds = {kind.strip() for kind in kinds.split(",")}
        if (
            not re.fullmatch(r"[A-Z][A-Z_]{0,39}", impact) or impact in rules
            or not kinds <= {"BUG", "FEATURE", "OTHER"} or not kinds or not reason
            or without not in {"P0", "P1", "P2", "P3", "P4", "None"}
            or with_workaround not in {"P0", "P1", "P2", "P3", "P4", "None"}
        ):
            raise TriageError("Invalid or duplicate priority policy rule")
        rules[impact] = {"kinds": kinds, "priorities": (without, with_workaround)}
    if "OTHER" not in rules or rules["OTHER"]["priorities"] != ("None", "None"):
        raise TriageError("Priority policy must defer OTHER impact")
    return text, rules


def assess_priority(item: dict, evidence: dict, result: dict) -> None:
    """Apply the trusted Markdown policy; no impact-specific rules live in code."""
    fields = {"impact", "workaround", "priority_reason"}
    result["priority"] = None
    result["priority_reason"] = "None"
    if not fields & set(item):
        result["normalization_notes"].append(
            "The older output has no priority assessment; project priority is unchanged."
        )
        return
    if not fields <= set(item):
        raise TriageError("Incomplete priority assessment")
    impact = required_string(item, "impact", 40)
    _, rules = load_priority_policy()
    if impact not in rules:
        raise TriageError("Invalid priority impact")
    if type(item["workaround"]) is not bool:
        raise TriageError("Invalid workaround assessment")
    reason = required_string(item, "priority_reason", 400)
    rule = rules[impact]
    priority = rule["priorities"][int(item["workaround"])]
    if priority == "None":
        return
    kind = result["issue_kind"]
    if (
        kind not in rule["kinds"]
        or evidence.get("existing_issue_type") not in (None, {"BUG": "Bug", "FEATURE": "Feature"}.get(kind))
        or kind == "BUG" and evidence["issue_kind"] == "FEATURE"
        or evidence["context_truncated"] or reason == "None"
    ):
        result["review_notes"].append(
            "Project priority needs a supported bug or feature assessment and complete context; priority is deferred."
        )
        return
    result["priority"] = priority
    result["priority_reason"] = reason


def routing_reason(item: dict) -> str:
    value = required_string(item, "routing_reason", 4096)
    if len(value) <= 400:
        return value
    shortened = value[:399].rsplit(" ", 1)[0].rstrip()
    return (shortened or value[:399]) + "…"


def validate(output: dict, evidence: dict) -> dict:
    items = output.get("items")
    if not isinstance(items, list) or len(items) != 1 or not isinstance(items[0], dict):
        raise TriageError("Expected exactly one structured triage output")
    item = items[0]
    required = {
        "type", "input_sha256", "summary", "area", "area_confidence", "issue_kind",
        "reproduction", "missing_information", "duplicate_candidates_json",
        "routing_rule", "routing_reason",
    }
    if (
        not required <= set(item) <= required | {
            "missing_information_kind", "uwp_specific", "uwp_reason",
            "impact", "workaround", "priority_reason",
        }
        or item["type"] != "publish_triage_summary"
    ):
        raise TriageError("Unexpected triage output schema or operation")
    if item["input_sha256"] != evidence["input_sha256"]:
        raise TriageError("Issue content, follow-ups, or labels changed; refusing stale output")
    result = {
        "summary": required_string(item, "summary", 700),
        "area": required_string(item, "area", 100),
        "area_confidence": item["area_confidence"],
        "issue_kind": item["issue_kind"],
        "reproduction": item["reproduction"],
        "missing_information": required_string(item, "missing_information", 700),
        "routing_rule": required_string(item, "routing_rule", 64),
        "routing_reason": routing_reason(item),
        "source_issue_kind": evidence["issue_kind"],
        "review_notes": [],
        "normalization_notes": [],
    }
    if result["issue_kind"] not in ("BUG", "FEATURE", "OTHER"):
        raise TriageError("Invalid content-based issue kind")
    assess_priority(item, evidence, result)
    if {"uwp_specific", "uwp_reason"} & set(item):
        if type(item.get("uwp_specific")) is not bool:
            raise TriageError("Invalid UWP-specific classification")
        result["uwp_specific"] = item["uwp_specific"]
        result["uwp_reason"] = required_string(item, "uwp_reason", 400)
    else:
        result["uwp_specific"] = False
        result["uwp_reason"] = "None"
        result["normalization_notes"].append(
            "The older output has no app-model assessment; app-model labels are unchanged."
        )
    if "missing_information_kind" in item:
        request_kind = required_string(item, "missing_information_kind", 32)
        if request_kind not in ("NONE", "REPRODUCTION", "ENVIRONMENT", "REQUEST_DETAILS"):
            raise TriageError("Invalid missing-information category")
    else:
        # Older workflow artifacts did not categorize requests. Do not infer
        # permission to apply needs-repro from their free-form prose.
        request_kind = "NONE" if result["missing_information"] == "None" else "UNSPECIFIED"
    result["missing_information_kind"] = request_kind
    if result["area_confidence"] not in ("HIGH", "MEDIUM", "LOW", "NONE"):
        raise TriageError("Invalid area confidence")
    if result["area"] == "None":
        if result["area_confidence"] != "NONE" and result["routing_rule"] == "default":
            raise TriageError("An unknown area must have NONE confidence")
    elif result["area"] not in evidence["allowed_areas"] or result["area_confidence"] == "NONE":
        raise TriageError("Area is not an existing allowlisted label")
    if result["routing_rule"] != "default":
        entry = evidence["area_guidance"].get(result["area"], {})
        rules = {rule["id"] for rule in entry.get("overrides", [])}
        if result["routing_rule"] not in rules:
            requested_rule = result["routing_rule"]
            owners = {
                rule["team"]
                for route in evidence["area_guidance"].values()
                for rule in route.get("overrides", [])
                if rule["id"] == requested_rule
            }
            default_owner = entry.get("team")
            if entry.get("overrides") or default_owner is None or owners != {default_owner}:
                raise TriageError("Routing rule is not configured for the selected area")
            result["original_routing_rule"] = requested_rule
            result["routing_rule"] = "default"
            result["normalization_notes"].append(
                "The suggested rule belongs to another area. This area's unconditional "
                "default has the same owner, so the configured default is used."
            )
        if result["routing_rule"] != "default" and result["routing_reason"] == "None":
            raise TriageError("Conditional routing requires evidence for the selected rule")
    if result["reproduction"] not in ("SUFFICIENT", "INSUFFICIENT", "NOT_APPLICABLE"):
        raise TriageError("Invalid reproduction classification")
    if result["area_confidence"] == "HIGH" and result["routing_reason"] == "None":
        result["area_confidence"] = "MEDIUM"
        result["review_notes"].append(
            "The area suggestion lacks supporting report evidence. HIGH confidence was "
            "reduced to MEDIUM; area and team routing need maintainer confirmation."
        )
    raw_duplicates = required_string(item, "duplicate_candidates_json", 6000)
    duplicates = json.loads(raw_duplicates)
    if not isinstance(duplicates, list) or len(duplicates) > MAX_SUGGESTIONS:
        raise TriageError("Too many duplicate suggestions or invalid duplicate array")
    allowed = {candidate["number"] for candidate in evidence["candidates"]}
    seen = set()
    for duplicate in duplicates:
        if not isinstance(duplicate, dict) or set(duplicate) != {"number", "reason", "confidence"}:
            raise TriageError("Invalid duplicate schema")
        number = duplicate["number"]
        if type(number) is not int or number not in allowed or number in seen:
            raise TriageError("Duplicate is repeated or outside the retrieved candidate set")
        if duplicate["confidence"] not in ("HIGH", "MEDIUM"):
            raise TriageError("Only HIGH-confidence duplicate suggestions may be published")
        required_string(duplicate, "reason", 400)
        seen.add(number)
    result["duplicates"] = [duplicate for duplicate in duplicates if duplicate["confidence"] == "HIGH"]
    if len(result["duplicates"]) != len(duplicates):
        result["normalization_notes"].append(
            "MEDIUM-confidence duplicate suggestions were omitted; "
            "only HIGH-confidence duplicate suggestions are published."
        )
    reconcile_assessment(result, evidence)
    return result


def reconcile_assessment(result: dict, evidence: dict) -> None:
    """Defer inconsistent reproduction actions without discarding valid triage."""
    notes = result["review_notes"]
    source_kind = evidence["issue_kind"]
    assessed_kind = result["issue_kind"]
    if source_kind != "OTHER" and assessed_kind != source_kind:
        notes.append(
            f"The content assessment is {assessed_kind}, while intake metadata indicates "
            f"{source_kind}. Existing issue-type labels are unchanged; a maintainer should "
            "confirm the category."
        )

    request_kind = result["missing_information_kind"]
    request = result["missing_information"]
    if request == "None":
        if request_kind not in ("NONE", "UNSPECIFIED"):
            notes.append("An information category was supplied without a specific request; no request is invented.")
        request_kind = "NONE"
    elif request_kind == "NONE":
        request_kind = "UNSPECIFIED"
        notes.append("The information request has no consistent category; reproduction labeling is deferred.")
    result["missing_information_kind"] = request_kind

    # A model assessment never removes a feature label or turns a feature intake
    # into an automatic bug-reproduction request.
    reproduction_applies = assessed_kind == "BUG" and source_kind != "FEATURE"
    reported_reproduction = result["reproduction"]
    if not reproduction_applies:
        if reported_reproduction != "NOT_APPLICABLE":
            result["reported_reproduction"] = reported_reproduction
            result["reproduction"] = "NOT_APPLICABLE"
            notes.append(
                "A bug-reproduction rating was returned for a non-bug or feature intake. "
                "It is treated as not applicable; no automatic needs-repro label is proposed."
            )
        if request_kind == "REPRODUCTION" or (
            reported_reproduction == "INSUFFICIENT" and request_kind == "UNSPECIFIED"
        ):
            result["deferred_information_request"] = request
            result["missing_information"] = "None"
            result["missing_information_kind"] = "NONE"
            notes.append("The reproduction-specific request is deferred until a maintainer confirms the issue category.")
    elif reported_reproduction == "NOT_APPLICABLE":
        notes.append(
            "The report was assessed as a bug but reproduction was marked not applicable. "
            "A maintainer should confirm applicability; no repro request is invented."
        )

    if reproduction_applies and reported_reproduction == "INSUFFICIENT":
        if request == "None":
            notes.append(
                "Reproduction was marked insufficient without an actionable information "
                "request. No automatic needs-repro label is proposed; maintainer review is needed."
            )
        elif request_kind != "REPRODUCTION":
            notes.append(
                "The request is not identified as missing reproduction details. Environment "
                "or general clarification alone does not justify a needs-repro label."
            )
    elif reproduction_applies and request_kind == "REPRODUCTION":
        result["deferred_information_request"] = request
        result["missing_information"] = "None"
        result["missing_information_kind"] = "NONE"
        notes.append("The reproduction request conflicts with the completeness assessment and is deferred for review.")

    result["needs_repro"] = (
        reproduction_applies
        and result["reproduction"] == "INSUFFICIENT"
        and result["missing_information"] != "None"
        and result["missing_information_kind"] == "REPRODUCTION"
        and not evidence["context_truncated"]
    )
    result["add_uwp"] = False
    if result["uwp_specific"]:
        if assessed_kind != "BUG" or source_kind == "FEATURE":
            notes.append("Automatic appModel-UWP labeling applies only to bugs, not feature or other assessments.")
        elif result["uwp_reason"] == "None":
            notes.append("The UWP-specific assessment lacks supporting report evidence; app-model labeling is deferred.")
        elif evidence["context_truncated"]:
            notes.append("App-model labeling is deferred because the supplied context was truncated.")
        elif any(
            label.startswith("appModel-") and label != "appModel-UWP"
            for label in evidence["existing_labels"]
        ):
            notes.append("Existing app-model labels take precedence; the conflicting UWP-specific assessment needs review.")
        else:
            result["add_uwp"] = True


def route_team(mapping: dict, area: str, rule_id: str) -> str | None:
    entry = mapping.get(area, {})
    if rule_id == "default":
        return entry.get("team")
    for rule in entry.get("overrides", []):
        if rule["id"] == rule_id:
            return rule["team"]
    raise TriageError("Cannot resolve an unconfigured routing rule")


def routing_decision(result: dict, evidence: dict, mapping: dict) -> dict:
    parents = evidence["_team_parents"]
    existing = set(evidence["existing_labels"])
    areas = sorted(label for label in existing if label.startswith("area-"))
    teams = {label for label in existing if label.startswith("team-")}
    area_to_add = None
    team_to_add = None
    medium_team = False
    if not areas and result["area"] != "None" and result["area_confidence"] in ("HIGH", "MEDIUM"):
        area = result["area"]
        mapped_team = route_team(mapping, area, result["routing_rule"])
        compatible = not teams or not mapped_team or mapped_team in teams
        compatible |= teams <= team_ancestors(mapped_team, parents)
        if compatible:
            area_to_add = area
    effective_areas = areas or ([area_to_add] if area_to_add else [])
    effective_area = effective_areas[0] if len(effective_areas) == 1 else None
    entry = mapping.get(effective_area, {})
    if effective_area:
        candidate_team = None
        if result["area"] == effective_area and result["area_confidence"] in ("HIGH", "MEDIUM"):
            candidate_team = route_team(mapping, effective_area, result["routing_rule"])
        elif areas and not entry.get("overrides"):
            candidate_team = entry.get("team")
        # A conditional owner cannot be inferred from a different/uncertain area.
        if not teams or teams <= team_ancestors(candidate_team, parents):
            team_to_add = candidate_team
            # An existing area's unconditional default is confidence-independent.
            medium_team = (
                bool(team_to_add) and result["area_confidence"] == "MEDIUM"
                and not (areas and not entry.get("overrides"))
            )
    elif (
        not areas and result["area"] == "None"
        and result["area_confidence"] == "HIGH"
        and result["routing_rule"] != "default"
        and not evidence["context_truncated"]
    ):
        candidate_team = route_team(mapping, "None", result["routing_rule"])
        if not teams or teams <= team_ancestors(candidate_team, parents):
            team_to_add = candidate_team
    team_labels = teams | ({team_to_add} if team_to_add else set())
    for team in tuple(team_labels):
        team_labels.update(team_ancestors(team, parents))
    needs_triage = (
        not effective_areas
        or (bool(area_to_add) and result["area_confidence"] == "MEDIUM")
        or medium_team
        or (not teams and not team_to_add)
        or (bool(area_to_add or team_to_add) and entry.get("confidence") == "low")
    )
    return {
        "existing_areas": areas,
        "existing_teams": sorted(teams),
        "effective_area": effective_area,
        "area_to_add": area_to_add,
        "team_to_add": team_to_add,
        "team_labels": sorted(team_labels),
        "needs_triage": needs_triage,
    }


def planned_labels(result: dict, evidence: dict, mapping: dict) -> list[str]:
    decision = routing_decision(result, evidence, mapping)
    additions = set(decision["team_labels"]) - set(decision["existing_teams"])
    if decision["area_to_add"]:
        additions.add(decision["area_to_add"])
    if decision["needs_triage"] or result["review_notes"]:
        additions.add("needs-triage")
    if result["needs_repro"]:
        additions.add("needs-repro")
    if result["add_uwp"]:
        additions.add("appModel-UWP")
    if not additions <= set(evidence["_catalog"]):
        raise TriageError("A proposed label no longer exists")
    return sorted(additions - set(evidence["existing_labels"]))


def plain_text(value: str) -> str:
    value = CONTROL_CHARS.sub("", HTML_COMMENT.sub("", value))
    value = re.sub(r"https?://\S+", "[link omitted]", value)
    value = " ".join(value.split())
    value = value.replace("@", "@\u200b")
    value = re.sub(r"#(?=\d)", "#\u200b", value)
    value = value.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    return re.sub(r"([\\`*_\[\]|])", r"\\\1", value)


def render(result: dict, evidence: dict, mapping: dict) -> str:
    decision = routing_decision(result, evidence, mapping)
    lines = [
        MARKER, "",
        "Thank you for taking the time to file this issue and help improve WinUI.", "",
        "## \U0001f9ed Triage summary", "",
    ]
    if result["missing_information"] != "None":
        lines.extend([
            "### \U0001f64b For the issue author", "",
            "Please review the following:", "",
            "- **Needed:** " + plain_text(result["missing_information"]), "",
        ])

    lines.extend(["### \U0001f6e0\ufe0f For the WinUI team", ""])
    route_areas = decision["existing_areas"] or (
        [decision["area_to_add"]] if decision["area_to_add"] else []
    )
    route_teams = decision["team_labels"]
    kind_badges = {
        "BUG": "\U0001f41e Bug",
        "FEATURE": "\u2728 Feature proposal",
        "OTHER": "\U0001f4ac Question / other",
    }
    area_badge = ", ".join(f"`{label}`" for label in route_areas) or "Area needs review"
    team_badge = ", ".join(f"`{label}`" for label in route_teams) or "Team needs routing"
    badges = [
        f"**\U0001f9e9 {area_badge}**",
        f"**\U0001f465 {team_badge}**",
        "**" + kind_badges[result["issue_kind"]] + "**",
    ]
    package = version_fields(evidence["body"]).get("nuget package version", "")
    if package:
        short_package = package[:80] + ("..." if len(package) > 80 else "")
        badges.append("**\U0001f4e6 Package: " + plain_text(short_package) + "**")
    lines.extend([" \u00b7 ".join(badges), "", plain_text(result["summary"]), ""])

    details_tag = "<details open>" if result["review_notes"] or evidence["context_truncated"] else "<details>"
    lines.extend([details_tag, "<summary>\U0001f9ea Investigation details</summary>", ""])
    if result["reproduction"] == "NOT_APPLICABLE":
        reproduction = "\u2139\ufe0f Not applicable"
    elif result["reproduction"] == "SUFFICIENT":
        reproduction = "\u2705 Sufficient detail for initial investigation"
    elif result["needs_repro"]:
        reproduction = "\u26a0\ufe0f Needs more detail"
    else:
        reproduction = "\u26a0\ufe0f Needs maintainer review"
    lines.append("- **Reproduction:** " + reproduction)
    if evidence.get("existing_issue_type"):
        lines.append("- **Existing issue Type (preserved):** " + plain_text(evidence["existing_issue_type"]))
    elif bug_type_applies(result, evidence):
        lines.append("- **Issue Type plan:** Set the missing repository Type to `Bug`.")
    if result["priority"]:
        lines.append("- **WinUI project priority assessment:** `" + result["priority"] + "`. "
                     + plain_text(result["priority_reason"])
                     + " Existing project values take precedence; publication requires configured project access.")
    if result["add_uwp"]:
        lines.append("- **App model:** `appModel-UWP` (UWP-specific bug). "
                     + plain_text(result["uwp_reason"]))
    if package:
        lines.append("- **Package version (reported):** " + plain_text(package))
    if route_areas or route_teams:
        lines.append("- **Routing at assessment time (existing labels preserved):** "
                     + ", ".join(f"`{label}`" for label in route_areas + route_teams) + ".")
    if result["area"] != "None":
        area = result["area"]
        lines.append(f"- **Suggested area:** `{area}` ({result['area_confidence'].lower()} confidence).")
        if decision["existing_areas"] and area not in decision["existing_areas"]:
            lines.append("- Existing area labels take precedence over this suggestion.")
        if result["routing_rule"] != "default":
            lines.append(f"- **Conditional routing suggestion (`{result['routing_rule']}`):** "
                         + plain_text(result["routing_reason"]))
        elif result["routing_reason"] != "None":
            lines.append("- **Routing rationale:** " + plain_text(result["routing_reason"]))
    else:
        lines.append("- **Suggested area:** Unclear; existing area labels are unchanged.")
        if result["routing_rule"] != "default":
            lines.append(
                f"- **Team-only routing suggestion (`{result['routing_rule']}`, "
                f"{result['area_confidence'].lower()} confidence):** "
                + plain_text(result["routing_reason"])
            )
    if not route_teams:
        lines.append("- **Team:** No automatic team assignment; maintainer routing is needed.")
    if decision["needs_triage"] or result["review_notes"] or "needs-triage" in evidence["existing_labels"]:
        lines.append("- **Triage:** Maintainer review remains required (`needs-triage`).")
    for note in result["normalization_notes"]:
        lines.append("- **Routing adjustment:** " + plain_text(note))
    if evidence["context_truncated"]:
        lines.append("- **Context:** \u26a0\ufe0f Bounded excerpts were used. "
                     "No reproduction label is applied from incomplete context.")
    if result["review_notes"]:
        lines.extend(["", "### Assessment needs review", ""])
        lines.extend("- " + plain_text(note) for note in result["review_notes"])
    lines.extend(["", "</details>"])
    if result["duplicates"]:
        candidates = {item["number"]: item for item in evidence["candidates"]}
        lines.extend([
            "", "<details>",
            f"<summary>\U0001f50e Possible duplicates ({len(result['duplicates'])})</summary>", "",
        ])
        for duplicate in result["duplicates"]:
            candidate = candidates[duplicate["number"]]
            lines.append(
                f"- #{candidate['number']} ({candidate['state']}) - "
                + plain_text(duplicate["reason"]) + " **Confidence: high.**"
            )
        lines.extend([
            "",
            "_Suggestions only. A maintainer confirms duplicate relationships; "
            "a closed match may need further investigation._",
            "",
            "</details>",
        ])
    lines.extend([
        "",
        "_AI-assisted automated triage; WinUI maintainers make final decisions. "
        "Routing above is an assessment-time snapshot; later maintainer label changes take precedence. "
        "Existing labels are preserved; this workflow never closes issues automatically._",
    ])
    return "\n".join(lines)


def canonical_comment(comments: list[dict]):
    matches = [
        comment for comment in comments
        if comment["user"].get("login") == "github-actions[bot]"
        and comment["user"].get("type") == "Bot"
        and (comment.get("body") or "").startswith(MARKER + "\n")
    ]
    if len(matches) > 1:
        raise TriageError("Multiple canonical bot comments found; manual cleanup is required")
    return matches[0] if matches else None


def ensure_current(client: GitHub, evidence: dict) -> dict | None:
    current = snapshot(client, evidence["number"])
    if not eligible(current["issue"]):
        print("Issue is no longer eligible; no further writes will be made")
        return None
    if current["input_sha256"] != evidence["input_sha256"]:
        raise TriageError("Issue changed immediately before publication; refusing stale output")
    return current


def bug_type_applies(result: dict, evidence: dict) -> bool:
    return (
        result["issue_kind"] == "BUG" and evidence["issue_kind"] != "FEATURE"
        and not evidence["context_truncated"]
        and evidence.get("existing_issue_type") is None
    )


def project_priority_snapshot(client: GitHub, issue_id: str) -> dict:
    data = client.graphql("""
        query($number: Int!) {
          organization(login: "microsoft") {
            projectV2(number: $number) {
              id title closed
              fields(first: 100) {
                pageInfo { hasNextPage }
                nodes { ... on ProjectV2SingleSelectField { id name options { id name } } }
              }
            }
          }
        }
    """, {"number": PROJECT_NUMBER})
    project = (data.get("organization") or {}).get("projectV2")
    if not project or project["title"] != "WinUI" or project["closed"]:
        raise ProjectError("Expected the open microsoft WinUI project 1868")
    fields = project["fields"]
    if fields["pageInfo"]["hasNextPage"]:
        raise ProjectError("Project field pagination requires manual configuration")
    priority = [field for field in fields["nodes"] if field.get("name") == "Priority"]
    if len(priority) != 1:
        raise ProjectError("WinUI project must have one single-select Priority field")
    field = priority[0]
    options = {
        name: [o["id"] for o in field["options"] if o["name"] == name]
        for name in ("P0", "P1", "P2", "P3", "P4")
    }
    if any(len(ids) != 1 for ids in options.values()):
        raise ProjectError("WinUI Priority must have exact P0, P1, P2, P3 and P4 options")
    items = []
    cursor = None
    for _ in range(10):
        data = client.graphql("""
            query($issue: ID!, $cursor: String) {
              node(id: $issue) {
                ... on Issue {
                  id
                  projectItems(first: 100, after: $cursor, includeArchived: true) {
                    pageInfo { hasNextPage endCursor }
                    nodes {
                      id isArchived project { id }
                      fieldValueByName(name: "Priority") {
                        __typename
                        ... on ProjectV2ItemFieldSingleSelectValue { optionId name }
                      }
                    }
                  }
                }
              }
            }
        """, {"issue": issue_id, "cursor": cursor})
        node = data.get("node")
        if not node or node.get("id") != issue_id:
            raise ProjectError("Project query returned an unexpected issue")
        connection = node["projectItems"]
        items.extend(item for item in connection["nodes"] if item["project"]["id"] == project["id"])
        if not connection["pageInfo"]["hasNextPage"]:
            break
        cursor = connection["pageInfo"]["endCursor"]
        if not cursor:
            raise ProjectError("Invalid issue project pagination")
    else:
        raise ProjectError("Issue project pagination limit reached")
    if len(items) > 1:
        raise ProjectError("Multiple WinUI project items found; manual review required")
    return {
        "project_id": project["id"], "field_id": field["id"],
        "options": {name: ids[0] for name, ids in options.items()},
        "item": items[0] if items else None,
    }


def publish_metadata(client: GitHub, result: dict, evidence: dict, labels: list[str], project_client) -> str | None:
    expected = dict(evidence["_snapshot"]["content"])
    expected["labels"] = sorted(set(expected["labels"]) | set(labels))

    def fresh():
        current = snapshot(client, evidence["number"])
        if not eligible(current["issue"]):
            raise TriageError("Issue no longer eligible for metadata publication")
        if current["content"] != expected:
            raise TriageError("Issue changed before metadata publication; refusing stale output")
        return current["issue"]

    issue = fresh()
    if bug_type_applies(result, evidence):
        updated = client.write("PATCH", f"issues/{evidence['number']}", {"type": "Bug"})
        if (updated.get("type") or {}).get("name") != "Bug":
            raise TriageError("GitHub did not apply the Bug issue Type")
        expected["issue_type"] = updated["type"]
    if not result["priority"] or project_client is None:
        return None
    fresh()
    try:
        publish_project_priority(project_client, result, issue)
    except ProjectError as error:
        return str(error)
    return None


def publish_project_priority(project_client: GitHub, result: dict, issue: dict) -> None:
    project = project_priority_snapshot(project_client, issue["node_id"])
    item = project["item"]
    if item and (item["isArchived"] or item["fieldValueByName"] is not None):
        print("Existing or archived WinUI project priority is preserved")
        return
    if item is None:
        raise ProjectError("Issue is not in the WinUI project; leave insertion to project automation or a maintainer")
    updated = project_client.graphql("""
        mutation($project: ID!, $item: ID!, $field: ID!, $option: String!) {
          updateProjectV2ItemFieldValue(input: {
            projectId: $project, itemId: $item, fieldId: $field,
            value: {singleSelectOptionId: $option}
          }) { projectV2Item { id } }
        }
    """, {
        "project": project["project_id"], "item": item["id"], "field": project["field_id"],
        "option": project["options"][result["priority"]],
    })
    if updated["updateProjectV2ItemFieldValue"]["projectV2Item"]["id"] != item["id"]:
        raise ProjectError("Unexpected project priority mutation result")
    verified = project_priority_snapshot(project_client, issue["node_id"])["item"]
    if (
        not verified or verified["id"] != item["id"]
        or (verified["fieldValueByName"] or {}).get("optionId") != project["options"][result["priority"]]
    ):
        raise ProjectError("WinUI project priority could not be verified; inspect before retrying")


def publish(client: GitHub, result: dict, evidence: dict, mapping: dict, write: bool) -> dict:
    for note in result["normalization_notes"] + result["review_notes"]:
        print("::warning::" + plain_text(note))
    body = render(result, evidence, mapping)
    labels = planned_labels(result, evidence, mapping)
    project_token = os.environ.get("TRIAGE_PROJECT_TOKEN", "")
    project_client = GitHub(client.repository, project_token) if project_token and result["priority"] else None
    plan = {
        "comment": body, "add_labels": labels, "published": False,
        "issue_type": "Bug" if bug_type_applies(result, evidence) else None,
        "project_priority": result["priority"],
        "project_priority_enabled": project_client is not None,
        "project_priority_error": None,
    }
    if result["priority"] and project_client is None:
        print("::warning::WinUI project priority is assessment-only: TRIAGE_PROJECT_TOKEN is not configured.")
    if project_client is not None:
        try:
            project_priority_snapshot(project_client, evidence["_snapshot"]["issue"]["node_id"])
        except ProjectError as error:
            plan["project_priority_error"] = str(error)
            plan["project_priority_enabled"] = False
            project_client = None
            print("::warning::WinUI priority deferred; normal triage continues: " + plain_text(str(error)))
    summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary_path:
        with open(summary_path, "a", encoding="utf-8") as stream:
            stream.write(("## Publish plan\n\n" if write else "## Preview only - no issue writes\n\n"))
            stream.write(body + "\n\nLabels to add: " + ", ".join(labels) + "\n")
            stream.write(f"\nIssue Type plan: {plan['issue_type']}; WinUI priority assessment: {plan['project_priority']}\n")
            if plan["project_priority_error"]:
                stream.write("\nPriority deferred; normal triage continues: "
                             + plain_text(plan["project_priority_error"]) + "\n")
    if not write:
        print("Preview only: validated triage; no issue writes were made")
        return plan
    current = ensure_current(client, evidence)
    if current is None:
        return plan
    comment = canonical_comment(current["comments"])
    number = evidence["number"]
    if comment is None:
        client.write("POST", f"issues/{number}/comments", {"body": body})
    elif comment["body"] != body:
        client.write("PATCH", f"issues/comments/{comment['id']}", {"body": body})
    if labels:
        if ensure_current(client, evidence) is None:
            return plan
        client.write("POST", f"issues/{number}/labels", {"labels": labels})
    if plan["issue_type"] or (result["priority"] and project_client is not None):
        error = publish_metadata(client, result, evidence, labels, project_client)
        if error:
            plan["project_priority_error"] = error
            print("::warning::WinUI priority deferred or unverified; normal triage published: " + plain_text(error))
            if summary_path:
                with open(summary_path, "a", encoding="utf-8") as stream:
                    stream.write("\nPriority was not verified; inspect partial project writes before retrying: "
                                 + plain_text(error) + "\n")
    plan["published"] = True
    return plan


def read_json(path: str, limit: int = MAX_RESPONSE_BYTES):
    with open(path, "rb") as stream:
        raw = stream.read(limit + 1)
    if len(raw) > limit:
        raise TriageError("JSON input exceeded its size limit")
    return json.loads(raw.decode("utf-8-sig"))


def format_model_context(evidence: dict) -> str:
    """Serialize bounded public evidence for direct, post-template prompt delivery."""
    public = {key: value for key, value in evidence.items() if not key.startswith("_")}
    context = json.dumps(public, ensure_ascii=False, separators=(",", ":"))
    # Keep issue text from impersonating the surrounding prompt's data boundary.
    context = context.replace("&", "\\u0026").replace("<", "\\u003c").replace(">", "\\u003e") + "\n"
    if len(context.encode("utf-8")) > MAX_CONTEXT_BYTES:
        raise TriageError("Prepared evidence exceeded the model-context byte limit")
    return context


def attach_context(context_path: str, prompt_path: str) -> None:
    """Fill one trusted prompt slot after gh-aw finishes template processing."""
    evidence = read_json(context_path, MAX_CONTEXT_BYTES)
    if not isinstance(evidence, dict) or not isinstance(evidence.get("should_process"), bool):
        raise TriageError("Prepared evidence must contain a boolean should_process")
    context = format_model_context(evidence).rstrip("\n")
    destination = Path(prompt_path)
    with destination.open("rb") as stream:
        raw_prompt = stream.read(MAX_PROMPT_BYTES + 1)
    if len(raw_prompt) > MAX_PROMPT_BYTES:
        raise TriageError("Prompt exceeded its byte limit")
    prompt = raw_prompt.decode("utf-8")
    if CONTEXT_START in prompt or CONTEXT_END in prompt:
        raise TriageError("Rendered prompt already contains an evidence block")
    if prompt.count(CONTEXT_MARKER) != 1:
        raise TriageError("Expected exactly one prepared-evidence slot in the rendered prompt")
    block = CONTEXT_START + "\n" + context + "\n" + CONTEXT_END
    policy, _ = load_priority_policy()
    rendered = prompt.replace(CONTEXT_MARKER, policy + "\n\n" + block, 1)
    if len(rendered.encode("utf-8")) > MAX_PROMPT_BYTES:
        raise TriageError("Prompt with prepared evidence exceeded its byte limit")
    destination.write_text(rendered, encoding="utf-8", newline="")
    print("Attached bounded issue evidence directly to the rendered agent prompt")


def main() -> int:
    try:
        if len(sys.argv) != 4 or sys.argv[1] not in ("prepare", "publish", "attach-context"):
            raise TriageError(
                "Usage: triage.py prepare|publish EVENT_PATH CONTEXT_OR_AGENT_OUTPUT; "
                "triage.py attach-context CONTEXT_PATH PROMPT_PATH"
            )
        mode, event_path, output_path = sys.argv[1:]
        if mode == "attach-context":
            attach_context(event_path, output_path)
            return 0
        client = GitHub(os.environ.get("GITHUB_REPOSITORY", ""), os.environ.get("GITHUB_TOKEN", ""))
        event = read_json(event_path)
        mapping = read_json(str(MAP_PATH))
        evidence = prepare(client, event, mapping)
        if mode == "prepare":
            destination = Path(output_path)
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_text(format_model_context(evidence), encoding="utf-8", newline="\n")
            print(f"Prepared bounded evidence (should_process={evidence['should_process']})")
            return 0
        if not evidence["should_process"]:
            print(evidence["reason"] + "; no writes will be made")
            return 0
        result = validate(read_json(output_path, 32768), evidence)
        publish_value = os.environ.get("TRIAGE_PUBLISH", "false")
        if publish_value not in ("true", "false"):
            raise TriageError("TRIAGE_PUBLISH must be true or false")
        publish(client, result, evidence, mapping, write=publish_value == "true")
        return 0
    except (TriageError, KeyError, TypeError, ValueError, OSError) as error:
        print("::error::Issue triage failed: " + plain_text(str(error)), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
