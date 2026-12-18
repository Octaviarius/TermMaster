# Packet processing

A Processor accepts an owned byte packet and can publish zero, one or multiple packets, including asynchronous output.

## Handle completion and cancellation

Invocation completion and later autonomous output are distinct. Cancellation must stop owned work before acknowledgement.

## Preserve packet boundaries

**Executors preserve packet boundaries.** Codecs normally process one invocation as a complete packet and never silently join transport reads. Use an explicitly configured Framer to establish messages.

## Set up terminal processing

1. Open the selected terminal's Processing controls.
2. Choose **Bypass** to pass bytes unchanged, or **Lineflow** to select a paired diagram.
3. Select a saved workspace block or edit the terminal-local Inplace diagram.
4. Apply the containing draft. Start the connection explicitly when ready.

Only paired 2 × 2 diagrams are terminal root selections. Single-line blocks remain available inside their Rx or Tx lanes. The [Lineflow guide](help:processing.lineflow) covers creation, placement, reuse and verification.

## Choose basic processors

Bypass passes unchanged packets. Bypass (Duplex) passes two independent lanes. Stub drops traffic; Gate optionally suppresses packets and defaults to open.

## Related topics

- [Lineflow](help:processing.lineflow)
- [Framing](help:processing.framing)
- [Codecs and envelopes](help:processing.codecs)
- [Timestamp templates](help:processing.timestamp)
- [Parameter reference](help:processing.nodes)
