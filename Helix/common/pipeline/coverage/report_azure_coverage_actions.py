# Copyright (c) Microsoft Corporation. Licensed under the MIT License.
"""Trusted GitHub reporter for coverage collected on prepared Azure client test agents."""

import os

from report_pr_coverage import ADO, GITHUB, Api, scan


def run():
    if (os.environ.get("GITHUB_REPOSITORY") != "microsoft/microsoft-ui-xaml"
            or os.environ.get("GITHUB_REF") != "refs/heads/main"
            or os.environ.get("GITHUB_EVENT_NAME") not in {"schedule", "workflow_dispatch"}):
        raise RuntimeError("Azure coverage reporting requires a trusted default-branch scheduled/manual workflow.")
    run_id, attempt = os.environ["GITHUB_RUN_ID"], os.environ["GITHUB_RUN_ATTEMPT"]
    if not run_id.isdigit() or not attempt.isdigit():
        raise ValueError("Invalid GitHub reporting run identity.")
    os.environ["COVERAGE_REPORTER_LOGIN"] = "github-actions[bot]"
    scan(Api(ADO, os.environ["AZURE_DEVOPS_TOKEN"]), Api(GITHUB, os.environ["GITHUB_TOKEN"]),
         int(os.environ["COVERAGE_DEFINITION_ID"]), float(os.environ["COVERAGE_TOLERANCE_PP"]),
         os.environ["COVERAGE_REPORT_DIR"],
         f"https://github.com/microsoft/microsoft-ui-xaml/actions/runs/{run_id}/attempts/{attempt}")


if __name__ == "__main__":
    run()
