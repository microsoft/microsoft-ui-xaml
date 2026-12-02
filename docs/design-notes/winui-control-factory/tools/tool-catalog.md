# Tool Catalog

**Status:** Placeholder. No factory tool selections or implementations are finalized.

[Factory overview](../winui-control-software-factory.md) | [Knowledge catalog](../knowledge/knowledge-catalog.md)

## Purpose and boundary

Inventory the capabilities required by module contracts and map them to candidate and selected tools.
Separate capability requirements from product choices. One module may use several tools, and a shared
tool may support several modules.

This catalog does not grant tool permissions or imply one AI agent per module.

## Planned entry structure

| Field | Detail to capture |
| --- | --- |
| Capability and consumers | The operation required and the modules or catalog activities that need it |
| Contract | Input/output formats, evidence, errors, and version compatibility |
| Candidate or selected tool | Alternatives considered and the selection decision, when made |
| Execution environment | Local, service, or Windows worker requirements |
| Access and effects | Credentials, data boundaries, read/write effects, and required approvals |
| Reliability | Timeouts, cancellation, bounded retries, and duplicate-effect prevention |
| Traceability and ownership | Invocation evidence, artifact identity, maintenance owner, and tool version |

## Module and knowledge-catalog mappings

To be populated as the individual contracts are discussed.
The [module inventory](../winui-control-software-factory.md#module-inventory) links all M1-M14 documents.
The [knowledge catalog capability outline](../knowledge/knowledge-catalog.md#capability-outline) lists shared knowledge needs.

## Open decisions

- Establish initial capability requirements from M1, M2, and G0.
- Identify existing repository tools before proposing new tooling.
- Select orchestration, storage, integration, and worker technologies only after their requirements are clear.
