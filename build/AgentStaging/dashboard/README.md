# Staging dashboards

## Azure DevOps dashboard (live view)

The "WinUI agentic signoff staging" dashboard in the WinUI Azure DevOps project is the live view. The `WinUI-Staging-Dashboard`
pipeline runs `python -m agentstaging dashboard-publish` every 30 minutes: `agentstaging/dashboard_live.py` reads
GitHub (pull requests, slash commands on the tracking issue), Azure DevOps (staging runs, their stages and logs, agent
pools), git (LKG tags, PR ancestry) and the state store (the recorded stall, freeze and kill switch, and the outcome the
Promotion Monitor records on each slash-command comment it handles, so every posted command shows as applied, queued,
failed, skipped, denied, pending or not handled; queued commands are applied only once their request is done, and a
comment is never treated as applied on its own), and `agentstaging/dashboard_ado.py` renders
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

## Staging Control Center (optional Static Web App)

Static web app (`web/`) plus an Azure Functions API (`api/`). The API logic lives in
`build/AgentStaging/agentstaging/dashboard_api.py` and is unit-tested there.

### Access

GitHub sign-in through Azure Static Web Apps. Every authenticated user can read the status (viewers are
`@microsoft/tm-winui` by policy; restrict with an SWA invitation list if needed). Controls are authorized on the
server from GitHub team membership using `.github/agent-staging/pipeline-owners.json`; the client is never trusted.

### Deploy (WI-55b, needs the Azure resource group from WI-08)

1. Package: `pwsh build/AgentStaging/dashboard/Package-Dashboard.ps1 -OutputPath out/dashboard`
   (copies the `agentstaging` package and the config into `api/agentstaging_pkg`).
2. Create a Static Web App (Standard) in `rg-winui-agent-staging` with a system-assigned identity on the API.
3. Grant the identity *Storage Table Data Contributor* on the staging storage account.
4. App settings: `AGENT_STAGING_STORE=azuretable:<account>/agentstaging`, `GATEKEEPER_TOKEN` (Key Vault
   reference, refreshed by the pipelines), `GITHUB_OAUTH_CLIENT_ID`, `GITHUB_OAUTH_CLIENT_SECRET`.
5. Deploy `out/dashboard/web` as the app and `out/dashboard/api` as the API.