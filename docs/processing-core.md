# Processing core

`Processor` is the shared asynchronous byte processing contract. Native elementary
processors, Lineflow and the delivered Codeflow provider implement this interface.
Codeflow supports a diagram-owned Python process and experimental embedded execution. See
[Python processors](python-and-codecs.md). The original core milestone introduced
no interpreter or script execution; those capabilities belong to FLOW-6.

The [Lineflow C++ node SDK](cpp-node-sdk.md) maps Python-style declarations
onto this contract and supports asynchronous output admission. The
[paired recipes](../examples/LineflowNodes/README.md) cover ordinary handlers,
threads, coroutines and composition.

The core is independent of terminal widgets and transports. Workspace definitions
are reusable configuration, while each instantiated pipeline owns separate stream
state. Terminal selection uses one 2x2 instance for both directions; reusable 1x1
compositions remain available as children. The [workspace Lineflow editor](lineflow-editor.md) edits reusable definitions
through the catalog; it does not instantiate processing runtimes.

Terminal execution instantiates an entire selected Lineflow on one processing
worker. Its elementary and nested nodes share that worker; there is no automatic
thread per child node. The Processor interface still permits synchronous,
event-loop-driven or internally worker-backed implementations. See
[terminal worker execution](terminal-worker-execution.md) for ownership and teardown.

```mermaid
flowchart LR
    W[Workspace processor files] --> R[Host processor registry]
    R --> P[Validated immutable preparation]
    P --> Root[Terminal Lineflow instance: two lanes]
    Root --> N[Native and nested Processor instances]
    F[Codeflow Python provider] -->|Same Processor contract| N
```

## Paired native families

Six separate family classes own shared and directional parameter descriptors:
Length, Checksum, Stuffing, HEX, Base64 and Compression. `Codec::Definition` is a
family-agnostic schema/factory helper. It assembles a direct, inverse or duplex
schema before generated form construction. Only parameter-specific variants such
as Length Fixed/Varint use form discriminators; the operation is a fixed catalog
creation choice. The SDK and processor ABI are unchanged.

```mermaid
flowchart LR
    F[Separate family descriptor] --> C[Common parameters]
    F --> D[Direct parameters and factory]
    F --> I[Inverse parameters and factory]
    C --> H[Generic descriptor assembly]
    D --> H
    I --> H
    H --> U[Unary catalog entry: selected fields and one implementation]
    H --> B[Codec catalog entry: common plus both directional fields]
    B --> R[Generic Codec]
    R --> X[Inverse implementation on port 0]
    R --> Y[Direct implementation on port 1]
```

The generic Codec owns independent children and remaps their local port zero to
the selected Codec port. It forwards complete owned packets and preserves multiple
outputs, per-port backpressure, same-port reentry rejection and cross-port progress.
An error stops new input on both ports, while accepted peer invocations still
complete. Cancellation immediately suppresses publication and waits for both child
acknowledgements; it does not assume that all future children are synchronous.

## Contract and ownership

`Processor::Chunk` owns one complete `QByteArray` packet and a zero-based `port`
index. There is no stream-chunk flag. Executors preserve each packet as one
invocation, including empty packets. Buffering and deliberate packet splitting
belong to individual configured nodes. Processor input/output counts are immutable for an instance
and described in catalog metadata without creating a runtime. Native and provider
processors support 1 to 32 ports on each side; Lineflow supports 1x1 and 2x2. NUL
bytes remain bytes; an empty packet is an explicit output. Transport read chunks
become input packets but do not imply protocol-message boundaries. Delimiter Framer, Timed Framer and Pattern Framer explicitly
accumulate those packets into protocol frames. An accepted invocation can produce zero, one or many
outputs followed by exactly one completion. A stateful framer completes an input
that only extends its buffer without producing output. `WouldBlock` and `Rejected`
consume nothing and do not invoke callbacks. Input acceptance is not delivery to
a device.

All calls and callbacks run on the processor QObject thread. Workers post through
context-bound queued connections. A consumer allows one active invocation per input port;
Lineflow permits one accepted invocation per stage input and preserves each input's FIFO.
An asynchronous child's output can advance through later stages and reach the
consumer before that child completes. Each root invocation completes after its descendant stages and queued work drain. A later error or cancellation suppresses future callbacks;
already emitted prefixes cannot be rolled back.

The queued pump has a finite event budget and retries a temporarily blocked child
in a later event-loop turn. Output callbacks have no per-output credit.
`maxChunks` bounds resident queued work, rather than the cumulative number of
fragments in a streamed invocation. Queued bytes remain bounded by `maxBytes`;
each child invocation and the final root output also have cumulative `maxBytes`
limits. Their emission counters are bounded by `max(maxBytes, maxChunks)`, including
empty chunks, so draining the queue cannot permit unlimited zero-byte emissions.
Overflow fails and cancels the composition. Pass-through stages do not divide the
maximum payload size by pipeline depth.
Native plugin code is trusted to bound its own buffers according to factory limits;
these bounds do not sandbox arbitrary plugin memory or CPU usage.

Cancellation immediately stops acceptance and suppresses pending invocation
callbacks, and acknowledges only after every worker has stopped using the
instance. Cancellation is idempotent; each caller receives an acknowledgement.
Generations discard stale pipeline callbacks but do not stop native worker work.
Reset creates a new instance from the prepared snapshot after the old instance
has acknowledged cancellation; prepared definitions do not carry stream state.

The registry returns shared instance leases. Last release invokes cancellation;
the native instance and module lease remain alive until acknowledgement and a
subsequent event-loop turn, so plugin cancellation returns before destruction. A plugin
that never acknowledges remains pinned. Factories and instances must be created
and released on the registry's owning thread. Factories return an unparented
processor on that same thread. Configuration snapshots contain persisted value
types, not QObject pointers.

## Plugin lifetime

The plugin SDK consists of header-only `Processor`, `ProcessorCatalog`, and the
existing pure host interfaces. Hosted capability IID version 17.0 rejects older
host layouts before any new SDK field or method can be used. Native plugins link Qt and the SDK, not another
static Core. `PluginHost::registerProcessorType` uses a manager-assigned owner
scope during plugin startup. Every type supplies a stable ID, title, version 1
`termaster.settings-schema` descriptor and factory. Registry catalog queries
return copied metadata without an executable factory. Unknown configuration
properties are retained according to the descriptor's schema. Registration throws
on invalid metadata, duplicate IDs, invalid descriptors or an unusable default
configuration. It validates the resolved empty configuration before inserting the
factory; required settings must therefore have a valid default baseline.

`PluginManager` owns the registry. Shutdown/reload fails while a factory is being
called or a live/cancelling instance holds its owner lease. Once leases drain,
plugin shutdown runs; the manager removes all remaining factories before unloading
the library, including factories a plugin forgot to unregister. A failed shutdown
keeps the library mapped. Host copies of names, descriptors and errors do not
retain pointers into an unloaded plugin's literal storage.

```mermaid
sequenceDiagram
    participant Manager
    participant Plugin
    participant Registry
    participant Instance
    Manager->>Plugin: startup with owner scope
    Plugin->>Registry: register native type
    Registry->>Instance: create independent instance and lease
    Manager->>Registry: canRemoveOwner
    Registry-->>Manager: blocked while instance or cancellation lives
    Instance->>Instance: cancel and acknowledge quiescence
    Registry->>Registry: destroy instance and release lease
    Manager->>Plugin: shutdown
    Manager->>Registry: remove remaining factories
    Manager->>Plugin: unload library
```

## Workspace definitions and preparation

Saved definitions live in individual versioned YAML documents under
`<workspace-file>.d/processors/`. The file name is the SHA-256 of the stable catalog
ID, followed by `.yaml`; mutable display names and groups remain inside `content`.
The workspace YAML contains no processor payload. Unknown descriptor and envelope
metadata is preserved. See [workspace storage](workspaces-and-sessions.md).

```yaml
version: 1
type: "termaster.processor-definition"
description: "Workspace processor definition"
content:
  id: "receive-lines"
  name: "Receive lines"
  kind: "lineflow"
  group: "Framing"
  source:
    nodes:
      - name: "frame"
        type: "native.framer"
        configuration: {}
      - name: "output"
        type: "native.gate"
        configuration: {}
```

Each definition contains `id`, `name`, `kind` and a `source` map. Lineflow source
contains `channels` (1 or 2, default 1) and ordered `nodes`; other providers own their source format. Optional
defaults, settings schema, editor metadata and explicit references share the same
descriptor contract.

Each node has a unique `name` within its composition; the name is its identity.
Node type/reference IDs resolve through the unified catalog, so compositions can
include elementary, Lineflow or provider-defined processors. Definitions reuse
configuration rather than live instances. Missing dependencies and unavailable
providers preserve saved definitions and expose a reason for execution being
unavailable. Known dependency cycles and malformed structures are rejected.

Workspace load/sync validates saved definitions. App preflights catalog publication
and publishes changes; persistence never starts a processor. Terminal selection
uses `type: <catalog ID>` for every origin. Preparation captures immutable
configuration and executable provider leases. Independent instances are created
only when requested. Updating/removing a definition changes future preparation;
already prepared or running instances remain valid until explicitly replaced.
The lower-level standalone Lineflow preparation API remains available for explicit
in-memory composition fixtures.

## Defaults and private terminal overrides

Configuration resolution merges schema defaults, the workspace node configuration,
and private instance overrides in that order. Maps merge recursively, arrays
replace, and unknown properties are preserved. Required values with defaults are
filled before validation. Registration rejects a type whose empty resolved
configuration lacks a required value or violates its descriptor. Resolved effective values reach
the native factory and its `configuration()` snapshot without changing shared
workspace definitions.

Private overrides are a map keyed by leaf occurrence paths. Paths join
reference-node names and the leaf-node name with `/`; they do not use positional indexes
or processor type IDs. Reordering a node preserves its address. Renaming changes identity: old override
paths are rejected, and the editor updates affected references atomically. Two references
to the same definition have separate paths and independent live instances.
`ProcessorRegistry::Prepared::instantiate(overrides, error)` validates exact addresses and
creates a fresh runtime. The prepared common configuration remains immutable.

Terminal-specific settings persist in the session object's existing settings map:

```yaml
objects:
  terminal-a:
    type: terminal
    module: vendor.terminal
    settings:
      processing:
        mode: lineflow
        lineflow:
          type: terminal-pipeline
          overrides:
            framing/frame:
              futureFramerOption: true
```

`framing/frame` above is one literal map key. Read and write the whole `overrides`
map atomically through `Settings::Node`; do not pass the key to the slash-delimited
settings path API. Terminal A and terminal B keep separate maps for each terminal.
The selected terminal-pipeline definition has two channels and may contain the
single-channel receive block. Saving these opaque settings does not load a plugin, resolve defaults, start a
processor, or connect terminal routing.

The built-in catalog contains Gate, Framer, Pacer and separate HEX/Base64 encoders and
decoders, with independent parameter schemas and descriptor groups. See
[processing nodes](processing-nodes.md) for configuration and byte-boundary rules.

## Verification

Configure the existing Debug tree from the repository root:

```powershell
. ./.vscode/ExportEnvironment.ps1
cmake -S . -B build/Desktop_Qt_6_12_0_MSVC2022_64bit-Debug -DTERMASTER_BUILD_PLUGIN_TESTS=ON -DTERMASTER_BUILD_PROCESSING_TESTS=ON
cmake --build build/Desktop_Qt_6_12_0_MSVC2022_64bit-Debug --parallel 6
ctest --test-dir build/Desktop_Qt_6_12_0_MSVC2022_64bit-Debug --output-on-failure
```

Synthetic checks cover binary and empty packets, stateful zero-output completion,
independent instances, nested references, schema rejection, graph and queue bounds,
async multiple output ordering, temporary backpressure and cancellation. The real
SDK plugin fixture registers an asynchronous native factory, instantiates it through
the host registry, verifies unload refusal during a live/cancelling instance and
verifies automatic factory removal before unload. Workspace tests verify unknown
metadata and unavailable-type roundtrips and atomic failure preservation.

The subsequent editing UI and Python runtime are documented in
[Lineflow editor](lineflow-editor.md) and [Python processors](python-and-codecs.md).
Terminal routing is described below. Verification uses synthetic bytes without serial hardware,
external network acceptance or elevation.

Verified on 2026-11-09 with Qt 6.12.0, MSVC x64 and the existing Debug tree:
full application/plugin build and all 34 configured CTest executables passed.
The separately built SDK consumer was rebuilt against the generated package and
its targeted `independentSdkConsumer` test passed without skips. The ordinary
suite leaves opt-in visual capture disabled; host symlink privileges were not
available for the existing confinement fixtures. No processing test was skipped.
All changed C++ files were clang-formatted; local documentation file links and
`git diff --check` passed.

## Terminal routing

The App-owned ProcessingRouter retains generic independent-port and shared-graph
execution APIs; the terminal UI selects only one shared 2x2 Lineflow or Bypass.
Each invocation owns one complete byte packet. Explicit buffering/splitting belongs
to nodes. Rx, Tx, unsolicited protocol output and terminal replies share bounded
routing and cancellation; local echo remains a separate display-only operation.

Terminals instantiate the whole selected composition on one processing worker;
children do not receive automatic individual threads. Terminal transport I/O has
its own worker. Graph errors stop graph acceptance without disconnecting transport.
No-op Apply retains state; active edits prepare, save and replace the whole graph.
Provider leases survive asynchronous cancellation and native worker shutdown.
See [terminal processing](terminal-processing.md) and
[boundary recording and Tap](lineflow-boundaries.md) for current behavior.

## Unified catalog

The registry presents elementary factories and saved composite definitions through
the same metadata and preparation API. Creating or editing a saved definition
publishes a complete owner batch atomically. Opening a workspace restores its
entries; closing or switching workspace removes that owner's published definitions.
Catalog notifications let future selectors and editors refresh without polling.
A dedicated processor plugin is not required.

Each entry has an ID, display name, kind, defaults, settings schema and editor
metadata. Provider-defined source and explicit dependencies support Codeflow
through the same publication path. Providers validate cached metadata and prepare
an instance factory. Python imports execute during explicit descriptor discovery
and runtime startup; metadata browsing does not execute source.
No Python interpreter or production code editor is introduced by this milestone.
Providers use `PluginHost::registerProcessorProvider` during startup. Their source
validator must not execute the authored program. Preparation may compile or parse
source and receives prepared factories for declared catalog references; it must
return a factory that honors the final resolved configuration. Reference factories
create independent instances and retain their own provider leases.

Saved code definitions without an installed provider remain visible and unavailable.

Provider removal immediately makes affected definitions unavailable in the catalog.
Previously prepared factories and running instances remain pinned and usable;
module removal remains blocked until their leases drain. Native type removal still
refuses removal while prepared or live instances exist. Invalid provider exceptions
are reported as validation/preparation failures. Cancellation that discards its
acknowledgement retains a sentinel lease, so leaked native work cannot silently
permit module unloading.

Only the registry selects the implementation during preparation. Consumers never
switch on composition kind. Registration/publication does not construct a live
processing chain. Missing references, provider removal and reinstallation update
availability; active preparation/runtime leases guard native provider lifetimes.
Definition updates use fresh immutable snapshots rather than mutating active state.

Unified catalog verification on 2026-11-09 used Qt 6.12.0 / MSVC x64 Debug.
The full application and bundled plugins built; all 36 configured CTest executables
passed (60.39 s). Catalog tests cover atomic publication, cross-kind cycles,
shared-graph depth/availability bounds, unavailable/late providers, source validation,
defaults and composite private schema constraints, independent instances, immutable
updates/removal, provider exceptions and discarded cancellation acknowledgement.
A real DLL fixture verifies provider registration, prepared/runtime module leases,
old source snapshots after update/removal and unloading after quiescence. Workspace,
session and App tests cover automatic publication, persistence, notifications,
workspace switching and collision rejection without losing the active session.
The independent SDK consumer was rebuilt from a clean external build and its
explicit acceptance reported three passes without skips. Changed C++ files were
clang-formatted; local documentation links and `git diff --check` passed.
That milestone did not change visual layout. Its subsequent Python provider is
described in [Python processors](python-and-codecs.md); the
[Lineflow editor](lineflow-editor.md) delivers workspace editing.

## Follow-up delivery order

The single implementation checklist is in [the roadmap](roadmap.md#flow-3-unified-processor-registration).
Terminal selectors, private properties and routing are described in
[terminal processing](terminal-processing.md). Codeflow is delivered through the [Python provider](python-and-codecs.md).

```mermaid
flowchart LR
    Core[Delivered Processor core] --> Catalog[FLOW-3: Unified registration]
    Core --> Routing[FLOW-2: Rx/Tx lifecycle and routing]
    Catalog --> Editor[FLOW-4: Workspace Lineflow editor]
    Catalog --> Binding[FLOW-5: Terminal selectors and properties]
    Routing --> Binding
    Editor --> Binding
    Binding --> Codeflow[FLOW-6: Codeflow]
    Python[P7: Python runtime] --> Codeflow
    Catalog --> Codeflow
```

## Paired Lineflow and unsolicited traffic

In a 2x2 Lineflow, port 0 is Rx and port 1 is Tx. Node order is physical placement
from device to terminal: Rx follows increasing positions and Tx decreasing positions.
A 1x1 node has lane `rx` or `tx`; a 2x2 node has lane `duplex` and occupies both
lanes. For a shared node, input 0/output 0 belong to Rx and input 1/output 1 to Tx.
Outputs may target either port regardless of the invoking input. One shared node
instance owns both sides, allowing acknowledgements and protocol state. A nested
2x2 block is also a shared node; a nested 1x1 block fits either individual lane.
Other port shapes cannot be inserted into Lineflow. Unsupported placements fail
validation rather than being silently rewired. Live topology is changed by
preparing and replacing instances, not by resizing a running node's ports.

An accepted invocation's callbacks remain scoped to its completion. Timer-driven
traffic after completion uses `setOutputHandler` / protected `publishOutput`, with
`setErrorHandler` / `publishError` for lifecycle errors. All calls use the owner
thread. Cancellation clears handlers and stops future publication before its
quiescence acknowledgement. Registry wrappers validate input/output indices and
payload bounds; Lineflow applies bounded queues to unsolicited work too. Invalid
outputs stop processing and report a concrete error. No transport or widget is
exposed to a processor.

```mermaid
flowchart TB
    DR[Device receive] -->|port 0| L[Shared 2x2 Lineflow]
    L -->|port 0| TS[Terminal screen]
    TI[Terminal input] -->|port 1| L
    L -->|port 1| DW[Device write queue]
```

A shared processor may keep an invocation pending on one input while accepting
another on its other input, for example waiting for an Rx acknowledgement after a
Tx command. Lineflow tracks pending calls separately for each child input port.
Cross-direction paths may revisit shared stages; `Limits.maxSteps` bounds the total
work in each accepted or unsolicited output lineage, including branches and empty
chunks. Exceeding the budget cancels the composition instead of circulating forever.
Independent timer emissions receive independent budgets; lifetime traffic is not
limited by a cumulative counter.

FLOW-8 synthetic checks additionally exercise cross-port responses, shared stream
state, Tx waiting for an Rx acknowledgement, concurrent paced Rx and Tx, nested
shared definitions, direct-preparation parity, general 3x5 native metadata,
factory/runtime shape mismatch, mutated native counts, invalid ports, cancellation
during deferred failure and bounded zero-byte cross-direction loops. Terminal
checks cover queued input during replacement, coalesced ready callbacks, shared
cancellation exactly once, switching back to independent directions after
quiescence, binary ingress, property persistence and reconnect. Capture and suite
acceptance are recorded in [the editor documentation](lineflow-editor.md#flow-8-acceptance).

## Port labels and node orientation

Processor catalog types and saved definitions expose `inputNames` and `outputNames`.
Names are presentation metadata; connections continue to address stable zero-based
indices. Empty name lists resolve to bounded defaults. Explicit lists must match
the port count and contain unique, nonempty single-line names. Native codecs and
framing/timing nodes provide meaningful labels. Lineflow 2x2 defaults distinguish
the device and terminal sides. Prepared snapshots and instance wrappers own copies
of these labels independently of plugin literal storage.

A 2x2 Lineflow node may set `flipped: true` beside `name`, `type`/`reference` and
`lane`. This swaps both input and output port pairs for that occurrence: outer
port 0 binds child port 1 and outer port 1 binds child port 0. One shared instance
and its state are preserved. The same mapping applies to unsolicited output and
nested blocks. Names and private occurrence override paths remain unchanged.
Unary nodes cannot enable flipping; malformed flags or incompatible shapes fail
validation. Changing orientation replaces running terminal instances through the
existing prepared-configuration path.

Processor catalog trees use a shared 12-logical-pixel indentation per level in
the Lineflow palette and terminal selector popup, preserving hierarchy while
leaving more width for processor names.
Processing actions use the module-owned Processing icon (two channels through a
central block). Lineflow commands, Inplace editor buttons and the editor window
use the Lineflow icon (two vertical lanes with staggered blocks). Both SVGs use
palette-aware strokes through the existing icon engine. The editor offers Apply
and Close; Close discards unapplied changes through the existing reject path.

## Application shutdown and instance retirement

The registry shares an instance-lifetime counter with scoped registries and
prepared factories. `shutdown(timeoutMs, error)` permanently rejects creation,
drains deferred ownership releases on the owning thread and reports bounded
failure for non-quiescent instances. Consumers must release live handles first.
Normal registry/scope destruction does not invoke shutdown: prepared snapshots
may still outlive those catalog objects as before.

App closes terminal runtimes while its application data, plugin code and Qt event
dispatcher are alive, then drains registry ownership before member destruction.
Cancellation acknowledgements still defer deletion until the callback frame has
returned. Pins are released only after the processor destructor returns. A late
release or acknowledgement after the bounded shutdown phase keeps code pinned
instead of posting work into Qt's event-queue cleanup. A broken provider can
therefore remain pinned at process exit; it is never force-unloaded while active.

PERF-2 verification: the Release processor catalog, processing and duplex suites
passed, including nested scoped/deferred cancellation and bounded missing-ack
cases. Seven application close scenarios passed, including console/Inplace and
six terminals with nested Inplace definitions. The deferred close fixture now
owns its error string rather than borrowing a returned stack local. Three
close-only runs on isolated real-workspace copies exited normally in 0.69–1.59 s
including startup; original source hashes remained unchanged. Their raw records
are under `docs/benchmarks/application-profile/after-shutdown/`.

## Lineflow dispatch work

Lineflow acceptance continues to enqueue root packets for a later event-loop turn.
The active pump processes synchronous child output and completion within the same
finite event budget. Those callbacks do not post another pump while it is already
running; its tail schedules remaining runnable work or the existing delayed retry
for backpressure. A genuinely asynchronous child callback still schedules a wakeup
when no pump is active. The per-stage blocked-port scratch buffer is allocated with
the stages and reset at each pump, rather than allocated for every dispatch.

These changes retain packet copies, per-port invocation guards, cumulative step
and output bounds, cancellation and late-callback generation checks. They do not
make root completion synchronous. A completion callback that submits another root
packet still yields through the event loop, so repeated producer acceptance cannot
reset a synchronous budget indefinitely.

On 2026-11-11 the isolated Qt 6.12.0 / MSVC2022 x64 Release ProcessingTests and
DuplexProcessorTests build and CTest run passed (38 passes including setup/cleanup,
4.02 seconds). A new repeated-completion producer fixture uses `eventBudget=1`,
alternating binary/empty packets and an independent heartbeat to check asynchronous
acceptance, packet integrity and event-loop progress. Existing asynchronous output,
backpressure, duplex ports, cancellation and reentry checks also passed.

The standalone ProcessingProfile matrix completed all 41 cases with five measured
repetitions plus warmup before and after the change, with output/error assertions
active. The runs used the same isolated Release build and benchmark source, and
were separated from compilation. Selected medians in microseconds per packet:

| Case | Packet bytes | Before | After |
| --- | ---: | ---: | ---: |
| Direct bypass control | 1 | 0.250 | 0.243 |
| Legacy producer, 1-stage bypass | 1 | 14.909 | 14.614 |
| Event-driven producer, 1-stage bypass | 1 | 14.590 | 14.117 |
| Legacy producer, 4-stage bypass | 1 | 16.704 | 16.130 |
| Event-driven producer, 4-stage bypass | 1 | 16.589 | 15.488 |
| Legacy producer, 16-stage bypass | 1 | 23.398 | 22.183 |
| Event-driven producer, 16-stage bypass | 1 | 22.508 | 21.717 |
| Event-driven producer, 1-stage bypass | 64 | 14.688 | 14.283 |
| Event-driven producer, 1-stage bypass | 4096 | 15.408 | 15.019 |

The direct control also improved slightly, so this sequential comparison does not
isolate the change from machine drift. The observed improvement is modest; the
asynchronous root dispatch gap remains. The legacy producer explicitly calls
`processEvents` while waiting; the event-driven producer submits from completion.
Neither result measures GUI rendering, transport delivery or hardware. Changed
C++ files were clang-formatted and `git diff --check` passed.

Integrated Release verification also passed ProcessingTests, DuplexProcessorTests and
PatternFramerProcessorTests after combining the scheduler and regex changes (4.18 s).
The scheduler-only raw measurements are retained in
[Before.csv](benchmarks/lineflow-runtime/Before.csv) and
[After.csv](benchmarks/lineflow-runtime/After.csv); these precede the regex optimization.


## Direct publication draft validation

`ProcessorRegistry::validatePublicationDraft(owner, definitions, error)` validates
an entire owner definition map without publishing it or preparing executable
processors. It uses the same bounded parser and full catalog validation as typed
`validatePublication`; the typed API serializes its input and delegates to this
path. Parsing returns prepared metadata entries, so provider and graph checks do
not reconstruct those entries or their schemas a second time.

Within a single parse or publication-construction pass, identical effective YAML
settings descriptors share an immutable `SettingsSchema`. Empty descriptors are
normalized to the existing default descriptor before lookup. Defaults and active
configuration remain separate per entry and are validated independently. Sharing
is local to the pass, bounded by the existing definition/map limits; no global
cache, executable callbacks, provider results or plugin leases are retained.

All provider validators still run freshly with their temporary owner pins.
Whole-map value/depth/byte/count bounds, duplicate IDs and owner replacement,
complete merged graph cycle/depth checks and every applicable Lineflow node's
port/configuration validation remain mandatory. A changed target still validates
unchanged incoming references. Final editor commit and publication checks remain
authoritative even after an accepted hover.

## Native processor presentation

Native processor names use title case. Settings labels, groups and choice
captions use sentence case. Acronyms retain their conventional spelling: HEX,
CRC, ASCII, URL, UTC, LF and CRLF. Multiword node names include Base64 Encoder, Checksum Wrap and
Delimiter Framer. Directional codec groups remain Encode/Decode or Wrap/Unwrap.
Enum captions are declared in descriptor presentation metadata, including
Little-endian/Big-endian and Uppercase/Lowercase. Persisted enum values,
configuration keys, defaults, constraints and processor IDs remain unchanged.
Existing user-defined block and occurrence names retain their original text.

Native editor captures cover codecs, framing, checksum, stuffing, compression
and timestamp controls at 100% and 200% scaling. Selected reference captures:

- [Base64 codec](images/processing-labels/Base64Codec.png)
- [Custom CRC](images/processing-labels/ChecksumUnwrapCustom.png)
- [Compression](images/processing-labels/Compress.png)
- [Length fields at 200%](images/processing-labels/LengthWrapFixed2x.png)

FLOW-31 verification exercised all 63 Release suites. A bundled help assertion
was updated for the Date/time format caption; the help suites and five final
affected suites passed. Native capture checks passed at both scales. Automated
descriptor comparison confirmed unchanged enum values, defaults and numeric
constraints. Final Release and Debug application builds completed.

### FLOW-43: Flat Timestamp properties

Timestamp fields appear directly under the node in the terminal property table.
The Date and time format caption avoids the slash used for property hierarchy.
Existing setting keys and the live preview are retained.
