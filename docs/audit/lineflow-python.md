# Python Lineflow developer audit

The first useful module requires one Python file, byte-oriented Python knowledge,
Processor/Input/Output/handles, and a configured CPython runtime with the
PythonProcessor plugin available. Qt, CMake and native compilation are unnecessary
for an inline module. The shortest audited example has one handler returning bytes;
Property adds typed defaults, validation and generated settings-form metadata.

Read [Python and Codeflow](../python-and-codecs.md) first, then
[processing boundaries](../lineflow-boundaries.md), and
[terminal processing](../terminal-processing.md) when assigning Rx/Tx. The
[Lineflow editor](../lineflow-editor.md) describes publication and composition.
The distinction between an inline draft, published workspace Codeflow and terminal
Inplace selection adds conceptual cost beyond writing a transformation.

## Practical API assessment

Bytes/bytearray/memoryview preserve NUL and avoid accidental text decoding.
A returned bytes value means one packet, None means no output, and a list permits
explicit packet splitting. Empty bytes remain a real packet. Explicit emit and
returned packets cannot be mixed in one invocation. Paired 2x2 ports require rx/tx
flow declarations; descriptors determine port ordering. All ten requested scenarios
are implemented in [examples](../../tools/benchmarks/AuditLineflow).

State initialization belongs in start, cleanup in stop; overriding __init__ is
rejected by the host. Instance state is independent while imports/interpreter are
shared within a diagram. Descriptor defaults and immutable active configuration
are useful safeguards. Parameters are scalar declarative fields rather than an
arbitrary recursive GUI schema. Complex protocol state still needs explicit code.

Errors surface through exceptions and ctx.log. Source Check/Test and traceback
filenames are useful; a supported public standalone runner would improve ordinary
editor/debugger workflows (LF-04). The audit reuses the repository's existing
protocol test client rather than inventing a replacement host. That client is test
infrastructure, not a supported SDK export.

ctx.create_task and ctx.timer provide owned asynchronous work; plain background
threads and arbitrary asyncio tasks bypass that ownership. A blocking handler or
extension can stall all occurrences in the diagram host. Native children and
process cancellation have distinct lifetime guarantees. Separate process execution
contains interpreter failure but is not a security sandbox (LF-06).

Packet output quotas do not enforce an overall Python heap quota. The delimiter
and binary examples explicitly bound retained state at 64 KiB; real protocols also
need a deliberate overflow/resynchronization policy (LF-03). The examples discard
no bytes except where their filter/framing semantics explicitly require it.

## Measured evidence and limits

[Comparison](lineflow-comparison.md) contains per-case latency percentiles,
throughput, working-set memory, source counts and reproduction commands.
Tests cover binary NUL, split frames, filtering, parameter override, both duplex
ports, checksum valid/invalid input and diagnostic log/error delivery. No device,
network, plugin installation or production source modification was used. These
short fixtures do not establish soak stability or arbitrary third-party extension
compatibility. The [separate embedded comparison](performance.md) measures pass-through workloads with a different harness.

## Before/after guidance

Existing bounded accumulation requires each author to maintain a tail and check
its size:

```python
if len(self.pending) + len(data) > 65536:
    raise ValueError("buffer limit")
self.pending += data
```

A proposed SDK buffer could centralize the invariant:

```python
# Proposed, not currently available.
self.pending = BoundedFrameBuffer(max_bytes=65536)
return self.pending.feed_until(data, delimiter=b"\n", include_delimiter=True)
```

This should remain an explicit stateful node operation, preserving packet/stream
boundaries and overflow diagnostics. Registration and scalar settings are already
substantially simpler than native authoring; adding decorators without reducing
lifecycle or testing work would have limited benefit.
