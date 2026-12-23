# Staging dashboard

The "WinUI agentic signoff staging" dashboard in the WinUI Azure DevOps project is the live view. The `WinUI-Staging-Dashboard`
pipeline runs `python -m agentstaging dashboard-publish` every 30 minutes: `build/AgentStaging/agentstaging/dashboard_live.py` reads
GitHub (pull requests, slash commands on the tracking issue), Azure DevOps (staging runs, their stages and logs, agent
pools), git (LKG tags, PR ancestry) and the state store (the recorded stall, freeze and kill switch, and the outcome the
Promotion Monitor records on each slash-command comment it handles, so every posted command shows as applied, queued,
failed, skipped, denied, pending or not handled; queued commands are applied only once their request is done, and a
comment is never treated as applied on its own), and `build/AgentStaging/agentstaging/dashboard_ado.py` renders
one Markdown widget per section (the publisher owns the dashboard layout and removes other widgets):

| Section | Content |
| --- | --- |
| Status | Staging state (healthy, running, failing, frozen, stalled) with the reason, head, LKG, last and next run, and the calls to action with how to do each |
| Pipeline | A diagram of the intake and validation, LKG and promotion, and failure-recovery lanes, each step colored by live state |
| Planned runs | The next validation, sync and promotion runs from the pipelines' schedules, and what each will do (run, skip and why) |
| Pull requests | Waiting on review, waiting on author, merged in staging, part of LKG, promoted to main; filter links by state, label and author, and a GitHub search for title, author or PR id |
| Recent validation runs | Build, BVT, change tests and infra status per run, result, duration and incident |
| Trend | Daily result strip and weekly pass/fail by type for 30 days, LKG history with commit links |
| Promotion | Promotion PRs and the daily cuts with their outcome |
| Incidents | Incidents, culprit searches, probes, reverts and syncs, revert PRs |
| Notifications | Run results, stalls, LKG tags, cuts, recovery runs, overrides and reverts, newest first |
| Overrides | The slash command or run action for each situation, and recent overrides |
| Machine pools | Online, busy, idle and offline machines and staging jobs per pool |

Publish by hand (dry run prints the Markdown):
`python -m agentstaging --dry-run dashboard-publish --dashboard-id <id> --ado-url https://dev.azure.com/<org>/<project> --tracking-issue <n>`
with `GITHUB_TOKEN` and `ADO_TOKEN` set.

The dashboard is the only staging UI: there is no hosted web app or HTTP API in this repository. Slash commands are
read by polling comments (`process-requests`), with or without the Gatekeeper App.
