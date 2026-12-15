"""Deterministic suspect ranking for a failed staging validation run (WI-44).

The ranking only orders which PRs to probe first. A culprit is confirmed by ancestry (fails at
its commit, passes at its parent), never by this score. Zero-score PRs stay in the list so a
bisect still covers the whole window.

Input is the `culprit-input` document: {"run", "build_errors", "failures", "prs"}.
"""

import hashlib
import json
import re
from pathlib import PurePosixPath

METHOD = "deterministic-heuristics/v1"
LIMITS = {"prs": 500, "files": 3000, "failures": 5000, "build_errors": 5000, "frames": 200}
NOTICE = ("Ranking orders probes only; confirm a culprit by reproducing at its commit and not at its parent. "
          "Zero-score PRs stay in the list so a bisect still covers the whole window.")
WEIGHTS = {"build_file": 100, "build_directory": 20, "pr_test": 60, "area": 25, "test_tokens": 15,
           "stack_file": 50, "stack_symbol": 30}
SOURCE_SUFFIXES = r"cpp|cxx|cc|c|h|hpp|hxx|inl|cs|xaml|idl|ps1|py|vcxproj|props|targets|resw"
FILE_IN_TEXT = re.compile(rf"([A-Za-z0-9_.-]+\.(?:{SOURCE_SUFFIXES}))\b", re.I)
QUALIFIED = re.compile(r"((?:[A-Za-z_][A-Za-z0-9_]*::)+)[A-Za-z_~][A-Za-z0-9_]*")
# Tokens too common in WinUI paths and test names to attribute anything.
STOP = {"test", "tests", "testing", "winui", "microsoft", "xaml", "windows", "controls", "control", "core",
        "dxaml", "lib", "dev", "src", "source", "common", "method", "class", "partial", "header", "unit",
        "integration", "api", "apis", "base", "impl", "helpers", "helper", "inc", "include", "public", "private"}


class RankError(ValueError):
    pass


def _require(condition, message):
    if not condition:
        raise RankError(message)


def _strings(value, name, limit):
    _require(isinstance(value, list) and len(value) <= limit and all(isinstance(v, str) and v for v in value),
             f"{name} must be a list of at most {limit} non-empty strings.")


def frames(failure):
    stack = failure.get("stack", [])
    return stack.splitlines() if isinstance(stack, str) else stack


def validate(data):
    _require(isinstance(data, dict), "Validation input must be a JSON object.")
    _require(set(data) <= {"run", "build_errors", "failures", "prs"}, "Unknown validation input field.")
    prs, failures, errors = data.get("prs"), data.get("failures", []), data.get("build_errors", [])
    _require(isinstance(prs, list) and len(prs) <= LIMITS["prs"], "prs must list at most 500 PRs in merge order.")
    _require(isinstance(failures, list) and len(failures) <= LIMITS["failures"], "Too many failures.")
    _require(isinstance(errors, list) and len(errors) <= LIMITS["build_errors"], "Too many build errors.")
    seen = set()
    for pr in prs:
        _require(isinstance(pr, dict) and set(pr) <= {"pr", "sha", "title", "files", "tests", "areas", "author"}
                 and type(pr.get("pr")) is int and pr["pr"] > 0, "Each PR needs a positive integer pr and known fields.")
        _require(pr["pr"] not in seen, f"PR {pr['pr']} appears twice in the window.")
        seen.add(pr["pr"])
        _strings(pr.get("files"), f"PR {pr['pr']} files", LIMITS["files"])
        for key in ("tests", "areas"):
            _strings(pr.get(key, []), f"PR {pr['pr']} {key}", LIMITS["files"])
    for failure in failures:
        _require(isinstance(failure, dict) and set(failure) <= {"test", "area", "message", "stack"}
                 and isinstance(failure.get("test"), str) and failure["test"], "Each failure needs a test name.")
        _require(isinstance(failure.get("stack", []), (str, list)), f"Stack of {failure['test']} must be text or a list.")
        _strings([f for f in frames(failure) if f], f"Stack of {failure['test']}", LIMITS["frames"])
    for error in errors:
        _require(isinstance(error, dict) and set(error) <= {"file", "line", "code", "message"}
                 and isinstance(error.get("file"), str) and error["file"], "Each build error needs a file.")
    return data


def _norm(path):
    path = path.replace("\\", "/").casefold()
    while path.startswith("./"):
        path = path[2:]
    return path.lstrip("/")


def _words(text):
    words = re.sub(r"([a-z0-9])([A-Z])", r"\1 \2", re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1 \2", text))
    return {w for w in re.split(r"[^A-Za-z0-9]+", words.casefold()) if len(w) >= 4 and w not in STOP}


def _stems(files):
    """Changed-file stems, also without the WinUI _Partial and generated suffixes."""
    out = {}
    for path in files:
        stem = PurePosixPath(_norm(path)).stem
        for candidate in (stem, re.sub(r"_(partial|g|h)$", "", stem)):
            out.setdefault(candidate, path)
    return out


def _path_tokens(files):
    tokens = set()
    for path in files:
        for part in PurePosixPath(path.replace("\\", "/")).parts:
            tokens |= _words(PurePosixPath(part).stem)
    return tokens


def _build_file_match(error_path, files):
    error = _norm(error_path)
    for path in files:
        changed = _norm(path)
        if error == changed or error.endswith("/" + changed):
            return path
    if "/" not in error:  # A compiler message that names only the file.
        return next((path for path in files if PurePosixPath(_norm(path)).name == error), None)
    return None


def _declared_test(failed, declared):
    """Exact test, or a declared class/method prefix on whole name segments of a qualified test."""
    def dotted(name):
        return "." + name.replace("::", ".").casefold().strip(".") + "."
    return dotted(declared) in dotted(failed)


def _type_names(qualifier):
    owner = qualifier.rstrip(":").split("::")[-1]
    # Core types use a C prefix (CUIElement lives in UIElement.cpp).
    return [owner] + ([owner[1:]] if re.fullmatch(r"C[A-Z]\w+", owner) else [])


def score_pr(pr, data):
    files = pr["files"]
    reasons, score = [], 0

    def add(kind, reason):
        nonlocal score
        score += WEIGHTS[kind]
        reasons.append(reason)

    directories = {str(PurePosixPath(_norm(path)).parent) for path in files} - {"."}
    for error in data.get("build_errors", []):
        where = f"{error['file']}:{error['line']}" if type(error.get("line")) is int and error["line"] else error["file"]
        hit = _build_file_match(error["file"], files)
        error_directory = str(PurePosixPath(_norm(error["file"])).parent)
        if hit:
            add("build_file", f"build error in changed file {hit} ({where})")
        elif any(error_directory == d or error_directory.endswith("/" + d) for d in directories):
            add("build_directory", f"build error in a directory this PR changed ({where})")
    file_stems, tokens = _stems(files), _path_tokens(files)
    areas = {a.casefold() for a in pr.get("areas", [])}
    for failure in data.get("failures", []):
        test = failure["test"]
        declared = next((t for t in pr.get("tests", []) if _declared_test(test, t)), None)
        if declared:
            add("pr_test", f"failing test {test} is in this PR's change-specific tests ({declared})")
        if failure.get("area") and failure["area"].casefold() in areas:
            add("area", f"failing test {test} is in this PR's area {failure['area']}")
        parts = [p for p in re.split(r"[.:]+", test) if p]
        overlap = sorted(_words(parts[-2] if len(parts) > 1 else parts[0]) & tokens)
        if overlap:
            add("test_tokens", f"failing test {test} overlaps changed paths ({', '.join(overlap[:3])})")
        named = set()
        for frame in frames(failure):
            for name in FILE_IN_TEXT.findall(frame):
                hit = next((p for p in files if PurePosixPath(_norm(p)).name == name.casefold()), None)
                if hit and hit not in named:
                    named.add(hit)
                    add("stack_file", f"stack of {test} names changed file {hit}")
            for qualifier in QUALIFIED.findall(frame):
                for owner in _type_names(qualifier):
                    hit = file_stems.get(owner.casefold())
                    if hit and hit not in named:
                        named.add(hit)
                        add("stack_symbol", f"stack symbol {owner} of {test} matches changed file {hit}")
    return score, reasons


def rank(data):
    """Ranked suspects, highest score first; on a tie the later merge is probed first."""
    data = validate(data)
    scored = []
    for index, pr in enumerate(data["prs"]):
        score, reasons = score_pr(pr, data)
        scored.append((score, index, {"pr": pr["pr"], "score": score,
                                      "reasons": reasons or ["no deterministic signal; probe in merge order"]}))
    ranked = [item for _, _, item in sorted(scored, key=lambda row: (-row[0], -row[1]))]
    canonical = json.dumps(data, sort_keys=True, separators=(",", ":")).encode("utf-8")
    return {"status": "ranked" if ranked else "no-suspects", "method": METHOD, "ranked": ranked,
            "weights": WEIGHTS, "signals": {"prs": len(data["prs"]), "failures": len(data.get("failures", [])),
                                            "build_errors": len(data.get("build_errors", []))},
            "input_sha256": hashlib.sha256(canonical).hexdigest(), "notice": NOTICE}
