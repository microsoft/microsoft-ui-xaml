"""Summarize bounded, data-only native coverage evidence. Does not publish comments."""
import argparse
import json
import os
from pathlib import Path
import re


def load_result(path, revision, base, head, run, pr):
    if path.stat().st_size > 64 * 1024:
        raise ValueError("Oversized result")
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    expected = dict(schema=1, revision=revision, base=base, head=head,
                    run=run, pr=pr, sha=base if revision == "base" else head)
    if any(data.get(key) != value for key, value in expected.items()):
        raise ValueError("Result identity does not match this PR run")
    if data.get("status") != "available":
        raise ValueError(f"{revision}: coverage unavailable; inspect diagnostics")
    for key in ("tests", "executable", "covered"):
        if type(data.get(key)) is not int or data[key] <= 0:
            raise ValueError("Missing or zero test/coverage counts")
    if data["covered"] > data["executable"]:
        raise ValueError("Invalid line counts")
    for key in ("image", "coverageTool", "flavor", "scope"):
        if not isinstance(data.get(key), str) or not data[key] or len(data[key]) > 500:
            raise ValueError("Missing comparison configuration")
    return data


def summarize(root, base, head, run, pr):
    if not all(re.fullmatch(r"[a-f0-9]{40}", sha) for sha in (base, head)):
        raise ValueError("Invalid pinned SHA")
    if not run.isdigit() or not pr.isdigit():
        raise ValueError("Invalid run/PR number")
    before, after = [
        load_result(root / f"native-coverage-{revision}" / "result.json",
                    revision, base, head, run, pr)
        for revision in ("base", "head")
    ]
    for key in ("image", "coverageTool", "flavor", "scope", "tests"):
        if before[key] != after[key]:
            raise ValueError(f"Comparison configuration differs: {key}")
    base_percent = 100 * before["covered"] / before["executable"]
    head_percent = 100 * after["covered"] / after["executable"]
    return (
        "## Native WinUI coverage proof\n\n"
        "Scope: AssociativeStorage production headers; existing isolated native unit tests. "
        "**Not full WinUI runtime or control-suite coverage.**\n\n"
        "| Revision | Exact SHA | Covered / executable | Coverage | Passed tests |\n"
        "|---|---|---:|---:|---:|\n"
        f"| Target | `{base}` | {before['covered']} / {before['executable']} | "
        f"{base_percent:.2f}% | {before['tests']} |\n"
        f"| Source | `{head}` | {after['covered']} / {after['executable']} | "
        f"{head_percent:.2f}% | {after['tests']} |\n\n"
        f"Movement: **{head_percent - base_percent:+.2f} percentage points**.\n\n"
        f"[Run and raw coverage/TAEF artifacts]"
        f"(https://github.com/microsoft/microsoft-ui-xaml/actions/runs/{run}).\n\n"
        "This read-only workflow writes an Actions summary, not an automatic PR comment. "
        "A trusted default-branch reporter is required for safe automatic PR publication.\n"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    args = parser.parse_args()
    try:
        report = summarize(args.root, os.environ["BASE_SHA"], os.environ["HEAD_SHA"],
                           os.environ["GITHUB_RUN_ID"], os.environ["PR_NUMBER"])
    except (OSError, KeyError, ValueError, TypeError) as error:
        report = "## Native WinUI coverage proof\n\n**Coverage unavailable.** " + str(error) + "\n"
        failed = True
    else:
        failed = False
    print(report)
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as summary:
        summary.write(report)
    raise SystemExit(1 if failed else 0)


if __name__ == "__main__":
    main()
