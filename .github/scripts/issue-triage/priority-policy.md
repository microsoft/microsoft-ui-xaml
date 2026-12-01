# WinUI triage priority policy

This table is the single source of truth for model impact classification and
deterministic publisher priority selection. Select the first row whose complete
evidence conditions are met, not a bucket inferred from a symptom keyword.

P0 means Immediate fix, outside normal release planning; P1 means Fix soon
(service, if required); P2 means Next version update; P3 means If time permits;
P4 means Nice to fix. These are recommendations, not release commitments.
`None` means defer priority for maintainer review.

| Impact | Issue kinds | Report evidence | Without reported workaround | With reported workaround |
|---|---|---|---|---|
| CRITICAL_WIDESPREAD | BUG | Strong evidence that most WinUI 3 apps are exposed to user data loss or severe reliability failure in a mainstream workflow. Establish trigger breadth and platform applicability; a crash, data-loss report or absent workaround alone is insufficient. Escalate immediately outside normal release planning. | P0 | P0 |
| BROAD_SERIOUS_IMPACT | BUG, FEATURE | Serious impact on many apps in a common workflow, with evidence of breadth, severity and platform attribution. This can include concrete security impact, a supported public API compatibility break, or an adoption/migration blocker; the category alone does not establish reach or urgency. | P1 | P1 |
| MAJOR_PRODUCTION_REGRESSION | BUG | Compelling production evidence of a major reliability or responsiveness regression, with severity and platform attribution supported. Show previously working behavior, in any release or main-branch build; broken behavior or a regression label alone is insufficient. | P1 | P1 |
| MATERIAL_IMPACT | BUG, FEATURE | Material impact in a plausibly moderately used framework path or control scenario, with a credible trigger and meaningful user or shipping impact. The planning intent is the 30th-percentile-or-above reach band; disclose unavailable app-distribution data rather than inventing telemetry. Higher-priority conditions are not established. | P2 | P2 |
| POLISH_OR_NICHE | BUG, FEATURE | Polish, API-shape improvements or niche triggers without evidence meeting a higher-priority row. Known serious symptoms with unvalidated applicability or reach belong in NEEDS_VALIDATION; reviewed test-only/non-production or explicit no-production-report cases belong in NON_PRODUCTION. | P3 | P3 |
| NEEDS_VALIDATION | BUG | Reported serious symptoms whose applicability or trigger reach still needs validation, without evidence meeting a higher-priority row or establishing NON_PRODUCTION scope. Keep an evidence queue and state the specific validation needed; unknown reach is not proof of low severity or no production exposure. | P3 | P3 |
| NON_PRODUCTION | BUG, FEATURE | Review affirmatively supports test-only/non-production scope or an explicit absence of known production reports, with no established higher-priority production impact. Missing information or merely not mentioning production is insufficient; an inaccessible report is not evidence for this row. | P4 | P4 |
| OTHER | BUG, FEATURE, OTHER | Questions or unsupported/unclear impact. | None | None |

A workaround is a reported possible bypass of the same failure, not a proposed
product fix, unrelated sample, failed attempt or negated workaround. No mentioned
workaround means no known workaround for assessment, not proof that none exists.
Consider how a reported workaround affects the remaining impact and trigger
exposure when selecting the row. Its presence does not automatically demote one
tier, nor does its absence automatically promote an issue. The selected row has
the same priority in both workaround columns.

Attribute unverified impact and workarounds to their authors. Concrete
report-supported evidence can establish a row without maintainer reproduction;
keywords, requested priorities or claims of importance alone cannot.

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

Describe actual process termination or fail-fast as a crash, not a caught
exception, hang, comparison or requested prevention feature. Distinguish concrete
user-data loss/corruption from display problems or protection proposals,
concrete security impact from generic concerns, and a break in a previously
supported public API contract from a missing desired API. An adoption blocker
needs a concrete blocked adoption/migration path, not just a feature request.
These distinctions inform severity and classification; none is an automatic
P0/P1 floor without the table's evidence.

## Evidence of reach and platform applicability

Assess how widely the failure's trigger occurs, not just how popular the
control is. Prefer corroborated production reports, current-version
reproductions, representative before/after benchmarks, and distinct-app
exposure evidence when available. Engagement is not prevalence; crash-event
counts are not distinct-app counts. Inbox XAML or WinUI 2 evidence alone does
not establish WinUI 3 exposure. State when app-distribution data is unavailable;
do not describe an estimated reach percentile as telemetry.

The table's reach, severity and applicability conditions determine eligibility;
there is no fixed telemetry-count requirement or demand for independently
confirmed root cause. For a known serious symptom with insufficient reach or
applicability evidence, use `NEEDS_VALIDATION`, not P0 by symptom alone or P4
because evidence is missing. If the impact itself is unsupported or unclear,
use `OTHER` and defer. Truncated context still defers priority.

For example, repeated process termination during ordinary touch in multiple
production environments can meet a P1 row even when device dependence rules
out P0. A controlled scrolling slowdown can meet P2 while visible-frame timing
remains unverified. A reviewed test-host-only resource crash without production
reports can meet P4 rather than being promoted solely because it is a crash.
A planning recommendation or previous recommendation is not an existing
tracker Priority and does not authorize overwriting one.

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
