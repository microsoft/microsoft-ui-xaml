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
    # Statuses and logs are public: report counts, never logins.
    total = len(required)
    if not waiting and not changes:
        return "success", f"All {total} required sign-offs on the latest commit"
    text = f"{len(signed)} of {total} required sign-offs on the latest commit"
    if changes:
        text += f"; changes requested by {len(changes)}"
    return "pending", text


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
            state, description = "pending", "No required sign-offs configured (STAGING_REQUIRED_SIGNOFFS secret)"
        out.append((SIGNOFF_CONTEXT, state, description))
    return out
