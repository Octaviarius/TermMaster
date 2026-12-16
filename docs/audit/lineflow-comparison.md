# Lineflow developer API comparison

Audit date: 2026-12-16. Ten synthetic examples are implemented in
[AuditLineflow](../../tools/benchmarks/AuditLineflow). No network or real device is used.
All ten Python examples execute through the existing isolated CodeflowHost protocol.
All ten C++ modes implement the existing public header-only Processor ABI, compiled
with MSVC /O2, C++20 and Qt 6.12.0. No production API changes are proposed as delivered work.

## Measurement boundaries

Python includes parent framing, pipes, host scheduling, SDK dispatch and output/done
round trip; C++ measures direct synchronous accept/output/completed callbacks, without
registry wrappers or Lineflow graph traversal. These are deployment cost examples,
not a controlled language-speed comparison. Python parent scheduling and the test
client reader thread contribute to latency. Do not divide their timings to claim a
Python interpreter slowdown. Native submicrosecond timings are near timer resolution.

Packets contain NUL and ASCII (five bytes; four bytes for the binary length frame).
1000 Python and 10000 native serial invocations per case, no parallel terminals,
one unreplicated run during other audit activity. p50/p95/p99 are individual wall
latencies; throughput includes timing/list bookkeeping. No warmup subtraction.
Python memory is helper working set; native memory is the whole benchmark process,
including Qt and accumulated latency samples. Neither is incremental module memory.
Memory is sampled after each case, not an allocation trace or leak test.
Python create_ms covers create to ready including lazy host startup, but not Popen itself.
These ten fixtures exclude CPU/GPU, allocation counts, end-to-display latency and embedded Python.

| Case | Python p50/p95/p99 µs | C++ p50/p95/p99 µs | Python packets/s | C++ packets/s | Python WS MiB | C++ WS MiB |
|---|---:|---:|---:|---:|---:|---:|
| Pass | 223.8/267.0/305.3 | 0.1/0.2/0.2 | 4431 | 5581603 | 26.50 | 11.62 |
| Upper | 223.5/258.9/279.4 | 0.2/0.2/0.3 | 4448 | 4879001 | 26.33 | 11.73 |
| Replace | 224.7/266.1/297.3 | 0.2/0.2/0.3 | 4396 | 4554356 | 26.39 | 11.74 |
| Filter | 235.1/352.4/399.5 | 0.1/0.2/0.2 | 4067 | 6687174 | 26.33 | 11.75 |
| Delimiter | 249.0/353.7/401.9 | 0.2/0.2/0.2 | 3845 | 4727238 | 26.40 | 11.75 |
| Binary | 237.8/291.7/338.3 | 0.2/0.2/0.2 | 4122 | 4658313 | 26.46 | 11.75 |
| Checksum | 234.3/275.2/332.3 | 0.2/0.3/0.3 | 4220 | 4154549 | 26.61 | 11.75 |
| Parameters | 238.3/292.5/347.0 | 0.2/0.2/0.2 | 4141 | 4987034 | 26.25 | 11.77 |
| Duplex | 253.3/320.2/354.7 | 0.2/0.2/0.2 | 3870 | 5094503 | 26.38 | 11.77 |
| Diagnostics | 245.6/305.1/355.0 | 0.1/0.2/0.2 | 4015 | 6730834 | 26.72 | 11.77 |

Raw results: [Python](benchmarks/LineflowPython.json), [C++](benchmarks/LineflowCpp.json).

## Code and implementation cost

Each Python example is a standalone authored file; its direct dependencies are the
SDK and standard Python runtime. Native examples deliberately share one class and
switch, so per-case native file/LOC totals cannot honestly be presented as ten
independent plugin projects. The native source contains both example logic and
verification/timing infrastructure. The table gives Python nonblank physical LOC;
logic is the process/verify body and state initialization, with descriptor,
class/import, decorator and method declaration lines counted as framework code.
This mechanical split measures this implementation, not a minimum possible API cost.

| Case | Python files | Python nonblank LOC | Logic LOC | Framework LOC | Required API concepts | Native implementation complexity |
|---|---:|---:|---:|---:|---|---|
| Pass | 1 | 7 | 1 | 6 | Processor, Input, Output, handles | low; lifecycle contract remains mandatory |
| Upper | 1 | 7 | 1 | 6 | Processor, Input, Output, handles | low; lifecycle contract remains mandatory |
| Replace | 1 | 7 | 1 | 6 | Processor, Input, Output, handles | low; lifecycle contract remains mandatory |
| Filter | 1 | 7 | 1 | 6 | Processor, Input, Output, handles | low; lifecycle contract remains mandatory |
| Delimiter | 1 | 14 | 7 | 7 | Processor, Input, Output, handles | medium: bounded state/framing |
| Binary | 1 | 17 | 10 | 7 | Processor, Input, Output, handles | medium: bounded state/framing |
| Checksum | 1 | 14 | 6 | 8 | Processor, Input, Output, handles, Property | low; lifecycle contract remains mandatory |
| Parameters | 1 | 8 | 1 | 7 | Processor, Input, Output, handles, Property | low; lifecycle contract remains mandatory |
| Duplex | 1 | 12 | 2 | 10 | Processor, Input, Output, handles | low; lifecycle contract remains mandatory |
| Diagnostics | 1 | 10 | 4 | 6 | Processor, Input, Output, handles | low; lifecycle contract remains mandatory |

Native aggregate: one C++ source (311 nonblank lines including tests), one CMake file. Shared mandatory ABI concepts: Processor, Chunk, Callbacks, AcceptResult, configuration, accept, cancel; duplex also needs immutable port counts. Parameter registration/schema and plugin packaging add work beyond this standalone probe.

## Equivalence and acceptance

Pass preserves packet bytes; Upper transforms ASCII only; Replace replaces `ab`
within each packet (deliberately not across packet boundaries); Filter drops `#`
packets; Delimiter emits newline-terminated frames and retains a bounded tail;
Binary emits one-byte-length-prefixed payloads, retaining partial frames; Checksum
adds and verifies an additive modulo-256 byte; Parameters uses configurable ASCII
prefix Q:; Duplex uppercases Rx and lowercases Tx preserving port; Diagnostics
rejects ! packets with bounded diagnostic text. Binary and delimiter checks include
a split frame. Checksum checks valid and invalid data. Native checks cancellation
acknowledgement and rejection after stop. Python diagnostics tests log plus error.
These are demonstration protocols; the additive checksum is not cryptographic.

Both APIs support all ten scenarios. The C++ parameter setter demonstrates the
processor boundary but does not prove generated-form registration or persistence;
Python Property demonstrates descriptor validation and user parameters through the
actual host. Native checksum validation executes inside accept when its check parameter is true;
Python selects checking through a Property. Both validate valid and invalid packets
through their processing entry points. Native configuration reports the active prefix
and check flag, and its parameter override is asserted. Neither example claims a complete transport protocol.

## Recommendations

- **LF-01, measured, medium priority:** tiny-packet process round trips dominate these
  Python fixtures. Offer an explicit batching node or larger application packet
  boundaries where protocol semantics permit; never silently coalesce executor packets.
  Expected effect: amortized dispatch/framing cost; medium effort and packet-order risk.
  Confirm with equal graph-boundary native/process/embedded runs before selecting a backend.
- **LF-02, static API friction, medium priority:** ship a supported native synchronous
  processor adapter in the public SDK. The existing SyncProcessorNode is internal.
  Move common cancellation, bounds and exactly-once completion handling into that adapter.
  Expected effect: less copied lifecycle code, low throughput gain; medium effort,
  high lifecycle regression risk requiring existing cancellation/backpressure suites.
- **LF-03, static safety risk, high priority:** document and template bounded retained
  state. Python packet quotas do not bound arbitrary script heap or `pending += data`.
  Supply a bounded frame-buffer utility with explicit overflow policy. Medium effort;
  retain binary transparency, empty frames and chunk-boundary semantics.
- **LF-04, static onboarding friction, medium priority:** publish standalone native and
  Python test runners and minimal plugin projects. This probe imports a test Client
  because production Python package exports no host-independent public runner.
  Expected effect: shorter first-debug cycle; low/medium effort, low runtime risk.
- **LF-05, static API inconsistency, medium priority:** unify parameter authoring guidance.
  Python Property supplies defaults, validation and form metadata; native authoring
  uses Type/settingsSchema/defaults/create plus plugin lifetime handling. Generate
  both schema and validation from one native descriptor rather than duplicate them.
  Medium effort; preserve exact numeric ranges, unknown settings and atomic apply.
- **LF-06, documented limitation, medium priority:** distinguish process fault containment
  from security isolation and memory quotas. User code retains user permissions;
  one blocking occurrence affects its diagram host. Native code shares application
  address space. Add concrete troubleshooting for stalled handlers and host restart.
  Low documentation effort; do not imply that killing a host cancels native children.

## Illustrative API simplification (not implemented)

Current native shape:

```cpp
AcceptResult accept(Chunk input, Callbacks callbacks) override {
    callbacks.output({input.bytes.toUpper(), input.port});
    callbacks.completed({});
    return AcceptResult::Accepted;
}
// Author must also implement configuration(), cancellation and bounds.
```

Proposed public adapter shape:

```cpp
class Upper final : public SynchronousProcessor {
    Packets process(const Packet& input) override {
        return {{input.bytes.toUpper(), input.port}};
    }
};
```

The adapter must enforce supplied limits, owner-thread callbacks, cancellation,
exactly-once completion, nonconsuming rejection and owned payloads. It must not hide
packet aggregation. Python already expresses the common path as `return data.upper()`;
a useful next reduction is a public test runner rather than another decorator.

## Reproduction

```powershell
. .\.vscode\ExportEnvironment.ps1
cmake -S tools/benchmarks/AuditLineflow -B build/AuditLineflow -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/AuditLineflow
build/AuditLineflow/LineflowExamples.exe > docs/audit/benchmarks/LineflowCpp.json
python tools/benchmarks/AuditLineflow/RunPython.py
```

These commands replace the raw JSON records. Use a disposable checkout for reruns.
The table is a snapshot of the recorded run. See [matched backend timings](performance.md)
for a separate experiment that controls the facade and packet size.

## Per-case authoring and tooling comparison

Native counts below are incremental nonblank statement/declaration lines in each switch arm (braces and case labels excluded), plus the shared wrapper of 47 lines. They are not independent plugin totals. Shared checksum verify helper, parameter setters and lifecycle methods are charged to the common wrapper. Python framework counts use the mechanical definition above. Files are authored implementation files; build/runner files are shared infrastructure. Required entities are distinct named contract concepts, not AST symbols.

| Case | Python files / logic / framework LOC | C++ files / incremental logic / shared wrapper LOC | Required entities Python / C++ | Implementation Python / C++ | Connection Python / C++ | Debug Python / C++ |
|---|---|---|---|---|---|---|
| Pass | 1 / 1 / 6 | 1 shared / 2 / 47 shared | 4 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Upper | 1 / 1 / 6 | 1 shared / 2 / 47 shared | 4 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Replace | 1 / 1 / 6 | 1 shared / 2 / 47 shared | 4 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Filter | 1 / 1 / 6 | 1 shared / 3 / 47 shared | 4 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Delimiter | 1 / 7 / 7 | 1 shared / 12 / 47 shared | 4 / 7 shared | medium / medium, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Binary | 1 / 10 / 7 | 1 shared / 12 / 47 shared | 4 / 7 shared | medium / medium, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Checksum | 1 / 6 / 8 | 1 shared / 12 / 47 shared | 5 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Parameters | 1 / 1 / 7 | 1 shared / 2 / 47 shared | 5 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Duplex | 1 / 2 / 10 | 1 shared / 2 / 47 shared | 4 / 7 shared + 2 port methods | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |
| Diagnostics | 1 / 4 / 6 | 1 shared / 6 / 47 shared | 4 / 7 shared | low / low, lifecycle medium | inline/publish, low / plugin factory/package, medium | traceback + log, low / debugger + callback tracing, medium |

The C++ fixture combines useful logic and common lifecycle plumbing; the distinction is explicit to avoid claiming that a switch arm alone is a complete module. Memory and performance are per-case in the measurement table. Connection complexity describes actual deployment requirements, not exercised plugin packaging.
