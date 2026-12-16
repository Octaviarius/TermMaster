# Interface and first-module evaluation

Windows x64, Qt 6.12.0, MSVC 2022 Release, 16 December 2026.
The production sources match `dc4e71f`. No physical transport was used.
No first-time participants have been observed. The two usability criteria
remain unscored.

## Visual matrix

The [capture inventory](benchmarks/Phase4/VisualMatrix.json) records dimensions
and SHA-256 for 38 native captures at each of 100%, 125%, 150% and 200% plus
18 additional captures at 100%. Machine-specific images stay local. Use the
[capture commands](verification.md#commands) with a fresh directory per scale.
Run TerminalDisplayTests separately at each scale. QtTest counts include setup
and cleanup.

| Suite | Passing entries at each scale | Coverage |
|---|---:|---|
| AppTests | 8 | Welcome, overflow, settings, connection types, controls and plugin window |
| TerminalProcessingTests | 4 | Processor selector and terminal processing |
| LineflowEditorTests | 3 | Editor, topology and processor properties |
| TerminalDisplayTests | 39 | Selection, wrapping, Unicode, geometry and painting |

The four sets of 83 command IDs and all 16 [versioned PNGs](../iconography.md)
matched. Visual inspection covered workspace guidance, tab navigation,
Favorites and topology labels, the processing bar, editor and connection
dialogs. At 200% the serial and socket pages require scrolling for lower
options. Dialog buttons remain visible. Overflow retained numeric order
through Terminal 11. The extra 100% runs passed eight AppTests and three
CodeflowEditorTests entries, including the retry, session identity, shortcut,
Inplace and processing captures.

Three native display runs at 200% reported Windows OpenClipboard failures.
The first affected incoming-line selection and subcell resize. The next two
affected double-click selection. A separate offscreen run and the final full
native run both passed 39/39. Clipboard contention remains a repeatability
risk. No clipboard behavior was changed.

## First module from packaged APIs

A fresh external directory contained only the [example project](../../tools/benchmarks/AuditLineflow/README.md)
and copies of the packaged plugin API and Python runtime. Native CTest passed
1/1. The native DLL loaded and unloaded. Both runners passed the same ten
cases. [Raw outputs](benchmarks/Phase4/FirstModule.json) include iteration
counts, working sets and latency. They are separate from the
[original comparison](lineflow-comparison.md).

| Step | Python | C++ |
|---|---|---|
| First pass-through | [Pass.py](../../tools/benchmarks/AuditLineflow/Pass.py) has seven nonblank lines. Declare ports, bind the handler and return the input bytes. | [VectorPlugin.cpp](../../tools/benchmarks/AuditLineflow/VectorPlugin.cpp) appends the input in case 0. The switch arm shares a class, factory, metadata and build with the other nine cases. |
| Ownership | PacketRunner manages the child process in a context manager. | SynchronousProcessor owns admission, output limits, completion and cancellation. The plugin still registers factories and must quiesce before unload. |
| First check | Run the script against the copied package with Python assertions enabled. Check ordered output tuples and logs. | Configure and build the plugin and runner, then run CTest. Inspect callbacks and the unload result. |
| Observed cost | 5.53 s for the runner including child startup and 1,000 calls per case. | 8.25 s configure and build, then 0.063 s for the runner at 10,000 calls per case. |

The pass-through p50/p95 was 227.2/269.6 µs for Python and 0.2/0.2 µs for
the native callback. Python includes child-process communication. The C++
measurement excludes application discovery and transport. One run cannot
establish a language speed ratio or time to learn either API. Python Upper
p95 rose from 258.9 to 361.4 µs and Checksum from 275.2 to 350.1 µs. Filter
and Delimiter fell by about 80 µs. Repeat before tuning individual handlers.
The Python path has fewer packaging steps for a first experiment. The C++
adapter reduces callback work while leaving the plugin lifecycle explicit.

## Participant protocol

Use five people unfamiliar with Termaster, one at a time. Give each a fresh
copy of a disposable synthetic workspace with two distinguishable terminals,
a neutral packet source and a known-good test graph. Use only a local fixture.
Reset between tasks. Keep the scoring key out of view. Record the first
answer before demonstrating any action. Built-in tooltips are allowed. A
moderator hint makes the setup assisted. Record an unavailable fixture as
unobserved.

1. Point to the tab close control. Ask what will happen immediately and after
   reopening the session. Record the prediction before the click.
2. On the named terminal, ask the participant to display incoming bytes in
   hexadecimal while sending outgoing bytes unchanged. Observe both paths
   using a synthetic packet such as `41 00` in hex. Do not name a mode or
   suggest an editor.
3. Ask which commands affect one terminal or all terminals and what the
   connect, disconnect and close icons mean. Record wrong targets separately
   from mistaken icon meanings.
4. Present a failed processing node. Ask the participant to describe the
   failure and restore processing. Record the first attempted action, help
   and whether traffic resumed without unintended bypass.

### Moderator scoring key

Count a close prediction only if it includes disconnection, retention of the
definition and disconnected restoration. Count an unaided setup only if the
intended terminal transforms Rx and preserves Tx bytes, including NUL, with
no hint. One valid path uses a 2×2 Lineflow root, an Rx HEX encoder and an
empty Tx lane. Verify results against [close semantics](../terminal-ui-requirements.md)
and [processing behavior](../terminal-processing.md). Score each criterion
separately. Each needs at least four successes among five participants.
Do not score missing observations as failures or infer either outcome from
screenshots. Use anonymous labels only and omit packet content from notes.

| ID | Close prediction and score | Rx-only result and help | Wrong scope | Icon interpretation | Fault recovery |
|---|---|---|---|---|---|
| P1 | — | — | — | — | — |
| P2 | — | — | — | — | — |
| P3 | — | — | — | — | — |
| P4 | — | — | — | — | — |
| P5 | — | — | — | — | — |
