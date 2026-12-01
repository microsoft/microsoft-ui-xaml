# Knowledge Catalog

**Status:** Working placeholder. The capability outline reflects the M1 discussion.
Detailed contracts, source selections, storage, and tools remain to be defined.

[Factory overview](../winui-control-software-factory.md) | [M1: Intent and Scope](m01-intent-and-scope.md)

## Purpose and boundary

Provide reusable reference knowledge about controls across frameworks, starting with existing WinUI options.
The catalog describes available capabilities and behavior; M1 determines which capabilities belong in the
requested control's scope.

Shared collection, normalization, evaluation, and publication are separate from per-request retrieval.
A context card supports the scenario baseline S; it does not replace S or its approval.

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

## Contracts and tools

Define capability contracts using the
[shared contract structure](../winui-control-software-factory.md#next-contracts-and-tools).
Record tool requirements and selections in the [tool catalog](tool-catalog.md).

## Open decisions

- Select the first control family, approved sources, and supported source versions.
- Define knowledge schemas, provenance, refresh, conflicting-evidence handling, and publication policy.
- Define request-specific context card structure and retrieval evaluation criteria.
- Define catalog access, usage guidance, and the first curated dataset before broad collection.
