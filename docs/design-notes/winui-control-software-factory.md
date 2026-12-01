# WinUI Control Software Factory

- [Purpose and scope](#purpose-and-scope)
- [Document set](#document-set)
- [Proposed workflow](#proposed-workflow)
- [Workflow walkthrough](#workflow-walkthrough)
- [Module inventory](#module-inventory)
- [Artifact vocabulary](#artifact-vocabulary)
- [Decision gates](#decision-gates)
- [Next: contracts and tools](#next-contracts-and-tools)
- [Repository references](#repository-references)

## Purpose and scope

Build a repeatable software factory for developing controls contributed directly to
`microsoft/microsoft-ui-xaml`. The factory must support both small controls, such as a message-box-style
experience, and complex controls, such as a data grid.

The intended workflow covers requirements, feasibility, design, implementation, verification, review,
authorization, and delivery. It includes feedback loops rather than assuming that each activity succeeds
on its first attempt.

**Status:** Working draft. This document captures the supplied workflow as the discussion baseline.
Module contracts, tool selections, execution ownership, and detailed gate policies remain to be defined.
The explanatory inventories below do not replace or extend the diagram's approval requirements.

## Document set

This overview and the original workflow diagram are the entry point for the factory design.
Each module has a linked working document in the [module inventory](#module-inventory).
The module documents are placeholders for contract and tool discussions, not finalized specifications.

Shared capabilities have separate documents:

- [Knowledge catalog](winui-control-factory/knowledge-catalog.md): reference sources, API and behavior
  knowledge, capability mappings, context generation, and retrieval quality.
- [Tool catalog](winui-control-factory/tool-catalog.md): required tool capabilities and their eventual
  mapping to module responsibilities.

## Proposed workflow

The following is the original supplied diagram. Its module identifiers and repeated module labels are
preserved. A module identifier represents a responsibility; it does not imply a separate AI agent.

![WinUI control software factory workflow, from control request through design, implementation,
verification, authorized delivery, and findings-driven re-entry.](../images/winui-control-software-factory-workflow.png)

[Open the original workflow diagram](../images/winui-control-software-factory-workflow.png).

## Workflow walkthrough

### Intent, scope, and feasibility

The entry point is a **control request plus profile/context**.

- **M1: Intent and Scope** produces the scenario baseline, **S**.
- **M2: Deliverability and Feasibility** produces the approach and dependencies, **F**.
- Draft scenarios flow from M1 to M2; constraints can feed back into M1.
- **G0** requires approval of both S and F before the downstream work proceeds.

### Design, engineering contract, and validation planning

After G0, the workflow branches into design, draft scenario coverage, and compliance preparation.

- **M3: Functional + UX design** produces behavior and visuals, **D**.
- **M4: API / IDL / LLD** produces the engineering contract, **A**, with contract feedback to M3.
- **M5: UX design review** reviews the proposed experience.
- **M6: A11y design review** reviews accessibility, including UIA contract updates from M4.
- **M7: Draft scenario coverage** develops the initial coverage plan.
- **M7: Validation contract** consolidates the validation contract, **T**.
- **M12: Public API review** provides the public API review path.
- **M12: Compliance preparation** begins preparing for downstream compliance evidence.
- **G1** joins the design-stage paths and requires approved D, A, and T.

The precise inputs, required approvals, and completion conditions for each review will be defined in
the module contracts and gate policies.

### Implementation and integration

After G1, the workflow branches into implementation, upstream dependency handling, and the review harness.

- **M8: Implementation slices** produces candidate changes, **C**.
- **M9: Samples / fixtures / docs** produces the review harness, **H**.
- **M10: Upstream dependencies** supplies a producer package or an explicit not-applicable receipt.
- **M10: Integrated payload** combines source, packages, and build output into **P**.
- **M12: Code review** reviews the candidate changes and contributes to readiness.

### Verification and readiness

The integrated payload feeds the runtime assessment paths.

- **M11: Verification** covers functional, API, and performance verification.
- **M5: UX runtime review** evaluates the implemented experience.
- **M6: A11y assessment / retest** evaluates accessibility in the implementation.
- **Consumer validation** runs when required.
- **M12: Compliance evidence** supplies the applicable compliance evidence.
- **G2 / M13** evaluates readiness for the same payload P.

Code review and the runtime assessment paths converge at readiness. Failed or incomplete readiness
feeds the findings and impact router.

### Authorization and delivery

Readiness is followed by a separate **Authorize next effect?** decision.

- With permission, **M14: Authorized delivery** performs the authorized delivery action.
- If permission is missing, the workflow persists a checkpoint while the session obtains a decision.
- An authorized resume returns to the authorization decision.
- **M14: Post-merge / payload check** checks the delivered result.
- Successful delivery produces the **ControlDeliveryBundle**.
- A delivery mismatch feeds the findings and impact router.

The exact meaning of a delivery action, its authorization scope, and its post-delivery checks remain
contract decisions. Readiness alone is not delivery authorization.

### Findings and re-entry

The **Findings + impact router** routes work back to the responsible stage:

- **Scope / dependency:** Re-enter M1 / M2 for a new scope or dependency revision.
- **Design / contract:** Re-enter M3 / M4 for a new design or API revision.
- **Implementation:** Re-enter M8 / M9 for an owned product or harness fix.

The router can also produce a **scoped learning candidate**. How such a candidate is reviewed and adopted
remains to be defined; its presence does not authorize automatic changes to the factory.

## Module inventory

This inventory makes the diagram searchable without changing its identifiers.

| Identifier | Responsibility shown in the workflow |
| --- | --- |
| [M1](winui-control-factory/m01-intent-and-scope.md) | Intent and scope |
| [M2](winui-control-factory/m02-deliverability-and-feasibility.md) | Deliverability and feasibility |
| [M3](winui-control-factory/m03-functional-and-ux-design.md) | Functional and UX design |
| [M4](winui-control-factory/m04-api-idl-and-low-level-design.md) | API, Interface Definition Language (IDL), and low-level design (LLD) |
| [M5](winui-control-factory/m05-ux-review.md) | UX design review and UX runtime review |
| [M6](winui-control-factory/m06-accessibility-review.md) | Accessibility (A11y) design review and implementation assessment/retest |
| [M7](winui-control-factory/m07-validation-contract.md) | Draft scenario coverage and validation contract |
| [M8](winui-control-factory/m08-implementation-slices.md) | Implementation slices |
| [M9](winui-control-factory/m09-samples-fixtures-and-documentation.md) | Samples, fixtures, and documentation |
| [M10](winui-control-factory/m10-dependencies-and-integration.md) | Upstream dependencies and integrated payload |
| [M11](winui-control-factory/m11-verification.md) | Functional, API, and performance verification |
| [M12](winui-control-factory/m12-api-code-and-compliance-review.md) | Public API review, code review, compliance preparation, and compliance evidence |
| [M13](winui-control-factory/m13-readiness.md) | Readiness evaluation at G2 |
| [M14](winui-control-factory/m14-authorized-delivery.md) | Authorized delivery and post-merge/payload check |
| Unnumbered | Consumer validation, authorization, checkpoint/resume, findings routing, and learning candidates |

## Artifact vocabulary

These are the names in the supplied workflow, not finalized schemas.

| Artifact | Meaning in the diagram |
| --- | --- |
| Control request + profile/context | Initial request and the context used to interpret it |
| S | Scenario baseline |
| F | Feasibility approach and dependencies |
| D | Behavior and visuals |
| A | Engineering contract |
| T | Validation contract |
| C | Candidate changes |
| H | Review harness: samples, fixtures, and documentation |
| Producer package or N/A receipt | Upstream dependency output or explicit indication that it does not apply |
| P | Integrated payload: source, packages, and build |
| ControlDeliveryBundle | Final delivery output after the post-merge/payload check |
| Finding | Feedback routed to the responsible stage |
| Scoped learning candidate | Proposed learning from execution, subject to a future adoption policy |

## Decision gates

| Decision | Label or behavior in the diagram | Policy still to define |
| --- | --- | --- |
| G0 | AND: Approve S + F | Required approvers, feasibility evidence, and unresolved-constraint handling |
| G1 | AND: Approved D + A + T | Required design reviews, consistency checks, and experimental versus stable API treatment |
| G2 / M13 | AND: Readiness for the same payload P | Required evidence, blocking findings, applicability, and payload identity |
| Authorization | Authorize the next effect or persist a checkpoint | Permission scope, decision owner, expiry, and resume checks |
| Post-merge / payload check | Produce the delivery bundle or route a mismatch | Delivered-payload identity and required revalidation |

## Next: contracts and tools

The next pass will define each module and supporting activity using the same contract structure:

| Contract field | Questions to resolve |
| --- | --- |
| Purpose and boundary | What does this step own, and what is explicitly outside its scope? |
| Inputs and prerequisites | Which artifact revisions, context, and approvals must exist? |
| Outputs | What structured result and evidence does the step produce? |
| Completion and applicability | What constitutes completion, failure, blockage, or justified non-applicability? |
| Execution owner | Which work belongs to a human, an agent, deterministic code, or a combination? |
| Tools and environment | Which repository tools, external services, Windows workers, and capabilities are required? |
| Permissions | Which effects are allowed, and which require explicit authorization? |
| Failure and recovery | How are retries bounded, failures reported, cancellation handled, and work resumed safely? |
| Invalidation | Which changes invalidate this step's results or downstream approvals? |
| Traceability | How are inputs, decisions, artifacts, and execution evidence connected? |

Cross-cutting decisions to resolve alongside the individual contracts:

- Control profiles and how they change required work for small and complex controls.
- Artifact schemas, revisions, storage, and the identity of payload P.
- Gate states, approval ownership, and evidence applicability.
- Findings severity, impact routing, and downstream invalidation.
- Build and test worker isolation, exact-binary staging, and evidence collection.
- Execution limits, checkpoint storage, permissions, and audit records.
- Orchestration technology, including whether Microsoft Agent Framework meets the contracts.

The proposed discussion order is M1 and M2 with G0, then design and validation with G1,
implementation and integration, readiness, and finally authorization and delivery.
Tool selection will follow the capability requirements rather than assuming one tool or agent per module.

## Repository references

- [Authoring a new XAML control](../how-to-author-a-xaml-control.md)
- [Controls developer guide](../building/controls-developer-guide.md)
- [API review for WinUI](../api-specs/api-review-process.md)
- [Test code in WinUI](../testing/test-code-in-WinUI.md)
