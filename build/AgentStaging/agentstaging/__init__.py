"""Policy core for the agentic staging branch (staging/agentic_signoff).

Modules are deterministic and side-effect free unless their name says otherwise
(`store`, `clients`, `cli`). Pipelines and workflows call them through
`python -m agentstaging <command>` (see cli.py).
"""

STAGING_BRANCH = "staging/agentic_signoff"
MAIN_BRANCH = "main"
ARCHITECTURES = ("x64fre", "arm64fre")       # built on every run
TEST_ARCHITECTURES = ("x64fre",)              # BVT and change tests; arm64 is build-only, as in main
LKG_TAG_PREFIX = "staging-lkg/"
LKG_POINTER_TAG = "staging-lkg/latest"
PROMOTE_BRANCH_PREFIX = "promote/"
