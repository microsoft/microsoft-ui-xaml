# M1: Intent and Scope

**Status:** Working placeholder. The discussion boundary below is captured; the detailed contract and tools
remain to be defined.

[Factory overview](../winui-control-software-factory.md)

## Responsibility

Clarify the requested control's purpose, users, scenarios, priorities, constraints, and non-goals.
Use reference knowledge to identify existing WinUI reuse options and capability gaps without treating
every discovered feature as a requirement. Produce the scenario baseline, S, for G0 with M2.

The [knowledge catalog](../knowledge/knowledge-catalog.md) describes available capabilities and reference behavior.
M1 uses that knowledge to determine the requested scope. Shared catalog preparation is separate from
per-request scope work; a generated context card does not replace S or its approval.

## Contract

Define the contract using the [shared contract structure](../winui-control-software-factory.md#next-contracts-and-tools).
Include requirement provenance, confirmed versus assumed constraints, unresolved questions, reuse candidates,
explicit exclusions, and observable scenario outcomes.

## Tools

Required capabilities and tool selections will be recorded in the [tool catalog](../tools/tool-catalog.md).
Knowledge retrieval and request-specific context generation are supporting capabilities, not scope approvers.

## Open decisions

- Define the control request/profile format and the schema for S.
- Define clarification, scope approval, and handoff to M2, including constraint feedback.
