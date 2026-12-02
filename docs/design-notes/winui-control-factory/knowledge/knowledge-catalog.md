# Knowledge Catalog

**Status:** Working draft. The capability outline reflects the M1 discussion, and the M5 and M6 sections
describe the proposed construction of the UX and accessibility review catalogs. Detailed contracts, source
selections, storage, and tools remain to be defined. Usage by other modules is provisional until their
contracts are discussed.

[Factory overview](../winui-control-software-factory.md) |
[M1: Intent and Scope](../modules/m01-intent-and-scope.md) | [M5: UX Review](../modules/m05-ux-review.md) |
[M6: Accessibility Review](../modules/m06-accessibility-review.md)

- [Purpose and boundary](#purpose-and-boundary)
- [Capability outline](#capability-outline)
- [Module usage](#module-usage)
- [M5: UX review catalogs](#m5-ux-review-catalogs)
- [M6: Accessibility review catalogs](#m6-accessibility-review-catalogs)
- [Shared construction and publication](#shared-construction-and-publication)
- [Contracts and tools](#contracts-and-tools)
- [Open decisions](#open-decisions)

## Purpose and boundary

Provide reusable reference knowledge about controls across frameworks, starting with existing WinUI options,
and reviewed guidance for assessing WinUI controls.
Reference knowledge describes available capabilities and behavior; M1 determines which capabilities belong
in the requested control's scope. Review knowledge describes applicable expectations and assessment methods.

Shared collection, normalization, evaluation, and publication are separate from per-request retrieval.
A context card supports the scenario baseline S; it does not replace S or its approval.

Reference behavior and adopted requirements are different kinds of knowledge. Another control's behavior
does not automatically become a WinUI requirement. Publishing a catalog entry does not approve a control,
change its scope, or authorize delivery.

## Capability outline

| Capability | Discussion baseline |
| --- | --- |
| Source registry | Identify reference frameworks, documentation and repository locations, versions, authority, and licensing/access restrictions. |
| API inventory collectors | Extract types, inheritance, properties, methods, events, defaults, and relevant metadata without prescribing the eventual WinUI API. |
| Behavioral extraction and cache | Capture preconditions, inputs, state transitions, outcomes, and exceptions with source/version provenance. Distinguish documented, runtime-observed, and inferred behavior. |
| Capability vocabulary and mapping | Map framework-specific names to shared concepts while preserving semantic differences. Explicit mapping does not require model training. |
| LLM context card generator | Produce request-specific context in a standard format, separating source facts, user requirements, recommendations, and unknowns, with citations and versions. |
| Retrieval evaluation and catalog publication | Evaluate relevance, citation accuracy, coverage, and ambiguity; publish versioned catalog access and guidance on its use. |

API inventories alone do not establish runtime behavior. Behavioral evidence may require documentation,
source analysis, or runtime experiments.

A skill can explain when and how to query the catalog. A tool or API performs retrieval.
Discovered reference features must not silently become product requirements.

## Module usage

The M1, M5, and M6 uses below reflect the discussions so far. The other mappings are proposed discussion points,
not finalized module contracts. A module does not need a direct catalog lookup simply because it appears
in the workflow. Execution must preserve the catalog revisions used to establish approved requirements;
retrieving newer knowledge must not silently change those requirements.

| Module | Knowledge consumed or relationship to the catalog |
| --- | --- |
| [M1: Intent and Scope](../modules/m01-intent-and-scope.md) | Reference APIs, behavior, capability mappings, and request-specific context support reuse assessment and the scenario baseline S. |
| [M2: Deliverability and Feasibility](../modules/m02-deliverability-and-feasibility.md) | Reference capabilities and known gaps may inform approach options. Actual feasibility and dependency evidence must be established separately. |
| [M3: Functional and UX Design](../modules/m03-functional-and-ux-design.md) | Design rules, interaction patterns, approved visual references, and applicable accessibility requirements inform behavior and visuals D. |
| [M4: API, IDL, and Low-Level Design](../modules/m04-api-idl-and-low-level-design.md) | Reference APIs, behavioral distinctions, interaction requirements, and UIAutomation semantic profiles inform engineering contract A without prescribing copied APIs. |
| [M5: UX Review](../modules/m05-ux-review.md) | All three UX catalogs support design review and runtime assessment against the approved design and integrated payload P. |
| [M6: Accessibility Review](../modules/m06-accessibility-review.md) | Accessibility requirements, UIAutomation semantic profiles, and assistive-technology task scenarios support design review and implementation assessment/retest, sharing relevant rules with M5. |
| [M7: Scenario Coverage and Validation Contract](../modules/m07-validation-contract.md) | Applicable rules, interaction and assistive-technology scenarios, UIAutomation expectations, and visual assessment recipes can inform coverage and validation contract T. |
| [M8: Implementation Slices](../modules/m08-implementation-slices.md) | Relevant guidance and examples support implementation of approved D, A, and T; catalog discovery must not expand the implementation scope. |
| [M9: Samples, Fixtures, and Documentation](../modules/m09-samples-fixtures-and-documentation.md) | Interaction and accessibility task scenarios, visual capture recipes, and source citations can support the review harness H. |
| [M10: Upstream Dependencies and Integration](../modules/m10-dependencies-and-integration.md) | No direct knowledge lookup is assumed. Integration may preserve references to the knowledge revisions used by the harness or assessment configuration. |
| [M11: Verification](../modules/m11-verification.md) | Versioned expectations, UIAutomation profiles, scenarios, and visual references selected through T can support verification. Human-only assessments remain with the designated reviewers; current-run results belong in execution evidence, not the catalog. |
| [M12: API, Code, and Compliance Review](../modules/m12-api-code-and-compliance-review.md) | Source citations, reviewed guidance, and reference contracts may support reviews. Compliance applicability and review decisions are not inferred from examples. |
| [M13: Readiness](../modules/m13-readiness.md) | No independent discovery is assumed. Readiness consumes evidence tied to approved requirements and their knowledge revisions rather than substituting a catalog lookup for a gate decision. |
| [M14: Authorized Delivery](../modules/m14-authorized-delivery.md) | No direct lookup is assumed. Delivery may retain knowledge provenance with the approved evidence, subject to the delivery-bundle contract. |

## M5: UX review catalogs

M5 needs three linked knowledge collections, not three independent platforms:

| Collection | Question answered |
| --- | --- |
| Design-system guidance | Which visual and design rules apply? |
| Interaction patterns | How should the control behave across actions and states? |
| Approved visual references | What appearance has been reviewed and accepted? |

These collections share source tracking, identifiers, versioning, review, publication, and retrieval.
The interaction catalog builds on the existing behavioral extraction and capability-mapping capabilities
rather than duplicating them.

### Design-system guidance catalog

**Sources:** Approved Windows/Fluent guidance, WinUI authoring and styling guidance, repository theme
resources and templates, and approved control specifications or design assets where available.
Source access and reuse must follow the source registry's restrictions.

An implementation is evidence of an existing choice, not proof that the choice is mandatory or correct.
Resource extraction must preserve names and relationships rather than treating a resolved color or size
as a universal constant across versions and themes.

**Construction:**

1. Register the source, authority, version, location, owner, access restrictions, and refresh policy.
2. Extract individual assessable rules rather than retaining only large document chunks.
3. Normalize concepts such as anatomy, typography, spacing, theming, iconography, motion, and customization.
4. Have a designated owner review meaning, applicability, and requirement strength.
5. Publish the approved revision while retaining superseded revisions for reproducibility.

An LLM can propose extractions, but it must not invent missing values or promote recommendations into
mandatory requirements.

**Rule record:**

| Field | Content |
| --- | --- |
| Identity | Stable rule ID and revision |
| Statement | The expected design property and rationale |
| Applicability | Relevant control capabilities, states, themes, and platform/version |
| Strength | Mandatory requirement or recommendation, with its authority |
| Source | Citation and the supporting passage or structured source location |
| Assessment | Design inspection, resource inspection, or runtime observation and the expected evidence |
| Exceptions | Approved deviations, rationale, owner, and scope |
| Publication state | Draft, reviewed, published, or superseded |

The result is a searchable collection of cited design rules. Whether a rule is adopted for a particular
control, and whether a finding blocks a gate, must follow the control and gate contracts.

### Interaction pattern catalog

**Sources:** Approved interaction specifications, authoritative control documentation, relevant source
locations, and reproducible observations of existing controls. Other frameworks provide comparative
evidence rather than automatic WinUI requirements.

**Construction:**

1. Identify control families and shared capabilities such as dialog dismissal, selection, editing, and navigation.
2. Describe scenarios as state transitions with observable outcomes.
3. Map framework-specific variants without discarding differences.
4. Attach documentation, source evidence, or versioned runtime observations.
5. Review and publish patterns, distinguishing adopted WinUI expectations from descriptive examples.

**Pattern record:**

| Field | Content |
| --- | --- |
| Identity and applicability | Pattern ID, revision, capabilities, and applicable variants |
| Precondition | Initial state, configuration, and relevant environment |
| Action | User input or other triggering action |
| Transition | Expected state change |
| Outcome | Observable result, including focus outcome where relevant |
| Exceptions | Cancellation, errors, and conditions that change or prevent the outcome |
| Evidence | Supporting citations or reproducible observations, labeled as documented, observed, or inferred |
| Adoption | Publication state and any references to control-specific decisions adopting the pattern |

For example, "Escape closes dialogs" is insufficient. A dismissal pattern must describe the conditions
under which dismissal is expected or prevented, the completion result, focus restoration, and unresolved
product decisions. The specific policy must come from the approved contract.

Compare observations against documented expectations. Preserve discrepancies for review rather than
automatically redefining expected behavior to match the implementation.
Executable drivers belong in tooling; knowledge entries can reference their versioned scenario recipes.

### Approved visual reference catalog

Maintain two reference types:

- **Design references:** Approved mockups, anatomy diagrams, measurements, and annotated assets expressing intent.
- **Runtime baselines:** Approved captures of an identified implementation in an identified environment.

A captured image is an observation. It becomes a baseline only after approval.
Existing control screenshots are not automatically approved or defect-free references.

**Construction:**

1. Define a capture recipe with control configuration, content, state, viewport, and steps to reach the state.
2. Select representative coverage from scenarios and risks, including relevant themes, scales, input states,
   text lengths, and layout directions.
3. Capture in a controlled Windows environment, stabilizing fonts, window dimensions, animations, and other
   relevant rendering conditions.
4. Attach implementation, environment, and recipe provenance.
5. Have a designated reviewer accept, reject, or annotate the candidate.
6. Publish an immutable approved baseline revision.

Do not require the full Cartesian product of every state and environment. Record why the chosen
combinations represent the control's scenarios and risks.

**Reference record:**

| Field | Content |
| --- | --- |
| Identity | Stable reference ID, revision, and reference type |
| Asset | Image or design asset and its source |
| Reproduction | Capture recipe and revision, or the originating design reference |
| Implementation | Source revision and binary identity for runtime baselines |
| Environment | Relevant OS, rendering conditions, theme, scale, locale, and dimensions |
| Approval | Reviewer, decision, and the approved scope |
| Relationships | Applicable design-rule IDs and interaction-pattern IDs |
| Variation | Allowed variation, annotated regions, and environment compatibility limits |

Measure repeated captures of unchanged content before selecting comparison tolerances.
Do not assume one blanket pixel-difference threshold is appropriate for every reference.
Baseline changes require review; the producing agent must not silently approve its own output.

### Consumption by M5

Retrieve a versioned review packet for the control's capabilities and review phase:

| Phase | Knowledge and assessment |
| --- | --- |
| Design review before G1 | Use applicable guidance, interaction expectations, and design references to assess proposed D. |
| Runtime review before G2 | Use the approved design and applicable runtime baselines to assess observed behavior and appearance in P. |

For example, design review establishes the intended focus-restoration behavior. Runtime review assesses
whether P implements that approved behavior.

Catalog knowledge does not replace D or the control's approved scope.
Review findings and current-run screenshots are payload-specific execution evidence. They are separate
from reusable catalog entries; promoting an observation into a baseline requires explicit review.

## M6: Accessibility review catalogs

M6 needs three linked knowledge collections that reuse the same source registry, versioning, publication,
retrieval, and review-rule model as M5:

| Collection | Question answered |
| --- | --- |
| Accessibility requirements | Which accessibility requirements apply to this control and its scenarios? |
| UIAutomation semantic profiles | What accessible structure, properties, patterns, and events should the control expose? |
| Assistive-technology task scenarios | Can users complete the intended tasks and obtain the necessary information through the supported access methods? |

These are knowledge collections, not a claim that accessibility can be fully checked by an LLM or an
automated scanner. Screenshots cannot establish accessible semantics or successful assistive-technology use.

### Accessibility requirements catalog

**Sources:** Authoritative Windows accessibility guidance, UIAutomation documentation, repository
control-authoring guidance, approved accessibility specifications, and applicable organizational standards.
Record the version and authority of each source. Do not assume that every criterion from a web standard
applies unchanged to a native desktop control.

**Construction:**

1. Register approved sources and distinguish mandatory requirements, recommendations, and examples.
2. Extract assessable requirements with citations, rationale, and applicability conditions.
3. Map each requirement to control capabilities, states, and user tasks.
4. Reference shared M5 rules for overlapping concerns such as focus visibility, themes, contrast, and text
   scaling rather than creating conflicting copies.
5. Have a designated accessibility owner review the mapping and assessment method.
6. Publish the reviewed revision with explicit exceptions and supersession history.

Use the shared rule record defined for design-system guidance, with additional accessibility context:

| Field | Content |
| --- | --- |
| Source criterion | The exact guideline or criterion identifier, source version, and supporting citation |
| Capability and task | The relevant capability, task, and barrier addressed |
| Applicability | Control role, state, access method, platform, and conditions under which the requirement applies |
| Expected outcome | The information or functionality the user must be able to access |
| Assessment boundary | What can be checked statically, through runtime automation, or only through human assessment |
| Relationships | Shared UX rules, UIAutomation profiles, task scenarios, and control-specific adoption decisions |

For example, a keyboard-access requirement should identify the operation and its expected outcome.
The presence of a focusable element alone does not demonstrate that the operation can be completed.
M12 determines applicable compliance review obligations; catalog entries alone do not establish compliance.

### UIAutomation semantic profile catalog

**Sources:** UIAutomation control-type, property, pattern, and event documentation; WinUI AutomationPeer
guidance; approved control contracts; and reproducible observations of relevant implementations.
Treat observed exposure as evidence, not as the authority for what the control must expose.

**Construction:**

1. Map control capabilities and composition to appropriate UIAutomation control types and semantics.
2. Identify required, conditional, and optional patterns from authoritative guidance and the control's
   intended behavior. Record the applicability conditions rather than assigning every pattern to every control.
3. Describe accessible tree structure, names, relationships, properties, and state transitions.
4. Define relevant event expectations and lifecycle behavior, including virtualization where applicable.
5. Cross-check the profile against A, D, and the accessibility requirements; resolve discrepancies through review.
6. Publish a reviewed profile revision for design assessment and runtime comparison.

**Semantic profile record:**

| Field | Content |
| --- | --- |
| Identity and scope | Profile ID, revision, control capabilities, variants, and applicable platform versions |
| Structure | Expected roles, parent/child relationships, and relevant raw, control, or content view distinctions |
| Properties | Accessible name and labeling rules, state/value information, and other applicable properties |
| Patterns | Required, conditional, or optional patterns with rationale and source citations |
| Transitions and events | Expected semantic changes and relevant notifications, with conditions and justified ordering constraints |
| Lifecycle | Expectations during creation, removal, recycling, and virtualization where applicable |
| Assessment | Reproducible inspection/interaction recipes and the observations needed to assess conformance |
| Provenance and review | Supporting sources, implementation observations, reviewers, and publication state |

Do not require a custom AutomationPeer when composition or an existing peer already supplies the required
semantics. Assess the exposed behavior rather than prescribing an implementation unnecessarily.

For a grid, visual selection alone is insufficient: the applicable selection semantics must be exposed.
Grid, Table, Selection, and virtualization-related patterns must be selected according to the actual
control contract and authoritative applicability rules.

Compare semantic expectations rather than requiring identical runtime IDs across independent sessions
or assuming that all virtualized items are always realized in the accessible tree.
Event requirements must be supported by a contract, not inferred from one incidental event trace.

### Assistive-technology task scenario catalog

**Sources:** Approved user scenarios, accessibility requirements, reviewed interaction patterns,
authoritative assistive-technology guidance, and repeatable assessment procedures.
Use the interaction catalog's actions and outcomes rather than independently redefining the control's behavior.

**Construction:**

1. Identify tasks and information that must remain available through the supported access methods.
2. Define keyboard-only tasks and applicable assistive-technology tasks, starting with Narrator where relevant.
3. Record the starting state, data, focus position, environment, settings, and reproducible steps.
4. Define observable task outcomes and the information the user must receive, including recovery and dismissal
   paths where applicable.
5. Identify which observations can be automated and which require a trained human assessor.
6. Review and publish the procedures, including known limitations and supported environment versions.

**Task scenario record:**

| Field | Content |
| --- | --- |
| Identity and relationships | Scenario ID, revision, user task, related interaction patterns, requirements, and semantic profiles |
| Environment | Windows and assistive-technology versions, locale, keyboard layout, relevant settings, and control configuration |
| Preconditions | Initial data, state, focus position, and access method |
| Procedure | Reproducible user actions and checkpoints |
| Expected information | Meaning, role, state, and relationships that must be available to the user |
| Outcome | Expected task completion, focus outcome, cancellation, and recovery behavior |
| Assessment method | Automated checks, human observations, and limitations of each |
| Publication | Sources, review decision, applicability, and version history |

Avoid requiring identical spoken wording across Narrator versions, languages, or verbosity settings unless
an explicit requirement justifies it. Assess whether the required meaning and functionality are available.
A successful UIAutomation query is not proof that a Narrator user can understand and complete the task.

The catalog stores reusable procedures, not current-run pass/fail results. Assessment evidence, findings,
and any recordings belong to the execution record for the tested payload and environment.

### Consumption by M6

Retrieve a versioned accessibility review packet for the control's capabilities and review phase:

| Phase | Knowledge and assessment |
| --- | --- |
| Design review before G1 | Use applicable requirements, semantic profiles, and task scenarios to assess the planned experience in D and UIAutomation contract in A. |
| Assessment/retest before G2 | Inspect and exercise P using the approved expectations and assessment procedures, including required human evaluation. |

Maintain traceability from an adopted requirement to its profile/scenario, assessment method, and evidence.
A change to the control contract, accessible structure, or relevant platform assumptions must trigger an
impact assessment; the gate contracts will define which reviews and evidence become stale.

Automated results and human assessments must remain distinguishable. An unperformed human task is pending,
not passed. Record the reason and authorized decision for non-applicability.
Retesting should address the original finding and the affected scenarios.
Neither automated scans nor one successful screen-reader task establish complete accessibility conformance.

## Shared construction and publication

The proposed initial implementation is Git-backed structured records with Markdown explanations and
versioned assets, or an approved artifact store for images. The final formats and storage remain open.

The shared pipeline should:

- Validate record schemas, identifiers, source links, and cross-catalog relationships.
- Preserve authority, provenance, applicable versions, and distinctions between facts and recommendations.
- Review candidate entries before publication and retain superseded revisions.
- Support metadata filtering and text search; add embeddings only if retrieval evaluation demonstrates a need.
- Resolve capabilities to applicable rules, interaction patterns, capture recipes, approved references,
  UIAutomation semantic profiles, and assistive-technology task scenarios.
- Keep publication approval separate from adoption by a control and from factory gate approval.

The shared review-rule model should support applicability, requirement strength, expected outcomes,
assessment methods, evidence requirements, and approved exceptions. Overlapping concerns, such as focus
or high contrast, should reference shared rules rather than conflicting copies.
M5 and M6 should share rule identities while preserving their different assessment responsibilities.

Start with one dialog-like control and curate applicable scenarios such as default, focused, disabled,
long-content, theme-change, and dismissal behavior. Include keyboard-only and applicable Narrator tasks,
the relevant UIAutomation profile, and focus-restoration expectations.
Evaluate source grounding, rule applicability, retrieval relevance, capture repeatability, semantic
observability, task-procedure reproducibility, and the approval process before expanding.
These are proposed pilot boundaries, not completed catalog contents or selected tooling.

## Contracts and tools

Define capability contracts using the
[shared contract structure](../winui-control-software-factory.md#next-contracts-and-tools).
Record tool requirements and selections in the [tool catalog](../tools/tool-catalog.md).

## Open decisions

- Select the first control family, approved sources, and supported source versions.
- Define knowledge schemas, provenance, refresh, conflicting-evidence handling, and publication policy.
- Define request-specific context card structure and retrieval evaluation criteria.
- Define catalog access, usage guidance, and the first curated dataset before broad collection.
- Define ownership and conflict resolution for design rules, interaction expectations, and baseline approval.
- Define capture environments, comparison tolerances, and visual-reference version compatibility.
- Select applicable accessibility authorities, semantic-profile variants, and supported assistive-technology environments.
- Define human assessment ownership, evidence requirements, non-applicability decisions, and retest policy.
- Confirm provisional module mappings as each module contract is discussed.
