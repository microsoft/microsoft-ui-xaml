# Pipeline owner runbook

Pipeline owners and operators are `@microsoft/tm-winui` members with JIT admin. The named contact and
accountable owner are listed in `.github/agent-staging/pipeline-owners.json`. All times are IST.

## Daily

| Time | Event | Owner action |
| --- | --- | --- |
| 03:00 | `main` is merged into staging (skipped while frozen) | Resolve merge conflicts if the sync PR fails |
| 08:00 (weekdays) | Promotion PR from a new LKG to `main` (skipped while frozen or without a new LKG) | Check that 2 human reviewers are assigned and the full pipeline is running; after 3 working days without a promotion you get an alert |
| 03:30, 09:30, 15:30, 21:30 | Build plus BVT over `LKG..head` | Act on failure notifications |

## Failure notifications

| Failure | Automatic action | Owner action |
| --- | --- | --- |
| Build or BVT failure | Culprit search, notify PR owner, ADO task | Confirm the culprit; let the revert proceed if no fix lands before the next run |
| BVT flake | Up to 3 attempts | None if a retry passes |
| Infra failure (agent pool, Helix, service) | Notify only, no immediate retry | Fix or escalate the infra issue |
| 3 consecutive failed runs | Pipeline stalls | Investigate, then resume |
| Promotion PR job failure | Monitor reruns failed jobs (3 tries), then notifies with an ADO task | Investigate as with a normal `main` PR |

## Kill switch

Any `@microsoft/tm-winui` member can turn the kill switch on. It stops intake merges and scheduled
validation and promotion. Turning it off again needs the accountable owner.

## Weekly

The weekly pipeline owner reviews metrics: PRs merged, validation pass rate, reverts and promotion lead time.

## Rotation

One pipeline owner per week, IST working hours only. The rotation lives in
`.github/agent-staging/pipeline-owners.json` under `rotation` as `{ "start": "YYYY-MM-DD", "owner": "<login>" }`
entries (start = the Monday of the owner's week, IST). The entry with the latest start on or before today is the
current pipeline owner; notifications, ADO tasks and escalations go to them, and to `namedContact` when the
rotation is empty. Add weeks with a PR; any `@microsoft/tm-winui` member can be on the rotation.

See [runbooks.md](runbooks.md) for step-by-step procedures.
