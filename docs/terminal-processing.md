# Terminal processing

The group status bar and Terminal menu expose Buffered input, Send file and
Processing. Processing reveals one compact row: **Bypass** or **Lineflow**, a
single two-channel catalog selection and its editor button. Reusable 1x1 blocks
remain valid children inside either lane; they are not terminal modes.

The terminal's `settings/processing` stores `mode: bypass|lineflow`, one `lineflow`
selection and an `inplace/lineflow` definition map. Its local root ID is
`terminal.inplace.lineflow`, with two channels. Bypass retains the dormant diagram
and selection, without instantiating either. Only the current format is supported;
there is no reader or automatic conversion for removed terminal modes.

Catalog trees share the Lineflow origin/group layout, favorites and icon policy.
The terminal selector filters to 2x2 entries and adds its private Inplace entry.
Workspace favorites live under `state/processing/favorites`; Inplace never becomes
a shared favorite or workspace publication. Unknown favorite IDs remain saved.

Regression coverage includes [2x2 filtering and selection retention across Bypass](../tools/tests/LineflowEditor/TerminalProcessingTests.cpp#L326)
and [local two-channel Inplace editing](../tools/tests/LineflowEditor/TerminalProcessingTests.cpp#L496).

The side properties table expands the selected composition into stable occurrence
paths, including initial/final endpoint settings. Generated controls keep local
terminal overrides separate from saved definition defaults. Apply/Revert are
explicit. No-op Apply preserves runtime state. An active change validates and
prepares a new whole graph, saves atomically, then cancels and replaces the prior
graph. Separate buffering state is not retained across active graph edits.

```mermaid
flowchart LR
    Device[Transport] --> Rx[Lineflow Rx]
    Rx --> Display[Terminal model and display]
    Input[Commands / files / keyboard / replies] --> Tx[Lineflow Tx]
    Tx --> Queue[Bounded transport queue]
    Queue --> Device
    Input -. display-only local echo .-> Display
```

## Hierarchical occurrence properties

Status: FLOW-36 is implemented and verified (2026-11-19).

The terminal property table mirrors nested Lineflow occurrences. Repeated uses of
a reusable block have independent sections and terminal overrides. Composition
sections contain their child occurrences; property groups appear beneath the
responsible occurrence. Endpoint recording settings remain in their own sections.
Presentation stays flat: full-width shaded section headers collapse their fields,
with no tree indentation. Nested section captions use `/` paths. The selected
composition does not add a redundant root section. A native `QTableWidget` projects
logical section ancestry into flat rows through the private `ProcessingPropertyTable`
view helper. Section expansion and conditional-field activity determine row
visibility independently; folding a parent retains each child section's expansion
state. Native editor size hints are
resolved after polish/layout, before installing a cell into the view, so opening
properties in an already visible terminal does not compress controls.

Group and field-title presentation accepts `/`-separated hierarchy labels.
Python `Property(..., group="CustomProto/MoreData")` and native settings-schema
`x-group: CustomProto/MoreData` create the same nested group presentation. A
field's declared title supplies its display label; slash-separated title parts
can introduce further presentation sections. These labels do not rename field
keys, `x-settings-path` bindings, occurrence paths or stored overrides.

```python
payload_size = Property(int, default=16, title="Payload size",
                        group="CustomProto/MoreData")
```

Native C++ providers declare the corresponding metadata in their registered
version 1 settings-schema descriptor:

```yaml
properties:
  payloadSize:
    type: integer
    default: 16
    title: Payload size
    x-group: CustomProto/MoreData
    x-settings-path: payloadSize
```

Groups and occurrences can be collapsed and expanded. Their controls retain
unapplied drafts and per-field reset state while hidden. Reset restores inherited
values through the existing draft/apply flow. Apply and Revert retain their
existing atomic persistence and runtime replacement behavior.

Inline source nodes expose the parameter schema from their last Check/Apply
metadata, or the provider's initial template metadata. Opening properties never
imports or executes source or instantiates processors. Edit source remains
available when a source node declares no parameters. Native C++ properties come
from registered settings schemas; arbitrary private implementation fields are
not inspected. Object and array values continue to use their declared YAML or
custom editor rather than recursive object-property editing.

### FLOW-36 verification

Qt 6.12.0 / MSVC2022 x64 Release builds and all 73 CTest suites passed across
initial and corrective runs. The initial parallel run exposed an incomplete help
fragment and two Python startup timeouts under concurrent compilation/captures;
the help fragment was corrected and all three affected suites passed sequentially.
No timeout values or assertions were relaxed. Coverage includes native metadata,
implicit/declared slash groups, field-title paths, repeated nested occurrences,
conditional fields, retained drafts/reset/unknown overrides, synchronous editor
release and real checked Python parameters. Applying source changes immediately
refreshes the terminal tree without publishing a workspace definition.

Native Windows captures at 100% and 200% were inspected for expanded/collapsed
sections, readable labels, editor/reset alignment and Python property placement.
The final Debug application was built. `clang-format` and `git diff --check`
passed. Fixtures used synthetic packets and isolated temporary directories.
Expansion state belongs to the live panel and is not persisted between launches.

### FLOW-37 verification

The flat-section correction passed Release TerminalProcessingTests and
InlinePythonCodeTests, including real Python source metadata, retained overrides,
conditional fields and synchronous editor release. HelpSourceTests and
HelpBrowserTests also passed after the compiled help update. The first-show
regression opens properties inside an already visible host, verifies native
control minimum heights, then folds/unfolds and hides/shows the panel.

Native Windows captures at 100% and 200% were inspected for flat alignment,
full-width shaded headers, slash captions, normal field heights, source buttons
and retained drafts/reset controls. Release and final Debug application builds
passed. Changed C++ files were clang-formatted; `git diff --check` passed.
No data-format changes or device/network verification were introduced.

### FLOW-38 property-opening hang

The Release application reproduced a hang twice while individually folding the
Device section and painting the intermediate state with other sections visible.
The copied real-workspace probe mixed widths of 1000, 600, 480 and 1200 pixels.
External watchdog captures placed the GUI thread in Windows UI Automation
structure-change delivery, with `qwindows`, `UIAutomationCore`,
`UiaRaiseStructureChangedEvent` and COM callbacks on the stack. This evidence does
not establish a particular Qt internal defect or a cyclic accessible parent.

The view now uses real flat table rows rather than a visually flattened tree.
The private helper owns only presentation and section ancestry. Top-level sections use full-width headers. Parameter groups remain open within each node and show white titles on solid blue bars. Tooltips and accessible names retain the full
path. The table preserves nested expansion, typed conditional fields,
drafts and reset controls. Folding keeps editor instances alive. Clearing rows
synchronously destroys all editor widgets before the caller releases their draft
models. Standard Qt accessibility remains enabled.

Six post-change Release runs completed 432 terminal property operations across
six restored terminals and twelve passes per copy. Three runs additionally forced
accessibility active at 200% scale and traversed the native accessible table;
their failed-measurement counts were zero. AppTests, LineflowEditorTests,
TerminalProcessingTests, InlinePythonCodeTests, CodeflowAppTests and
CodeflowEditorTests passed in Release. The copied-workspace native presentation
was inspected at 200% with COM3 connected: table grid and neutral section headers
remained intact. The final Debug application build passed.

All runs used isolated copies of `G:/TMP/Tmaster` and verified unchanged source
hashes. Explicit hardware opt-in restored only the authorized COM3 connection;
other transports remained disconnected. No test packets or commands were sent.
These are GUI responsiveness checks, not transport-throughput acceptance. Raw
records and the before/after limits are described in the
[property-opening evidence](benchmarks/property-opening/README.md).

## Shared duplex selection

One graph instance handles both lanes. Children share its processing thread, with
packet boundaries and each port's FIFO preserved. Cross-port protocol output is
supported. A graph failure stops further graph processing on both lanes but leaves
the transport and requested connection intact. Faulted data is never silently
passed through. Explicit replacement or Bypass recovers processing. Pending file
and periodic producers stop on Tx failure; accepted transport bytes may drain.

## Terminal-local Inplace diagrams

An Inplace diagram belongs to exactly one terminal. Editing it uses an isolated
registry scope that retains provider leases. It is never published as a workspace
processor. Apply preflights schema/topology, occurrence overrides, bounded expansion
and concurrent session edits before persistence and runtime replacement. Node
renames rewrite valid occurrence paths; removal prunes only affected overrides.
Unknown unrelated settings survive. The root must retain two-channel topology.

## Packet execution

Each invocation owns one complete byte packet, including NUL and empty packets.
No implicit decoder accumulation or packet splitting occurs. Framers, Pacer and
explicitly configured decoder options own these behaviors. Keyboard, paste, mouse,
focus and protocol replies remain distinct from display-only local echo. Replies
never acquire command terminators. File and periodic producers honor graph and
transport backpressure. Output enqueue is not proof of delivery to a device.

## Recording

Fixed endpoint nodes offer opt-in packet recording. The actual terminal's final
endpoint additionally supports rendered-line recording after escape processing.
Rows are delayed until they leave the mutable primary screen for history; soft
wraps join logical lines. Remaining screen text can optionally be flushed at stop.
See [boundaries and observation branches](lineflow-boundaries.md) for file formats,
limits, cancellation and Tap branch semantics. Raw contents are not routine logs.

## Verification

Release integration coverage includes routing in both directions, graph faults
without disconnect, bounded queues and Stop, provider retirement, reentrant worker
factories, no-op Apply, private diagram isolation, node removal/rename, concurrent
save rejection, session restoration and shutdown. Synthetic transports are used by
default; verification does not send commands to hardware or external endpoints.

## Deferred terminal property editors

The terminal processing selector bar and properties container retain their existing
lifetimes. Property schemas, settings drafts and custom field editors are prepared
only when the properties container is shown. Hidden configuration and clean catalog
updates invalidate preparation without constructing editors. Hiding an already
prepared panel retains its draft; showing it again preserves unsaved edits. Editor
release remains synchronous before plugin factory removal.

Terminal configuration projection reads one merged overlay snapshot per projection,
then resolves schema fields from that snapshot. Application, terminal creation and
connection paths reuse an effective projection within their operation. These
snapshots are local to the operation, so subsequent application/workspace/session
changes are read afresh. Unknown values stay in the merged configuration. Connection
schemas remain owned by the registered terminal type, while the built-in appearance
schema is retained by the controller.

The isolated Qt 6.12.0 / MSVC2022 x64 Debug build and TerminalProcessingTests
passed on 2026-11-10 (14 active cases; two opt-in capture cases skipped by CTest).
Coverage includes hidden preparation, latest configuration, hide/show draft
retention, unknown override preservation, synchronous editor release and failed
Apply diagnostics. The native Windows visual capture passed separately and was
inspected for selector/property alignment and retained reset controls. The integrated
Release AppTests, LineflowEditorTests and TerminalProcessingTests also passed.
One copied real-workspace quick run measured session reopen at 174.62 ms, clean
App save at 4.31 ms and disconnected terminal addition at 30.88 ms; these are
exploratory single-cycle figures, not statistical performance guarantees. Raw
records are under `docs/benchmarks/application-profile/after-settings/`.

## Bulk terminal presentation updates

Session replacement, restoration and closing all terminal views use a nested
controller batch. Backend creation/teardown and each terminal's lifecycle/status
updates still run normally. The batch defers action predicates, controller
selection notifications and terminal-area show/focus work until its outer boundary.
Tab-widget signals and repaints are suspended during intermediate tab mutations;
their prior blocked/enabled states are restored exactly. Restoration selects the
last successfully materialized terminal, matching the existing ordered restore.
One final controller selection notification reports changed views; closing an
already empty collection emits none. Single-terminal creation and closure retain
their existing presentation path.

On 2026-11-11 the isolated Qt 6.12.0 / MSVC2022 x64 Release AppTests build
and full CTest run passed (46 passes including setup/cleanup, 22.54 seconds). The
four-terminal fixture checks one final selection/action refresh, no intermediate
tab signals, retained tab-widget signal/repaint flags, no notification for an
empty close, and a final selection observer reentering closeAll. The native Windows
fixture also passed; its capture was inspected for four disconnected tabs, final
selection, aligned tab controls and intact terminal/status presentation. Scoped
restoration and QPointer guards protect batch finalization across GUI callbacks.
Changed C++ files were clang-formatted and `git diff --check` passed. Tests used
synthetic disconnected backends; no real device or external endpoint was opened.

The integrated Release AppTests run also passed after combining the catalog,
regex, persistence and shutdown changes (22.59 seconds).

## FLOW-45 · label live graph selection and protect draft properties

The terminal bar labels immediate activation and the 2×2 root. For Rx-only
processing, place the operation on Rx and leave Tx empty. Property edits
must be applied or reverted before switching mode, graph or Inplace editor.
The active selection and pending properties survive blocked switches.
Windows TerminalProcessingTests passed 24 cases including both captures,
single-lane edits, Bypass retention and failed publication. The 1100×650
capture was inspected. Independent novice evaluation remains in phase 4.

## UI-47 · separate connection retry and processing fault details

The group status bar shows Reconnecting during the retry wait. An independent
Rx/Tx fault button opens the current terminal's diagnostics and reveals the
matching node section when the reported path matches the active property model.
Unknown paths fall back to lane state. No provider error payload is displayed
by these controls. Native Rx, Tx and retry captures were inspected. Both HEX
faults preserved the open transport and blocked traffic until explicit recovery.
Initial invalid graphs also rejected traffic.

An explicit editor Stop cancels both lanes together. An internal cause identifies
this state independently of exception text. The status shows Rx/Tx stopped
until restart, while provider failures show a fault. Neither permits bypass.
CodeflowAppTests exercises both cases over synthetic TCP loopback in Separate
process and Embedded. Checks cover NUL bytes, unchanged connection and saved
selection, no raw exception text and removal of the button after restart.
Set `TERMASTER_CODEFLOW_STATUS_CAPTURE` to an existing directory to save each
button. All four native Windows captures showed readable labels. Offscreen
captures in this environment substituted boxes for glyphs.
