# C++ Lineflow developer audit

The public native boundary is the header-only Processor QObject ABI plus
ProcessorCatalog metadata/factories. A minimal synchronous transformation requires
configuration(), accept() and cancel(); duplex processors also declare immutable
port counts. Qt byte containers, QObject thread affinity, callbacks, ownership and
C++20 are prerequisites. Installing an actual plugin additionally requires the
plugin SDK, matching compiler/Qt ABI and registration/package metadata.

Read [processing core](../processing-core.md), [plugins](../plugins.md),
[processing boundaries](../lineflow-boundaries.md) and
[terminal worker execution](../terminal-worker-execution.md). The contract is
precise but much broader than the one-line transformation a new author wants.
The isolated [C++ example](../../tools/benchmarks/AuditLineflow/LineflowExamples.cpp)
compiles against public headers and Qt only; it does not link a private Core copy.

## Contract and misuse risks

Whole owned QByteArray packets retain arbitrary bytes and ports. Accepted input
requires exactly one completion, even if buffering produces zero outputs.
WouldBlock/Rejected consume nothing and must not invoke callbacks. Output may be
multiple packets. Native payload/error strings must own heap storage across plugin
unload; convenient literal/fromRawData returns can violate the documented contract.
Registry forwarding performs defensive owning copies. These copies protect plugin
lifetime and must not be removed merely from microbenchmark evidence.

Callbacks run on the owning QObject thread. Worker results must return with
context-bound connections. Cancellation suppresses publication immediately but
acknowledges only after all owned workers stop; resetting a generation alone is
insufficient. These are sound lifecycle guarantees, but easy to implement
incorrectly in each small processor. LF-02 proposes a public synchronous adapter;
the existing internal SyncProcessorNode is not an external extension point.

Native configuration uses QVariantMap with Type.settingsSchema/defaults/create.
Generated forms exist, but descriptor construction and implementation validation
can diverge. LF-05 proposes one native parameter definition feeding both. Current
public APIs already support all ten transformations; no production API change was
necessary. The example's setPrefix is an ABI-level parameter demonstration, not
an end-to-end settings-form/plugin publication test.

C++ code shares the application address space: an invalid pointer or blocking call
has broader impact than a terminated Python helper. The API does not automatically
bound arbitrary provider-owned buffers. Both delimiter and length-frame modes
explicitly cap retained input at 64 KiB and preserve partial state across calls.
Native diagnostics() supplies a bounded latest error in the example; real modules
must define meaningful diagnostic retention rather than log every packet.

## Verification and measurement

The standalone Release executable tests all ten modes, binary NUL, split frames,
filtering, prefix override, duplex port mapping, valid/invalid checksum,
diagnostic errors and cancellation/rejected-after-stop. Explicit if/return checks
remain active under NDEBUG. It was formatted with repository clang-format and
built with MSVC 19.44, Qt 6.12.0, C++20 and /O2.

[Comparison](lineflow-comparison.md) gives raw result links and exact limitations.
Native direct calls omit graph scheduling, registry wrappers and plugin loading;
Python round trips include the helper protocol. Aggregate native file counts
include the shared ten-mode class and verification harness. A one-file native
ABI fixture does not establish one-file distributable plugin onboarding cost.
This standalone fixture excludes external plugin packaging, real terminals, GUI and networking.

For debugging, native modules can use an ordinary C++ debugger and synchronous
fixtures without an application window. Plugin lifetime defects require integration
coverage; ABI-only unit probes cannot prove unload safety. A minimal supported
plugin template and a public processor fixture would reduce dependence on internal
repository tests (LF-04). Retain cancellation/backpressure/lease tests when changing
any of these boundaries.
