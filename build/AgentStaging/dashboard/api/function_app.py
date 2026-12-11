"""Azure Functions host (Python v2 model) for the Staging Control Center API (WI-55).

Deployed with the Static Web App in build/AgentStaging/dashboard (see README.md). App settings:
AGENT_STAGING_STORE (azuretable:<account>/<table>), GATEKEEPER_TOKEN source (Key Vault reference),
and the managed identity used for Table Storage.
"""

from datetime import datetime, timezone
import json
import os
import sys
from pathlib import Path

import azure.functions as func

sys.path.insert(0, str(Path(__file__).resolve().parent / "agentstaging_pkg"))

from agentstaging import config, dashboard_api  # noqa: E402
from agentstaging.clients import GitHub  # noqa: E402
from agentstaging.store import open_store  # noqa: E402

app = func.FunctionApp(http_auth_level=func.AuthLevel.ANONYMOUS)


def _store():
    spec = os.environ["AGENT_STAGING_STORE"]
    if spec.startswith("azuretable:"):
        from azure.identity import DefaultAzureCredential

        credential = DefaultAzureCredential()
        return open_store(spec, token_provider=lambda: credential.get_token("https://storage.azure.com/.default").token)
    return open_store(spec)


def _json(status, body):
    return func.HttpResponse(json.dumps(body, default=str), status_code=status, mimetype="application/json")


@app.route(route="status", methods=["GET"])
def status(req: func.HttpRequest) -> func.HttpResponse:
    if not dashboard_api.parse_principal(req.headers.get("x-ms-client-principal", "")):
        return _json(401, {"error": "sign in with GitHub"})
    return _json(200, dashboard_api.build_status(_store(), datetime.now(timezone.utc)))


def _owners_and_teams():
    owners = config.load_owners(Path(__file__).resolve().parent / "agentstaging_pkg" / "repo")
    github = GitHub(os.environ["GATEKEEPER_TOKEN"], os.environ.get("GITHUB_REPOSITORY", "microsoft/microsoft-ui-xaml"))
    teams = {}
    for team in {v for v in owners.get("roles", {}).values() if str(v).startswith("@")}:
        org, slug = team[1:].split("/", 1)
        teams[team] = {m["login"].lower() for m in github.list_team_members(org, slug)}
    return owners, teams


@app.route(route="github-webhook", methods=["POST"])
def github_webhook(req: func.HttpRequest) -> func.HttpResponse:
    body = req.get_body()
    if not dashboard_api.verify_webhook_signature(os.environ.get("GATEKEEPER_WEBHOOK_SECRET", ""), body,
                                                  req.headers.get("X-Hub-Signature-256", "")):
        return _json(401, {"error": "bad signature"})
    owners, teams = _owners_and_teams()
    code, payload = dashboard_api.handle_webhook(_store(), req.headers.get("X-GitHub-Event", ""), json.loads(body),
                                                 teams, owners, datetime.now(timezone.utc))
    return _json(code, payload)


@app.route(route="command", methods=["POST"])
def command(req: func.HttpRequest) -> func.HttpResponse:
    actor = dashboard_api.parse_principal(req.headers.get("x-ms-client-principal", ""))
    owners, teams = _owners_and_teams()
    try:
        body = req.get_json()
    except ValueError:
        return _json(400, {"error": "invalid JSON"})
    code, payload = dashboard_api.handle_command(_store(), actor, body, teams, owners, datetime.now(timezone.utc))
    return _json(code, payload)
