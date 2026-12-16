# Architecture and maintainability

The project retains a desktop Qt Widgets design. Codegraph queries were scoped to this checkout and its local index. The index initially reported three pending changes. A retry after the active lock cleared reported up to date. Source checks filled gaps in C++ dispatch, test-only captures, build definitions and documentation. No production code was changed.

```mermaid
flowchart LR
    subgraph GUI
        A[App and TerminalController] --> R[ProcessingRouter]
        A --> S[Session and workspace settings]
        S --> Q[SaveQueue]
        R --> D[TerminalDisplay]
        D --> T[TerminalScreen and VtParser]
        D -->|keyboard paste mouse focus reply| R
        D -->|local echo| T
    end
    subgraph IO[Transport worker]
        B[Plugin device]
    end
    subgraph Worker[Processor execution]
        F[Lineflow and native nodes]
        F <--> H[Codeflow host or embedded runtime]
    end
    B -->|incoming bytes| R
    R -->|outgoing bytes| B
    R <--> F
    Q --> W[File worker]
```

The diagram summarizes responsibility. Bypass can avoid graph execution. Independent processors can have additional workers. [Worker ownership](../terminal-worker-execution.md), [persistence](../workspaces-and-sessions.md) and [processing](../processing-core.md) provide the detailed contracts.

## Findings from source and tests

| Boundary | What works | Evidence and remaining risk |
|---|---|---|
| Application → Core | [main.cpp](../../src/main.cpp) delegates to App. Qt parent ownership, QPointer, scoped guards and signals fit the event loop. | App orchestration stays in the GUI. A large controller now makes changes to docking, recording and transport setup cross-cutting (A-01). |
| Transport → GUI | [ThreadedSerialDevice](../../src/Core/src/Terminal/ThreadedSerialDevice.cpp) tracks native, queued and in-flight credits under a mutex. Epochs prevent cancelled remainders reappearing. One queued notification drains a bounded turn (up to 128 events with a 256 KiB pre-event threshold). | This is a per-device budget. A burst across many independent devices can still occupy a long turn. Shutdown at lines 134–158 invokes worker cleanup synchronously and joins. A blocking third-party call can delay it (A-02). No measured lock contention or deadlock. |
| Processing | [Router](../../src/App/src/Terminal/ProcessingRouter.cpp) caps bytes and chunks, tracks active bytes, schedules retries and limits work per turn. [ThreadedProcessor](../../src/Core/src/Processing/ThreadedProcessor.cpp) marshals callbacks. [Registry](../../src/Core/src/Processing/ProcessorRegistry.cpp) retains provider leases and constrains graph expansion. | Multiple ownership boundaries and serial completion matter most for small packets. Keep exactly-once completion, nonconsuming rejection, ordered outputs and quiescence. Cancellation cannot permit provider unload while callbacks remain. |
| Emulation → display | [Screen](../../src/Core/src/Terminal/TerminalScreen.cpp) retains decoder/parser state, explicit history limits and revisions. [Display](../../src/Core/src/Gui/Terminal/TerminalDisplay.cpp) caches font metrics keyed by font, DPI and scale. | `_afterInput` updates geometry and emits text and selection notifications even for a normal packet. At 32 × 200 this path runs 6,400 times per size. That is a call count implied by the fixture, not a measured signal fan-out. Avoid unnecessary selection work only after checking subscribers. |
| Layout | `_rebuildVisualRows` at 1317 reuses the immutable prefix when width, screen, wrap, reset and discard counters permit. | An eviction changes the discard counter, returning firstSource to zero. Long wrapped lines can also move the start backwards. `_layout` at 867 materializes visible cells before the revision check. Test a rolling index and a revision-only first pass for static repaints. Extra passes might make misses slower (P-04). |
| Persistence | [SaveQueue](../../src/Core/src/SaveQueue.cpp) limits pending plus finished entries to 128. Completion returns to the owner. Workspace/session APIs coordinate saves before replacement. | `flush` waits on the worker condition. [App](../../src/App/src/App.cpp) also synchronizes active settings during explicit saves. Never simply skip flush to meet a latency target. Stage immutable data, retain errors and keep UI cancellation semantics (P-03). |
| Extensions | Qt/C++20 interfaces and explicit plugin lifetimes support meaningful substitutes, with separate Python execution options. | [CodeflowHost](../../src/PythonProcessor/Runtime/CodeflowHost.py) reads partial frames and converts a byte buffer to bytes. It awaits handlers and coordinates stop. Arbitrary blocking or retained script state can affect the whole diagram. See [Python](lineflow-python.md) and [native](lineflow-cpp.md). |

### Copy and allocation review

Six explicit constructions from raw pointer plus size are worth instrumenting along a potential single input/output path. Router lines 114 and 347, ThreadedProcessor 449 and 161, and Registry forwarding 457 and 478. These constructions can copy payload contents. An ordinary QByteArray assignment may share storage. The actual path varies with bypass, wrappers, plugin, output count and cancellation. Six sites do not prove six allocations on every packet. A borrowed plugin buffer must be owned before an unload. First count visits, byte totals, size classes and lifetime per boundary using synthetic payloads. Compare native owned input with fromRawData supplied by a test plugin. Remove only redundant internal copies with a proven owned lifetime. Keep one mandatory ingress copy for borrowed data.

### Complexity and duplication

[Lexical scan](benchmarks/Structure.json) of **143 production .cpp files, 60,807 physical lines**, 1,638 matched qualified definitions. [Script](../../tools/benchmarks/ApplicationProfile/Structure.py) ranks functions using one plus occurrences of if, for, while, catch, case, logical AND/OR and ternary tokens. The second score weights decisions by brace depth to approximate reading burden. These are screening proxies for cyclomatic and cognitive complexity. They are sensitive to switches, lambdas, macros, raw strings and formatting. No formal CFG or Sonar score is claimed.

| Location, opening brace line | Body lines | Decisions + 1 | Nesting weighted | Review focus |
|---|---:|---:|---:|---|
| TerminalScreen::_csi 1281 | 409 | 165 | 382 | Protocol dispatch is inherently broad. Group by operation only with split-sequence tests. |
| TerminalInput::key 170 | 275 | 156 | 307 | Preserve modifier priority and Alt shortcut delegation. Extract pure encoding tables only for stable cases. |
| TerminalController::_materialize 1335 | 502 | 100 | 208 | Separate validation, callback binding and final installation. Failed setup must unwind exactly once. |
| TerminalController::moveGroup 2502 | 228 | 92 | 155 | Keep rollback and active selection together. Test reentrant closure. |
| WorkspaceProcessingEdit::apply 138 | 289 | 87 | 215 | Separate transaction plan from commit. Keep recovery and unknown fields. |
| ProcessorRegistry::properties 1688 | 377 | 86 | 379 | Isolate recursive descriptor expansion from value binding while retaining depth limits. |

The largest files are TerminalController (4,721 lines), ProcessorRegistry (2,736), App (2,201) and TerminalScreen (2,039). Codegraph found 54 callers of Registry create across graph and test uses. Its best-effort resolution is a navigation aid. A change to this API deserves integration coverage beyond a single fixture.

The scan found 75 **overlapping** ten-line windows repeated across files after excluding short lines, includes and line comments. These are neither 75 separate defects nor a duplication percentage. One verified cluster is registration and exception rollback in [Console](../../src/ConsoleTerminal/src/ConsolePlugin.cpp#L88), [Serial](../../src/SerialTerminal/src/SerialPlugin.cpp#L76) and [Socket](../../src/SocketTerminal/src/SocketPlugin.cpp#L62). Keep plugin-specific actions independent. A small shared registration guard is justified only if partial registration and cleanup behavior can be specified identically. Avoid adding another manager or virtual interface solely to reduce line count.

### Documentation drift and tests

[Terminal processing](../terminal-processing.md) matches the executable. The repository instructions still describe separate Simplex/Duplex settings. Likewise [connection intent](../terminals-and-serial.md#app-35-persist-requested-connection-state) and the device-loss tests describe desired state and automatic retry. Older actual-connected wording in the same document and AGENTS is unsafe guidance when diagnosing restoration. Align instructions and screenshots before designing new persistence behavior. Preserve the current format. The standalone ProcessingProfile target also needs a Qt Help link with this Core archive (V-03).

[Release verification](verification.md) covers parser, screen, graphics, transports, lifecycle, graph limits, schema, transaction, plugin and GUI boundaries. The opt-in capture failures show why a passed default suite alone cannot establish visual coverage. The most useful additions are a deferred-delete editor reopen test, blocked-factory responsiveness check, memory and close budgets for filled history, and a public plugin consumer test that exercises the same ten authoring examples through registration and unload.

See [priorities, alternatives and gates](recommendations.md).
