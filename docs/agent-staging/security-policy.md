# Security fixes in the agentic staging branch

`staging/agentic_signoff` is a branch of a public repository, so anything merged there is publicly visible before
it ships.

## What goes where

| Change | Route |
| --- | --- |
| Fix for an undisclosed or embargoed vulnerability (open MSRC case, CVE not yet published) | Internal servicing branches, using the existing process. **Not** staging. |
| Security hardening and defense-in-depth with no known exploitable issue | Staging, with `security-signoff` |
| Dependency or CVE bump after the advisory is public | Staging, with `security-signoff` |
| Follow-up to a security fix that has already been released | Staging, with `security-signoff` |

## Detection

A PR is security-sensitive when any of these is true:

- it changes a path matching `securitySensitive.globs` in `.github/agent-staging/agent-review-policy.json`
- its title or description matches `securitySensitive.textPatterns` (for example `CVE-2026-1234` or `MSRC`)
- either agent reviewer flags it

Intake then applies the `security-sensitive` label.

## Gate

A PR labeled `security-sensitive` cannot merge to staging until a member of `@microsoft/tm-winui` acting as
security champion adds the `security-signoff` label. Agent approvals alone are not enough. The security champion
also confirms that the change is not an undisclosed vulnerability fix; if it is, the PR is closed and the fix moves
to internal servicing.

## Pipeline credentials

- No bot PATs: GitHub writes use the Gatekeeper App's short-lived installation token or the pipelines' GitHub
  service connection ([admin-setup.md](admin-setup.md#github-credentials)).
- `AgentStaging-Cortex` is read-only: Contents: read on `gim-home/winui-cortex` only, no other repository, write or
  admin access, authorized for `WinUI-Staging-AgentReview` only
  ([admin-setup.md](admin-setup.md#agentstaging-cortex)).
- Infrastructure PRs contain only approved infrastructure files, enforced by the required `staging-intake-policy`
  check, which fails closed ([contributing.md](contributing.md#open-the-pr)).

## Disclosure

Do not put exploit details in PR titles, descriptions, commit messages or ADO tasks created by the staging
automation.
