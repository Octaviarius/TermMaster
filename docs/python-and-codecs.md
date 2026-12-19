# Python processors and Codeflow

See the [node documentation contract](node-documentation.md) for
class docstrings, Markdown files and field notes.

Status: the declarative SDK, selectable Separate process/Embedded execution,
workspace publication, common source editor, isolated packet tests and declared
child RPC (Separate process) are implemented. Embedded is experimental.
Release acceptance results and measured limits are recorded below and in
[FLOW-6](roadmap.md#flow-6-python-processors-and-codeflow). General application
scripting is separate from the processing SDK.

The [paired recipes](../examples/LineflowNodes/README.md) show the same
four node implementations in Python and C++ with runnable verification.
Protocol 2 correlates output credit by send ID. For one returned packet
the native receiver can complete the call when it admits that packet.
An outstanding send continues to consume capacity until acknowledged.

## Inline Python Code nodes

The Lineflow palette contains **Native / General / Python Code (1×1)** and
**Python Code (2×2)**. Drag either into a compatible lane. Double-click the node,
use its small editor button, or select **Edit source…** in its properties.
The editor stores checked source and typed parameters in that occurrence's
configuration, without creating a workspace catalog definition or a `.py` file.

The inline toolbar shows Save, Check and Test. Stop replaces Test while a job
runs. F1 opens contextual help. Save (Ctrl+S or Ctrl+Shift+Enter) validates
the source and updates only the diagram draft. Apply
the outer Lineflow editor to persist the complete diagram. Other occurrences
retain their own code, parameters and instance state. Port count is fixed by the
selected node variant; the paired variant requires Rx/Tx inputs and outputs.
Inline scripts use the same diagram-owned Python process and execution limits.
Temporary Check/Test work remains isolated from connected terminal transports.

Inline scripts support Python modules and SDK properties/handlers, but declared
`Node(...)` catalog dependencies require a published workspace Codeflow so their
factories and plugin leases can be prepared before execution. The inline editor
has no source-file save operation and no controls for restarting unrelated diagrams.

Inline-node acceptance on 2026-11-19 passed all 66 configured Release CTest suites
(111.25 s), including embedded-source validation, binary/empty Rx/Tx packets,
independent occurrence state in one shared host, diagram Apply/Cancel boundaries,
terminal-local settings, stale-edit rejection and Codeflow help routing. Native
Windows captures at 100% and 200% were inspected. Final Release and Debug
applications were built. See [acceptance record](benchmarks/inline-python/Acceptance.json).

## Ownership and execution

Codeflow is a Python-authored Processor in the existing registry. It can occur in
Lineflow and Tap, including a terminal-compatible paired interface. Diagrams without Python Code or Codeflow never start Python. The PythonProcessor plugin owns the asynchronous Python adapter, protocol,
SDK (`src/PythonProcessor/Runtime/termaster`), Python highlighter, environment
commands and compiled help. Core owns the generic Processor contract and leases;
App owns the generic source editor and workspace publication. Separate process execution uses an external CPython executable. Embedded uses a
lazily loaded optional PythonProcessor helper, never a Core/App link dependency.

In Separate process mode, each independent instantiated processing diagram owns a separate helper process.
Codeflow occurrences within that diagram share one interpreter/environment and
own independent instances. Creating the same prepared diagram twice creates two
helpers. Mixing Python executables within one diagram is rejected. Compatible
standard-library, installed third-party and native extension modules can import
normally. This does not guarantee compatibility with every wheel or Python ABI.

```mermaid
flowchart LR
    UI[App editor and workspace] --> Registry[Core registry and metadata]
    Registry --> Worker[Processing worker and native children]
    Worker --> Plugin[PythonProcessor plugin]
    Plugin <-->|Bounded JSON headers and raw byte packets| Host[Diagram-owned CPython process]
    Host --> A[Codeflow instance A]
    Host --> B[Codeflow instance B]
    Host <-->|Declared asynchronous child RPC| Worker
```

Python and imported modules run with normal user permissions: this is not a
sandbox. Script file/network side effects cannot be rolled back. Host termination
bounds blocked Python/native-extension execution, not arbitrary Python heap
allocation. There is no general Python memory quota. Windows host descendants are
owned through a kill-on-close job. Native child cancellation remains authoritative;
killing Python does not forcibly interrupt a C++ child.

## Author API

```python
import zlib
from termaster import Processor, Property, Input, Output, handles

class ZlibCodec(Processor):
    level = Property(int, default=6, minimum=0, maximum=9,
                     title="Compression level", group="Compression")
    rx_in = Input(bytes, title="Compressed", flow="rx")
    rx_out = Output(bytes, title="Payload", flow="rx")
    tx_in = Input(bytes, title="Payload", flow="tx")
    tx_out = Output(bytes, title="Compressed", flow="tx")

    @handles(rx_in, output=rx_out)
    def decode(self, data):
        return zlib.decompress(data)

    @handles(tx_in, output=tx_out)
    def encode(self, data):
        return zlib.compress(data, level=self.level)
```

Descriptor names are stable IDs; titles are labels. Inherited descriptors and
handlers are collected without constructing an instance. A named `className`
selects a concrete subclass; otherwise discovery requires one unambiguous concrete
leaf subclass. Imports execute during deliberate Check/Test/Apply, never merely
to browse catalog metadata. Custom constructors are rejected: use `start()`.
The optional `@processor(title=...)` decorator supplies the display title;
the class name is the default title.

The first release supports one input/output or paired two-input/two-output byte
ports. Paired ports require one Rx and one Tx in each direction; runtime index 0
is Rx and index 1 is Tx, regardless of declaration order. Rx means device to
terminal; Tx means terminal to device. Canvas rotation does not rename these lanes.
Every input requires exactly one handler. General N/M and structured ports remain
outside this editor/runtime contract.

| Handler result | Packet effect |
| --- | --- |
| `bytes`, `bytearray`, `memoryview` | One owned packet. |
| `b""` | One explicit empty packet. |
| `None` | No packet. |
| `list` or `tuple` of byte buffers | Several distinct packets, in order. |
| `self.outgoing(data)` then `None` | Explicit routing on a declared output. |

Sync and async handlers share this contract. Strings, generators and arbitrary
objects are errors. Mixing returned packets with explicit emission is an error;
returned batches are validated before publication. NUL bytes and packet
boundaries are preserved. Transport chunks are not automatically whole protocol
messages: explicit framing or bounded instance state performs accumulation.

The [unified output API](cpp-node-sdk.md#unified-output-call) uses
`self.output(data)` in handlers, tasks and producer threads. Inspect
`result.status` or use `await self.output(data)` to wait for capacity.
An accepted packet survives later handler failure. Discarding a blocked
result does not schedule another attempt. Use returned bytes for atomic
validation of a packet batch. The separate process uses protocol 2 with
a send ID and an admission reply for each packet.

## Properties and generated settings

```python
from enum import Enum
from pathlib import Path
from termaster import Property

class Encoding(Enum):
    FIXED = "fixed"
    VARIABLE = "variable"

encoding = Property(Encoding, default=Encoding.FIXED)
width = Property(int, default=2, minimum=1, maximum=8, step=1,
                 when=encoding.is_(Encoding.FIXED))
output_file = Property(Path, default="packets.bin", mode="save")
working_directory = Property(Path, default=".", kind="directory")
polynomial = Property(int, default=0x1021, minimum=0, maximum=0xffff,
                      widget="hexInteger", title="Polynomial")
```

Place those declarations inside the Processor class. Supported types are `bool`,
`int`, `float`, `str`, `Path` and scalar-valued Enum classes. Configuration is typed
and immutable per instance; assigning to a Property raises an error. Paths retain
raw relative defaults/settings and resolve to runtime `Path` values from the
workspace directory. Process-wide cwd is unchanged.

Properties support `choices`, `minimum`, `maximum`, `step`, `title`, `group`,
`help`, `order`, `read_only`, `widget` and widget options. Numeric settings and
constraints stay within the exact numeric range of the shared schema validator;
ordinary Python computations can still use larger integers. Conditions support
one unconditional finite string/enum selector and equality via `selector.is_(...)`.
Arbitrary expressions or several discriminators receive a descriptor error.

Discovery returns a Draft 7 root schema and a version-1
`termaster.settings-schema` envelope, plain defaults, ports and declared child
metadata. The existing settings forms render these descriptors. A running revision
is replaced rather than mutated. Source descriptor drift requires another explicit
check/publication before the changed revision can run.

## Lifecycle, context and child processors

The SDK binds configuration, ports and `self.ctx` before `start()`. `start()` and
`stop()` can be async. Packet admission waits for startup. Different input lanes
may interleave at await points; Python does not introduce a thread per node.
Cancellation stops admission, cancels/joins startup, packet invocations and owned
tasks, and awaits `stop()` before acknowledging Python quiescence. A noncooperative
hook or handler is terminated by the application-side host watchdog.

`ctx.currentpacket` is an immutable map of `request`, `port` and owned `data` during
a handler. `ctx.log(message, level="info")` emits bounded diagnostics.
`ctx.create_task(coroutine)` owns async work; `ctx.timer(seconds, callback,
repeat=False)` owns a positive-delay timer. Owned tasks can emit unsolicited output;
they must keep their own buffering bounded. `ctx.cancelled` reports stopping state.
Raw payloads are not automatically logged. stdout/native fd-1 output is redirected
to diagnostics before user imports and cannot corrupt the dedicated binary channel.

```python
from termaster import Processor, Input, Output, Node, handles

class DecodeAndPace(Processor):
    incoming = Input()
    outgoing = Output()
    decoder = Node("native.hex-decoder")
    pacer = Node("native.pacer", byteDelayMs=10)

    @handles(incoming, output=outgoing)
    async def process(self, data):
        decoded = await self.decoder.process(data)
        result = []
        for packet in decoded:
            result.extend(await self.pacer.process(packet))
        return result
```

`Node` declares a catalog dependency and fixed child configuration. Registry
preparation retains factories/plugin leases before execution. `Node.process(data)`
returns a bounded list of owned bytes, including zero outputs. Explicit paired
calls use `await self.child.process(data, port=1, with_ports=True)` and return
immutable objects with `.data` and `.port`. Calls can be awaited from `start()`;
the host continues servicing RPC while lifecycle operations are pending. Temporary
child backpressure is retried fairly on the graph worker, with at most 256 pending
calls and four packet byte budgets in the queue. Invocation/startup deadlines still
apply. Await sequential calls when their order matters.
Undeclared dynamic registry access is not exposed.

Protocol version 1 uses a bounded JSON header followed by raw bytes, with no pickle
or base64 packet encoding. Header/source/description bounds are 4 MiB/2 MiB/1 MiB;
default Processor limits are 1 MiB and 1,024 output chunks. Admission, diagnostics,
unsolicited output and IPC queues are bounded. Startup, packet and stop grace
budgets are configurable from 20 to 30,000 ms. A timed-out shared helper faults
its diagram; terminal transport remains separate.

## Editor, environments and persistence

Open **Tools / New Codeflow…**, the Lineflow Codeflow creation action, or the
existing node's composition editor. Choose a source file and Python executable,
set the class name, and edit the source. The native Qt editor provides line
numbers, Python highlighting, indentation, comment toggle, bracket matching,
find/replace, zoom and clickable traceback lines. It uses QPlainTextEdit-based
editing; QScintilla and language-server completion are not dependencies.

Check loads a descriptor and refreshes Properties/Ports. Test runs a separate
instance with HEX or UTF-8/Latin-1 text, selected Rx/Tx input, explicit empty/NUL
packets and separate output/diagnostics. Tests do not access terminal transport.
Save writes source atomically with external-change detection; Apply checks, saves
and publishes the catalog revision. Restart/Stop target affected processing through
App without transferring transport ownership. Save can succeed while publication
fails; that partial outcome is reported. Source and catalog files are not one
cross-file atomic transaction.

The source file field is an explicit managed or external location; browsing an
external file does not silently copy it. Catalog definitions live under
`<workspace-file>.d/processors/` and keep source snapshot, digest and checked metadata.
Relative source references resolve from the workspace directory. Saved external
files are checked against their published digest before execution. Imported helper
files and dynamic external reads are not immutable source snapshots. Relative
imports such as `from .helpers import decode` use a private package namespace per
entry revision, preventing two local helper packages from aliasing accidentally.

The Python field selects an existing interpreter/venv. The environment action runs
that interpreter's `-m venv` and selects the resulting executable. Local package
installation runs the selected interpreter's `-m pip install --no-index --no-deps`
with explicitly selected distribution files. Dependencies must already be installed
or supplied separately. There is no automatic registry download, environment
creation on workspace opening, bundled interpreter or runtime module allowlist.
Package building/import still executes ordinary package code with user permissions.

## Verification and remaining scope

Acceptance fixtures are `tools/tests/Python/SdkTests.py` and
`tools/tests/Processing/CodeflowTests.cpp`; the Release benchmark is
`tools/benchmarks/Codeflow/CodeflowProfile.cpp`. They use synthetic packets and local
fixtures. On 2026-11-18, all 65 configured Release CTest suites passed (111.28 s).
After the final source-list canonicalization, all seven affected runtime, catalog,
workspace and editor suites passed again. The final editor adjustment was checked
with both App/editor suites. SDK tests also passed separately on CPython 3.14.4;
the configured runtime/profile used CPython 3.13. Native Windows editor captures
were inspected at 100% and 200%, and all App Codeflow acceptance cases passed on
the Windows platform plugin.

The acceptance covers binary NUL/0xff, empty and multiple output packets,
independent/shared host identity, blocked Python/native-extension deadlines,
owned Windows subprocess cleanup, startup RPC, nested child readiness/backpressure,
cooperative cancellation, mutable external-source conflicts, repeated publication,
workspace reload, and transport continuity through processing Stop/fault/Restart.
Release and Debug applications build with Qt 6.12/MSVC2022. No real-device commands
or external network acceptance were used.

Three Release runs of the synthetic profile produced these medians. Times include
adapter/event-loop overhead; they are not terminal rendering or hardware throughput.

| Path | 1 KiB packet p50 / p95 | 64 KiB throughput | Startup / stop |
| --- | --- | --- | --- |
| Native Bypass | 0.134 / 0.180 ms | 284.2 MiB/s | 0.87 / 2.48 ms |
| One Python occurrence | 0.404 / 0.540 ms | 104.7 MiB/s | 162.9 / 3.15 ms |
| Two Python occurrences, shared process | 0.746 / 0.892 ms | 54.2 MiB/s | 162.3 / 3.32 ms |

Cold metadata inspection was 164.3 ms. The separate zlib cold-import timer measured
only the import inside Python (0.065 ms), not interpreter startup. Paired Rx/Tx
completed about 3,270 packets/s with 250 verified packets per lane per run.
Raw runs are [Run 1](benchmarks/codeflow/Run1.json),
[Run 2](benchmarks/codeflow/Run2.json), and [Run 3](benchmarks/codeflow/Run3.json).

Deferred work includes general application scripting, general N/M typed ports,
computed visibility, mutable live settings, generators/streaming, language-server
completion, automatic package resolution and general OS memory quotas. Stream
codec routing continues through the existing
[terminal processing](terminal-processing.md) packet contract.

## Stream codecs and packet input

Codeflow currently consumes whole byte packets through the processing contract.
Existing native framing and codec nodes can be declared as children or composed
in Lineflow. The separate P8 command-input codec selector and general stream-codec
integration remain planned; this implementation does not add that input UI.

## Embedded prototype and plugin separation

FLOW-33 isolates Python-specific discovery, execution, SDK, syntax highlighting,
environment commands and help in the PythonProcessor plugin. Core retains generic
processor contracts, provider leases and synthetic invocation infrastructure. App
owns one language-neutral source editor; language services supply templates,
diagnostics, syntax highlighting and runtime/environment descriptions. This allows
future compiled C++ providers to reuse the same editor.

The Embedded prototype uses the same declarative node SDK and measured payloads
as the process backend. Performance comparisons must distinguish direct calls from
normal graph-worker delivery, use the same CPython build, verify outputs, and record
cold startup separately from steady-state packet latency. FLOW-33 kept the process backend as the application default; FLOW-34 below adds
an explicit experimental Embedded choice without changing that default.


Python support is an optional build (`TERMASTER_BUILD_PYTHON_PLUGIN=OFF` removes it)
and an ordinary runtime plugin. Bundled PythonProcessor is enabled on first discovery;
an explicit disabled preference is respected. Disabling it removes its commands and
palette entries. Definitions remain stored and become unavailable. Editors, prepared
snapshots and active executions pin plugin code until their resources are released.
The plugin links the header-only SDK and Qt, without importing a static Core copy.

`ProcessorCatalog::SourceTools` supplies editor metadata and callbacks. This includes
a runtime field key/title, file filter/default name, class/template source, indentation
and comment rules, syntax highlighter factory, inspection, definition construction,
inline configuration and environment commands. The common `SourceEditorDialog`
contains no Python-specific code. A non-Python fake provider verifies reuse without
registering the Python provider; actual C++ compilation is outside this milestone.

Build the optional Release comparison with
`-DTERMASTER_BUILD_EMBEDDED_PYTHON_PROTOTYPE=ON`. It requires an installed matching
CPython development SDK. Run `ctest -R EmbeddedTests --output-on-failure` from that
build directory, then `python -B tools/benchmarks/CodeflowEmbedded/RunComparison.py
<build>/benchmarks/CodeflowEmbedded/CodeflowEmbeddedProfile.exe --output <report.json>`
with Qt DLLs on PATH. No dependency downloads occur during configuration.

The embedded adapter lives under the Python plugin module. FLOW-34 packages it
as an optional lazily loaded helper; the comparison/tests reuse that helper. It uses owned `bytes` and copies output into
`QByteArray`, preserves empty/binary/multiple packets, typed properties, paired ports
and cooperative async lifecycle. A single interpreter and GIL are shared; instances
have separate state/event loops. Imports/modules are cached within a process. This
prototype does not implement declared child Node RPC, forced interruption, crash
isolation or memory quotas. A blocked extension or infinite Python loop can block its
worker; finalize is permitted only after all instances and workers have been drained.
Separate process remains the default, with its existing isolation/deadlines.
Neither the application nor the PythonProcessor DLL imports CPython directly.


### Embedded comparison results (2026-11-19)

The [raw comparison report](benchmarks/EmbeddedPython/Comparison.json) contains
three fresh processes with rotated backend order, CPython 3.13.16 x64, Qt 6.12
and MSVC2022 Release. No project build or test job ran during the final measurements.
Each backend processes the same packet-preserving script/parameters and 16/64/1024/
65536-byte payloads; native Bypass provides the framework floor. Warmup is excluded.
Small cases use 1000 serial invocations and 64 KiB cases use 100. All 54 case-runs
verify packet bytes/counts/ports, with empty/NUL/high-byte fixtures, one/two nodes
and paired Rx/Tx. These are processing-only synthetic measurements, not rendering
or real-device acceptance.

| Single-node path | 1 KiB p50 / p95 | 64 KiB throughput |
| --- | --- | --- |
| Direct / Native | 0.0019 / 0.0031 ms | 4719.1 MiB/s |
| Direct / Pipe | 0.2708 / 0.3343 ms | 179.9 MiB/s |
| Direct / Embedded | 0.0496 / 0.0556 ms | 914.4 MiB/s |
| Threaded / Native | 0.1217 / 0.1920 ms | 357.2 MiB/s |
| Threaded / Pipe | 0.4163 / 0.5181 ms | 120.6 MiB/s |
| Threaded / Embedded | 0.2171 / 0.2906 ms | 254.5 MiB/s |

Embedded reduces 1 KiB p50 latency by 5.46x for direct invocation and 1.92x through
the normal threaded facade. Two-node 1 KiB p50 is 0.3443 ms embedded versus
0.7938 ms pipes through that facade (2.31x). Paired threaded 1 KiB processing reaches
about 6415 packets/s versus 3038, with 250 verified packets in each direction.
Worker delivery and the existing graph contract remain a material share of total
latency even after IPC is removed. These ratios describe this cooperative no-op
script and scheduling pattern; heavier scripts and different traffic change them.

Interpreter initialization is a separate once-per-process median of 89.32 ms.
Subsequent single-node embedded startup is 4.44 ms direct or 22.54 ms threaded;
the first use must add interpreter initialization. Pipes starts a fresh helper:
138.88 ms direct or 134.91 ms threaded in this run. Imports/modules are reused by
the embedded prototype, so these startup figures are not equivalent cold starts.
Cancellation acknowledgement is also separate from deferred destruction/reaping;
all runs verify final interpreter finalization after joined workers and drained
instances. Production adoption requires an explicit decision about shared GIL,
module-state sharing and loss of process isolation, beyond this performance prototype.


Final FLOW-33 acceptance passed all 72 Release CTest suites (119.42 s), the ten
affected suites after the final lifecycle adjustment, and native editor captures at
100%/200%. Debug Termaster builds both without the bundled Python plugin and with
it enabled; the final build includes the plugin. No Debug runtime tests were used.
See the [acceptance record](benchmarks/EmbeddedPython/Acceptance.json). Plugin
metadata API 2 requires rebuilding older third-party binaries before loading.


## FLOW-34: Selectable execution and compact editor

Open a Python Code node or reusable Codeflow, then choose **Execution** in the
right sidebar. **Execution → Separate process / Embedded** is saved as
`source.executionMode` for that occurrence/definition. The default is `process`;
`embedded` is explicit. Changing a draft does not replace an active graph until its
ordinary Apply/restart flow. Check/Test use the chosen mode and never silently
fall back. Unknown modes, unavailable runtimes and unsupported configurations
produce concrete errors while retaining the draft.

The editor keeps code in its main pane, with Properties, Ports and Execution in
a resizable side inspector. Source/runtime/class/environment commands and limits
are grouped in Execution. A compact monochrome toolbar shares the Name header;
Input/Output/Diagnostics occupy a lower splitter pane that can be collapsed. Find
and replace open with Ctrl+F/Ctrl+H. The editor remains language-neutral: providers
supply execution-mode IDs, captions, explanations and deadline capability metadata.

| Mode | Runtime and modules | Cancellation and limits |
| --- | --- | --- |
| Separate process | Configurable interpreter/virtual environment; one helper per instantiated diagram; declared Node children supported | Process deadlines and owned process-tree cleanup |
| Embedded (experimental) | The base CPython installation selected at build configuration, shared interpreter/GIL/module cache; independent node state and asyncio loops on diagram workers | Cooperative cancellation; no enforced Python/native-call timeout, crash isolation or memory quota |

Embedded currently accepts only the configured base interpreter path. Other
installations and virtual environments require Separate process. Declared Node
children are rejected for Embedded during Check and provider validation. Existing
Python port/property/handler APIs, binary packet boundaries, local imports and
cooperative asynchronous lifecycle remain shared between modes. Deadline fields
are disabled for Embedded; their inactive saved values are retained.

`TERMASTER_EMBEDDED_PYTHON=ON` builds the optional `EmbeddedPythonRuntime` helper
when matching CPython development headers/import libraries are installed. The
backend loads the installed CPython library by absolute path only when Embedded
is first instantiated; it does not redistribute the interpreter or standard
library. Missing support leaves Separate process usable and reports an explicit
Embedded error. CPython initialization/finalization runs on one dedicated owner
thread. Packet handling stays on existing graph workers. Processor/factory leases
retain helper code until cancellation, executor/background work and deferred
retirements finish; interpreter finalization precedes helper unload. Ordinary
support DLLs without Qt plugin metadata are excluded from the plugin catalog.
Native extension compatibility and repeated interpreter initialization remain
subject to the selected Python module's own constraints.

The optional Release benchmark remains available through
`TERMASTER_BUILD_EMBEDDED_PYTHON_PROTOTYPE`; it uses the same shared helper rather
than a second static interpreter implementation. FLOW-33 figures above are the
historical comparison, not a new measurement of this UI integration. CPython's
full offline license and attribution are included in Third-party components.


FLOW-34 acceptance passed all 72 Release suites (127.67 s), including actual
plugin/application routing, startup error subscription, mixed embedded shapes,
async worker drain and unload/reload after retirement. The 18-case shared-helper
benchmark smoke verifies linkage/output/lifecycle only; no new performance result
is claimed. Release and Debug applications build with Embedded enabled. Native
100%/200% captures were inspected. See the
[acceptance record](benchmarks/PythonExecution/Acceptance.json),
[editor capture](images/source-editor/CodeflowEditor-100.png) and
[Embedded settings](images/source-editor/CodeflowEditor-Embedded-100.png).


### FLOW-35: Left-aligned command header

Editor commands occupy the left edge of the header, followed by a compact Name
field. Font-relative width bounds keep names readable without stretching the
field across the window; remaining width is trailing space. Inline occurrence
names retain read-only selection but omit the input frame. Standard Qt layouts
preserve scaling and the existing editor/inspector/test splitters.

Release and final Debug applications built successfully. The two affected Release
editor suites passed (7.20 s). Native captures were
inspected at 100% and 200%, including the inline occurrence header. See the
[editable header](images/source-editor/SourceEditorHeader-100.png),
[200% header](images/source-editor/SourceEditorHeader-200.png) and
[inline header](images/source-editor/InlineSourceHeader-100.png).


### SET-39: Shared source/runtime path fields

Source file and runtime executable now use the same Core PathInput as generated
settings. Both provide raw text and a small monochrome folder button. Their chooser
starting directory follows the workspace first, then the editor's default directory.
Source-file selection is deferred until discard confirmation, read bounds and load
succeed; cancel/rejection leaves the previous file and code intact. Save remains an
explicit owner operation. Generic providers retain their file filter and runtime key.

## FLOW-47 · bound partial frame state and report overflow

Use `BoundedFrameBuffer()` for LF-inclusive frames or
`BoundedFrameBuffer(delimiter=None)` for unsigned one-byte lengths. Call
`feed(data)` per packet and `reset()` on stop. Defaults bound the sum of
pending and incoming bytes to 65,536 and the result to 1,024 frames. An
overflow resets pending state and raises ValueError without partial delivery.
A protocol requiring resynchronization must explicitly restore a frame boundary.
This helper imposes no general heap quota.

The C++ example uses the same reset and error policy. Both ten-case matrices
and 17 SDK checks passed, including missing delimiters, limit plus one, split
frames, NUL, empty payloads, excessive counts and cancellation.

## FLOW-48 · publish the packet runner and native plugin examples

The [standalone packet examples](../tools/benchmarks/AuditLineflow/README.md)
cover ten cases in each language using only the exported SDK and packaged runtime.
PacketRunner runs one trusted synchronous processor in a child process. The
native fixture registers factories in a test catalog, cancels instances and
checks unload. Both sets passed in a clean external directory on Windows x64.

## HELP-5 · document Python trust boundaries and test restart after failure

[Execution help](../src/PythonProcessor/Help/Execution.md) describes the user
permissions of trusted scripts, shared process failures, native child cleanup
and the limits of cooperative shutdown. CodeflowTests::executionHelpRecovery
checks a 150 ms deadline in Separate process and a ValueError in Embedded.
Each failed invocation emitted no packet. After cancellation, republishing the
corrected handler and creating a new instance returned exactly one unchanged
packet. The tests exercise the backend directly with synthetic input.

## Node documentation authoring

Use `@processor(description="Short summary", documentation="## Usage\n...")`
or the class's own docstring for Markdown. `documentation_file="Help/Node.md"`
resolves under the module directory at Check. It conflicts with explicit
`documentation`. Inline snippets accept embedded text only. `Property` accepts
`description` for a short hint and `documentation` for longer Markdown notes.
Use `related=["native.hex-encoder"]`, `help_topic="topic.id"`, `author`,
`version` and `icon` for optional reference metadata. Check captures resolved
text and local raster images in the immutable published descriptor. Help reads
that descriptor without importing or executing the module.

Upgrade source by replacing decorator and Property `help=` with `description=`.
Guide topic IDs use `help_topic=`.
