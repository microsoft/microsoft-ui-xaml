# Staging Control Center

Static web app (`web/`) plus an Azure Functions API (`api/`). The API logic lives in
`build/AgentStaging/agentstaging/dashboard_api.py` and is unit-tested there.

## Access

GitHub sign-in through Azure Static Web Apps. Every authenticated user can read the status (viewers are
`@microsoft/tm-winui` by policy; restrict with an SWA invitation list if needed). Controls are authorized on the
server from GitHub team membership using `.github/agent-staging/pipeline-owners.json`; the client is never trusted.

## Deploy (WI-55b, needs the Azure resource group from WI-08)

1. Package: `pwsh build/AgentStaging/dashboard/Package-Dashboard.ps1 -OutputPath out/dashboard`
   (copies the `agentstaging` package and the config into `api/agentstaging_pkg`).
2. Create a Static Web App (Standard) in `rg-winui-agent-staging` with a system-assigned identity on the API.
3. Grant the identity *Storage Table Data Contributor* on the staging storage account.
4. App settings: `AGENT_STAGING_STORE=azuretable:<account>/agentstaging`, `GATEKEEPER_TOKEN` (Key Vault
   reference, refreshed by the pipelines), `GITHUB_OAUTH_CLIENT_ID`, `GITHUB_OAUTH_CLIENT_SECRET`.
5. Deploy `out/dashboard/web` as the app and `out/dashboard/api` as the API.
