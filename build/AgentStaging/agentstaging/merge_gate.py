"""Staging merge gate (statuses on staging PRs): required human sign-off and the agent-review placeholder.

`staging-human-signoff` is success only when every required login has signed off on the PR's current head:
their latest decisive review is APPROVED and was submitted on that exact commit. A new push therefore needs a
new approval. GitHub does not let authors approve their own PR, so a required login that authored the PR counts
as signed off.
"""

AGENT_CONTEXTS = ("winui-agent-review/primary", "winui-agent-review/verifier")
SIGNOFF_CONTEXT = "staging-human-signoff"
DECISIVE = ("APPROVED", "CHANGES_REQUESTED", "DISMISSED")


def human_signoff(required, author, reviews, head_sha):
    """(state, description) for the sign-off status. `reviews` are GitHub review objects, oldest first."""
    latest = {}
    for review in reviews:
        login = ((review.get("user") or {}).get("login") or "").lower()
        if login and review.get("state") in DECISIVE:
            latest[login] = review
    author = (author or "").lower()
    signed, waiting, changes = [], [], []
    for login in required:
        key = login.lower()
        review = latest.get(key)
        if key == author:
            signed.append(login)
        elif review and review["state"] == "APPROVED" and review.get("commit_id") == head_sha:
            signed.append(login)
        elif review and review["state"] == "CHANGES_REQUESTED":
            changes.append(login)
        else:
            waiting.append(login)
    if not waiting and not changes:
        return "success", "Signed off by " + ", ".join(signed)
    parts = []
    if changes:
        parts.append("changes requested by " + ", ".join(changes))
    if waiting:
        parts.append("waiting for approval of the latest commit from " + ", ".join(waiting))
    return "pending", "; ".join(parts).capitalize()


def gate_statuses(policy, pr, reviews, required=()):
    """[(context, state, description)] to publish on the PR head. `required`: logins that must sign off."""
    head = pr["head"]["sha"]
    out = []
    if (policy.get("review") or {}).get("placeholderAutoApprove"):
        out += [(c, "success", "Placeholder: agent review not wired up yet, auto-approved") for c in AGENT_CONTEXTS]
    if (policy.get("humanSignoff") or {}).get("enabled"):
        if required:
            state, description = human_signoff(list(required), pr["user"]["login"], reviews, head)
        else:
            state, description = "pending", "No required sign-off logins configured (STAGING_REQUIRED_SIGNOFFS)"
        out.append((SIGNOFF_CONTEXT, state, description))
    return out
