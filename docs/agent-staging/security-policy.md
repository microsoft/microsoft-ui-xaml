# Security fixes in the agentic staging branch

Security fixes, including MSRC cases and CVE fixes, are allowed in `staging/agentic_signoff`. They need an
extra sign-off.

## Detection

A PR is security-sensitive when any of these is true:

- it changes a path matching `securitySensitive.globs` in `.github/agent-staging/agent-review-policy.json`
- its title or description matches `securitySensitive.textPatterns` (for example `CVE-2026-1234` or `MSRC`)
- either agent reviewer flags it

Intake then applies the `security-sensitive` label.

## Gate

A PR labeled `security-sensitive` cannot merge to staging until a member of `@microsoft/tm-winui` acting as
security champion adds the `security-signoff` label. Agent approvals alone are not enough.

## Disclosure

Do not put exploit details in PR titles, descriptions, commit messages or ADO tasks created by the staging
automation. Link to the MSRC case instead. Embargoed fixes should not go through staging; use the existing
servicing process.
