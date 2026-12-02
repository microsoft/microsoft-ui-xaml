# M14: Authorized Delivery

**Status:** Placeholder. Detailed contracts and tool selections are pending.

[Factory overview](../winui-control-software-factory.md)

## Responsibility

Perform the authorized delivery action after readiness and a separate authorization decision.
Check the post-merge/delivered payload and produce the ControlDeliveryBundle, or route a delivery mismatch.

## Contract

Define authorized-delivery and post-merge/payload-check activities using the
[shared contract structure](../winui-control-software-factory.md#next-contracts-and-tools).

## Tools

Required capabilities and tool selections will be recorded in the [tool catalog](../tools/tool-catalog.md).

## Open decisions

- Define delivery actions, permission scope, and safe checkpoint/resume behavior.
- Define delivered-payload checks, revalidation, and the ControlDeliveryBundle schema.
