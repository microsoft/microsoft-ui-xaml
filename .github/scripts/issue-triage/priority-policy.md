# WinUI triage priority policy

This table is the single source of truth for model impact classification and
deterministic publisher priority selection. Rows are ordered by impact
precedence: select the first applicable impact when multiple impacts apply.

P0 means Shipblocker; P1 means Must Fix in this release; P2 means Should Fix.
`None` means defer priority for maintainer review.

| Impact | Issue kinds | Report evidence | Without reported workaround | With reported workaround |
|---|---|---|---|---|
| CRASH | BUG | Actual process crash, termination or fail-fast; not a caught exception, hang, comparison or requested crash-prevention feature. | P0 | P1 |
| DATA_LOSS | BUG | Concrete loss or corruption of user data; not a cosmetic display problem or a data-protection feature request. | P0 | P1 |
| SECURITY | BUG | Concrete security impact; not a keyword, generic concern or security-enhancement request. | P0 | P1 |
| PUBLIC_API_BREAK | BUG | Concrete compatibility break in a previously supported public API contract; not simply a missing desired API. | P0 | P1 |
| REGRESSION | BUG | Evidence that previously working behavior stopped working, in any release or main-branch build; broken behavior or a regression label alone is insufficient. | P1 | P1 |
| ADOPTION_BLOCKER | BUG, FEATURE | Concrete evidence that the issue prevents adoption or migration; a general feature request is insufficient. | P1 | P1 |
| BROKEN_FUNCTIONALITY | BUG | A capability fails or behaves incorrectly without meeting a higher-impact row. | P1 | P2 |
| NICE_TO_HAVE | BUG, FEATURE | Clearly classified lower-impact bug, feature or enhancement that does not meet a higher-impact row. | P2 | P2 |
| OTHER | BUG, FEATURE, OTHER | Questions or unsupported/unclear impact. | None | None |

A workaround is a reported possible bypass of the same failure, not a proposed
product fix, unrelated sample, failed attempt or negated workaround. No mentioned
workaround means no known workaround for assessment, not proof that none exists.
Attribute unverified impact and workarounds to their authors. Concrete
report-supported impact is sufficient without maintainer confirmation; keywords,
requested priorities or claims of importance alone are not evidence.

Existing Type/Priority values remain authoritative. Conflicting issue Type,
bug assessment contradicting feature intake, missing rationale and truncated
context defer priority. The assessment does not promise a release commitment
or claim that a project update succeeded.

## Classify before prioritizing

Distinguish incorrect existing behavior, including incorrect output or severe
latency, from a request for a new capability or API. A WPF parity request needs
a named WPF API or behavior and evidence of the gap; it is not automatically a
WinUI regression or public API break. Flag a classification discrepancy for
maintainer review rather than silently changing existing Type or labels.

Assess the actual symptom, affected app or workflow, trigger, reported
reproduction, workaround, and WinUI/Windows App SDK/OS versions when available.
Reading an issue does not establish that it was reproduced, its root cause was
confirmed, or all attachments were reviewed. Distinguish source reports from
independently confirmed findings, identify missing or inaccessible evidence,
and do not invent impact, reproduction or platform applicability. Missing
version information alone does not negate an otherwise supported assessment.

## Evidence of reach and platform applicability

Assess how widely the failure's trigger occurs, not just how popular the
control is. Prefer corroborated production reports, current-version
reproductions, representative before/after benchmarks, and distinct-app
exposure evidence when available. Engagement is not prevalence; crash-event
counts are not distinct-app counts. Inbox XAML or WinUI 2 evidence alone does
not establish WinUI 3 exposure. State when app-distribution data is unavailable;
do not describe an estimated reach percentile as telemetry.

These are evidence-quality guidelines, not additional gates on the table.
Do not require maintainer reproduction, confirmed root cause, production
telemetry or a minimum app count before applying a report-supported impact.
Unknown reach is not evidence of low impact. Apply the existing deferral rules
when the issue's impact itself is unclear or context is truncated.

## Lower-priority planning buckets

This automation uses only P0, P1 and P2. Lower-priority planning distinctions
called P3 ("if time permits") or P4 ("nice to fix") are folded into P2 when the
table supports a lower-impact BUG or FEATURE assessment. Use `NICE_TO_HAVE`
only when no higher-impact row applies. Polish, API-shape improvements, niche
triggers and test-only scope do not override an evidenced crash, data loss,
security impact, public API break, regression or adoption blocker.

Missing information or missing production reports alone do not establish a
lower-impact classification. Unsupported or unclear impact remains `OTHER`
with deferred priority, not an automatic P2. Preserve the table's impact
precedence and workaround mappings even when another planning scheme would
assign a different tier. A planning recommendation or previous recommendation
is not an existing tracker Priority and does not authorize overwriting one.

## Focus within a priority

For maintainer planning within the same priority, favor common selection,
expansion, ItemsSource-update, accessibility and drag/drop scenarios in
TreeView, ItemsRepeater, ItemsView, ListView and TableView; measured or
corroborated performance regressions; and reusable framework paths such as event
dispatch, binding, compilation, dependency properties, resource lifetimes and
layout. Explain the affected consumer path and blast radius rather than
promoting an issue merely because it names a focus area.

A meaningful slowdown can qualify without a crash. Consider startup/first-frame
latency, input responsiveness, frame pacing, memory retention and idle CPU/power,
using representative workloads and supported-build comparisons when available.
A rendering-callback gap is not proof of compositor frame drops, and an isolated
device trace does not establish fleet reach. Group related failure variants for
investigation without assuming a shared cause or confirmed duplication.

Focus is a within-priority planning preference, not an automatic promotion,
release commitment, or authorization for new labels, issue closure or other
tracker writes. This policy does not select a release inventory or set severity.
