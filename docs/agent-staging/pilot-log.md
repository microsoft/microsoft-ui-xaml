# Agentic staging pilot log

Record of the end-to-end pilot of the staging branch flow. Each scenario lists what was exercised and the result.
Tracking issue: #13403.

| # | Scenario | Result |
| --- | --- | --- |
| S0 | Pre-flight: health check (Teams, state store, GitHub) | In progress |
| S1 | Happy path: this PR (intake, agent placeholders, human sign-off, merge queue). Staging infra checks pass once the validator fix (#13405) is in | In progress |
| S2 | Intake rejections: oversized, test disabling, security wording, stale approval | Pending |
| S3 | Validation success and a new LKG tag | Pending |
| S4 | Slash commands: pause, resume, run-now, kill switch | Pending |
| S5 | Infrastructure failure: notify only, no freeze | Pending |
| S6 | Product failure, run 1 (scheduled): change-specific test fails, intake freezes, incident opens, culprit search | Pending |
| S6 | Product failure, run 2 (operator `/staging run-now`, forced): same commit fails again, revert proposed | Pending |
| S6 | Probe evidence: the drill commit fails; its parent is probed separately and passes (not assumed from the LKG) | Pending |
| S6b | Freeze behavior: normal PR rejected, `staging-fix` accepted | Pending |
| S6c | Revert and recovery | Pending |
| S7 | Concurrency: overlapping run requests | Pending |
| S8 | Sync from `main` | Pending |
| S9 | Promotion to `main` with a true merge | Pending |
| S10 | `main` stays squash-only for everyone else | Pending |
