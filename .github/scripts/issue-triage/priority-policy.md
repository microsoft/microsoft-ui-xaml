# WinUI triage priority policy

Select the first row whose full conditions match the report. The table is the
single source of truth for impact classification and publisher priority.

**Critical-path condition:** severe user harm in a hot path or generically used
component during a mainstream app workflow. Explain why the failing trigger,
not just the control, affects ordinary use. All P0 rows require this condition.

Use report details, repro steps, diagnostics or representative comparisons.
Production reports, fleet telemetry, app counts and usage percentiles are not
required for any tier. Missing telemetry alone must not lower priority.

P0 = Immediate fix; P1 = Fix soon (service if required); P2 = Next version
update; P3 = If time permits; P4 = Nice to fix. P0 is an emergency lane outside
normal release planning. These are recommendations, not release commitments.

| Impact | Issue kinds | Report evidence | Without reported workaround | With reported workaround |
|---|---|---|---|---|
| CRASH | BUG | Critical-path condition plus actual process crash, termination or fail-fast; not a caught exception or a requested crash-prevention feature. | P0 | P0 |
| DATA_LOSS | BUG | Critical-path condition plus concrete user-data loss or corruption; not a display defect or data-protection proposal. | P0 | P0 |
| SECURITY | BUG | Critical-path condition plus concrete severe security impact; not a keyword, generic concern or security-enhancement request. | P0 | P0 |
| PUBLIC_API_BREAK | BUG | Critical-path condition plus a severe compatibility break in a previously supported public API contract; not a missing desired API. | P0 | P0 |
| SEVERE_RELIABILITY | BUG | Critical-path condition plus another severe reliability failure, such as a persistent hang that prevents a mainstream app workflow. | P0 | P0 |
| REGRESSION | BUG | Major reliability or responsiveness regression in a common app workflow. Show previously working behavior in any release or main-branch build; a regression label alone is insufficient. | P1 | P1 |
| ADOPTION_BLOCKER | BUG, FEATURE | A concrete blocked adoption or migration path with serious shipping impact in a common workflow; not a general feature request. | P1 | P1 |
| SERIOUS_COMMON_PATH | BUG, FEATURE | Other serious user or shipping impact in a common app workflow or generically used component, without meeting a P0 row. Explain the failing trigger and affected workflow. | P1 | P1 |
| BROKEN_FUNCTIONALITY | BUG | A credible trigger causes material incorrect behavior or a meaningful slowdown in a common or moderately used app path, without meeting a higher-priority row. | P2 | P2 |
| MATERIAL_FEATURE | FEATURE | A proposed capability or verified parity gap has a credible common-use scenario and meaningful user or shipping impact, without meeting a higher-priority row. | P2 | P2 |
| NICE_TO_HAVE | BUG, FEATURE | Polish, API shape or a niche scenario without higher-priority impact. Use NEEDS_VALIDATION for serious symptoms awaiting applicability checks and NON_PRODUCTION for established test-only scope. | P3 | P3 |
| NEEDS_VALIDATION | BUG | Serious symptoms are described, but applicability to an ordinary app workflow or the failing trigger still needs validation. State the missing validation; lack of production reports or telemetry alone is not a reason to select this row. | P3 | P3 |
| NON_PRODUCTION | BUG, FEATURE | Source review establishes test-only or non-user-facing scope, with no known ordinary-app impact. Missing information or absent production reports alone is insufficient. | P4 | P4 |
| OTHER | BUG, FEATURE, OTHER | Questions or unsupported/unclear impact. | None | None |

If a symptom does not meet its P0 condition, continue to the lower rows; do not
infer P0 from the impact name. Unknown impact means OTHER, not P3 or P4.

## Assessment rules

- Classify incorrect existing behavior as a bug; distinguish it from a new
  capability/API proposal. For a WPF parity gap, name the WPF API or behavior.
  Flag classification conflicts; never silently change existing Type or labels.
- Attribute reported facts to their sources. Reading an issue is not
  reproduction, root-cause confirmation or full attachment review. Do not invent
  missing evidence. Missing versions alone do not negate a supported assessment.
- Check the affected WinUI/Windows App SDK/OS path. Inbox XAML or WinUI 2 evidence
  alone does not establish WinUI 3 applicability. A popular control alone does
  not establish that its failing trigger is common.
- A workaround is a reported possible bypass of the same failure, not a product
  fix, failed attempt or unrelated sample. Assess the remaining harm after that
  bypass. Neither its presence nor absence automatically changes a tier.
- Existing Type/Priority and archived items remain authoritative. Conflicting
  Type, a bug assessment contradicting feature intake, missing rationale or
  truncated context defer priority. A previous recommendation is not tracker
  Priority and does not authorize an overwrite.

## Within-priority focus

For maintainer planning, favor common selection/expansion, ItemsSource updates,
accessibility and drag/drop in TreeView, ItemsRepeater, ItemsView, ListView and
TableView; credible performance regressions; and reusable event, binding,
compiler, dependency-property, resource-lifetime and layout paths.

Compare supported builds and representative workloads when measuring startup,
input latency, frame pacing, memory or idle CPU/power. A rendering-callback gap
does not prove compositor frame drops. Group related variants without assuming
a shared cause or confirmed duplication.

Focus is a tie-breaker within a priority, not an automatic promotion, severity
assignment, release commitment or permission for additional tracker writes.
