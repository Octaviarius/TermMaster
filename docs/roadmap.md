# Development roadmap

This is the single milestone checklist for pending work. The original stages cover
[terminal UI requirements](terminal-ui-requirements.md) and
[process terminal planning](process-terminal.md). The [audit follow-up](#audit-follow-up)
uses separate priorities from the audit register.
Stages P1 through P4 and the FLOW-1 core are complete; remaining integration stages
await a separate start instruction.
Items within each stage are ordered; later stages depend on relevant earlier work.

## P1: Consistent terminal controls

- [x] Unify terminal toolbar control layout/order across backends and remove Close.
- [x] Add terminal tab context menus; connection/output/settings commands and separated Close.
- [x] Remove the redundant information strip above the terminal display.
- [x] Add Start all / Stop all to the Terminal menu and guarantee tab-menu Close.

These small changes address accidental closure and visual clutter first.
Preserve backend capability/state checks and verify the affected GUI.

## P2: Essential command input

- [x] Provide an editor and buffered send-on-submit mode, distinct from local echo.
- [x] Add byte-safe terminators: LF, CRLF, CR, NUL, none and custom sequences.
- [x] Add paste policy and direct multiline sending without an extra confirmation.
- [x] Add command history with Up/Down navigation and search.

Establish one submission path that handles partial writes, backpressure and
outgoing conversion without duplicating terminators. Verify exact bytes with
synthetic transports, including embedded NUL. Keep existing interactive input
available for shells.

Implemented contracts, limits and verification are recorded in [command input](command-input.md).

## P3: Settings presentation

- [x] Match reset button height to its adjacent control.
- [x] Show synchronized color codes and color samples in shared x-widget editors.
- [x] Style the settings window after the supplied Qt Creator reference, add
      navigation icons and retain the hierarchical tree and search.
- [x] Add an application-wide keyboard shortcut editor with command search and
      persistent shortcut assignments.

These changes can be implemented independently of command submission. Verify
alignment and rendering at supported display scales before marking them complete.

Delivered behavior and verification are recorded in [settings forms](settings-forms.md#settings-presentation-and-global-shortcuts).

## P4: Advanced sending

- [x] Add named favorite commands with per-command terminators.
- [x] Add bounded, cancellable sending with byte/line delays.
- [x] Add file sending as raw bytes or line by line, using the same send pipeline.
- [x] Add explicit disconnected-send policy: reject or retain a bounded queue.
- [x] Add periodic sending with an active indicator and a stop command.

Share ordering, cancellation and queue ownership with the P2 submission path.
The explicit reconnect/replay contract, byte-pacing semantics and verification are
recorded in [command input](command-input.md#advanced-sending).

## P5: Process terminal

- [ ] Implement a separate plugin for launching processes through stdio pipes.
- [ ] Separate process lifetime from its view; support reattachment to retained
      Termaster-owned endpoints and distinguish detach from terminate.
- [ ] Add an asynchronous process picker with filtering and process identity checks.
- [ ] Investigate attachment options for existing external processes and document
      the supported scope before exposing each method.
- [ ] Research native-agent/API-hook attachment on controlled fixtures, including
      output observation, input, asynchronous I/O and safe detach.

Ordinary process pipes come before invasive attachment research. Hooking remains
experimental and must not delay the usable launch mode. Detailed lifecycle,
platform limitations and verification boundaries are in the process planning doc.

## P6: Quake-style dropdown mode

- [ ] Add a Quake-style dropdown console window with a configurable global
      show/hide shortcut, preserving existing terminal sessions while hidden.

See [dropdown mode requirements](quake-console.md). Monitor, focus and normal-window
behavior must be defined before implementation. This is a future presentation
mode, not a new terminal backend.

## P7: Python integration

- [x] Implement Python-authored packet processors through the Codeflow SDK and external runtime.
- [x] Define diagram-owned interpreter lifetime, bounded IPC, diagnostics and execution deadlines.
- [x] Complete Codeflow integration/visual/performance acceptance.
- [ ] Add general application scripting beyond the processing SDK.

See [Python processors and Codeflow](python-and-codecs.md). Implementation and remaining acceptance are tracked in FLOW-6. The selected
execution mode is a diagram-owned external CPython process.

## P8: Stream codecs and packet input

- [ ] Add configurable encoding/decoding of incoming and outgoing byte streams.
- [ ] Support codec implementations in C++ and Python through a shared contract;
      native codecs must not require the Python runtime.
- [ ] Apply codecs to buffered packet submissions through the shared send pipeline.
- [ ] Provide SLIP packet encoding/decoding and HEX conversion as initial examples.
- [ ] Add codec selection for command input in place of the removed HEX toggle.
- [ ] Verify split frames, malformed input, bounded buffering, backpressure and
      cancellation with synthetic streams.

Python-authored codecs depend on P7; native codec work can proceed independently.
See [codec requirements](python-and-codecs.md#stream-codecs-and-packet-input).

## FLOW-1: Processing core

- [x] Deliver the shared asynchronous Processor contract and native factory registry.
- [x] Persist reusable ProcessorBlocks in the workspace without shared runtime state.
- [x] Prepare and execute bounded Lineflow compositions with cancellation and plugin leases.
- [x] Verify synthetic processing and a real native plugin lifecycle.

The delivered scope and execution contract are recorded in [processing core](processing-core.md).

## FLOW-2: Terminal processing lifecycle and routing

- [x] Define routing of byte chunks versus packets, outgoing input kinds and local
      echo. Command terminators must not be appended to protocol replies.
- [x] Define bounded receive ingress and transport backpressure behavior before
      connecting asynchronous processors to live input; report overflow explicitly.
- [x] Add an App-owned coordinator with independent Rx and Tx instances, supporting
      either a workspace Lineflow block or one registered Processor per direction.
- [x] Route device input through Rx to the display and outgoing data through Tx to
      the existing bounded transport queue, preserving ordering and datagram boundaries.
- [x] Add pass-through selection and safe replacement: cancel/quiesce the old runtime,
      handle buffered state explicitly and prevent old output reaching the replacement.
- [x] Verify chunk splits, delayed output, multiple results, reconnect, replacement,
      queue saturation and plugin unload using synthetic transports.

This stage makes processing usable without requiring the full editor. It must not
silently change protocol reply, paste, keyboard, packet or local-echo semantics.

## FLOW-3: Unified processor registration

- [x] Extend the common catalog to include native processors, saved workspace
      Lineflow blocks and saved code processors through the same registration contract.
- [x] Register a validated definition when an editor saves it and repopulate workspace
      entries when opening a workspace; expose catalog changes to selectors and editors.
- [x] Provide a stable identifier, display name, defaults, configuration schema,
      editor metadata and an instance factory for each entry, independently of origin.
- [x] Create independent Processor instances on demand; registration must not execute
      user code or create a running processing chain.
- [x] Resolve nested entries through the catalog and reject cyclic compositions.
- [x] Define update/removal and provider shutdown: preserve unavailable references,
      keep active instances safe and apply definition changes through explicit replacement.

No dedicated processor plugin is required. Any plugin may register processors;
workspace and code editors publish their definitions into the same catalog.
P8 remains the codec capability checklist.

## FLOW-4: Workspace Lineflow editor

- [x] Replace prototype-only tree contents with workspace block definitions and the
      registered processor catalog; provide block creation, naming, duplication and removal.
- [x] Preserve drag/drop ordering and nested block insertion with cycle checks.
- [x] Generate selected-node forms from schemas and x-widget registrations; support
      plugin-owned editors without coupling them to runtime instances.
- [x] Keep edits as drafts with explicit Apply/Cancel and validate before persistence.
- [x] Add node rename refactoring that handles affected occurrence overrides and
      references, including closed sessions; preflight failures must not leave partial changes.
- [x] Preserve unavailable processor definitions visibly and explain why execution
      is unavailable without silently replacing or removing those nodes.
- [x] Verify editor state, nested reuse, renaming, persistence failures and plugin
      removal, with native visual acceptance at supported display scales.

The delivered editor and persistence acceptance are recorded in
[Lineflow editor](lineflow-editor.md). No freely connected graph or ControlFlow
nodes are part of Lineflow.

## FLOW-4.1: Configurable nodes and catalog groups

- [x] Replace placeholder native operations with independent Processing/Nodes implementations.
- [x] Add Gate enabled by default, configurable Framer and HEX/Base64 encoder/decoder pairs.
- [x] Preserve stream state across reads and enforce packet finalization, strict decoding and bounds.
- [x] Add descriptor group metadata and Native/Workspace subgroup presentation with search.
- [x] Keep operation names wider than processor classes across model resets and user resizing.
- [x] Verify binary splits, schemas, lifecycle, grouped forms and native 1x/2x captures.

Configuration and byte-boundary contracts are specified in
[processing nodes](processing-nodes.md).

## FLOW-5: Terminal selection and private properties

- [x] Add compact independent Rx/Tx selectors for a block, elementary processor or bypass.
- [x] Persist selections and private configuration in each terminal's session settings.
- [x] Show properties in a side table, grouped by node name in expanded Lineflow order;
      distinguish repeated nested occurrences and expose the default/inherited value.
- [x] Reset individual overrides without modifying the shared workspace definition.
- [x] Apply changes through a prepared replacement plan; do not mutate an active runtime.
- [x] Show node-path errors, busy/cancelling state and bounded diagnostic counters
      without recording payloads by default.

- [x] Store reusable definitions in individual workspace-owned YAML files with
      bounded create/edit/delete transactions and recovery.

See [terminal processing](terminal-processing.md) for UI and acceptance details.
Private values resolve over workspace node configuration and processor defaults.
Rx/Tx and different terminals must remain independent even when sharing a block.

## FLOW-6: Python processors and Codeflow

Implementation contracts are recorded in [Python processors and Codeflow](python-and-codecs.md).
The selected mode is an external CPython process per independently instantiated
diagram; Codeflow occurrences within that diagram share one environment.

- [x] Record the declarative Processor/Property/port API, source revisions and ownership.
- [x] Stage 1 — select diagram-owned process execution, external interpreter/venv selection
      and the standard Qt source editor without an embedded runtime dependency.
- [x] Stage 2 — implement inherited descriptors, immutable typed configuration,
      generated settings forms, conditions and validated 1x1/paired 2x2 byte ports.
- [x] Stage 3 — implement the processing path with independent instances, raw-byte IPC,
      per-lane admission, output limits, deadlines, errors and cooperative/forced stop.
- [x] Stage 4 — provide source editing, diagnostics, Properties/Ports previews and
      isolated synthetic packet tests with explicit input encoding and lane selection.
- [x] Stage 5 — integrate explicit source paths, conflict-detected atomic source saves,
      checked catalog publication, source digests and processing restart/stop.
- [x] Stage 6 — expose declared native/Lineflow child handles through asynchronous RPC,
      including startup calls, retained providers and cancellation/quiescence.
- [x] Stage 7 implementation — add explicit venv creation, offline local-package installation,
      bundled help and synthetic SDK/Core/Release-profile acceptance fixtures.
- [x] Complete final affected Release suites and record compatibility/lifecycle results.
- [x] Complete native editor/terminal visual acceptance at supported display scales.
- [x] Run the Release profile and record actual cold/hot throughput, paired fairness and shutdown results.
- [x] Build final Release and Debug applications and record remaining limitations.

General application scripting, arbitrary N/M typed ports, computed visibility,
live property setters, generators, language-server completion, automatic dependency
resolution and general Python heap quotas remain extensions. Source/catalog saves
are separate transactions; managed-copy conveniences are not implied by path editing.
Native-only diagrams remain independent of Python. P5/P6 do not block this work.

## FLOW-7: Processing timing and compact terminal controls

- [x] Move byte/line delays and rate limiting into the asynchronous native Pacer node.
- [x] Stream Lineflow output between busy stages under bounded resident queues.
- [x] Preserve packet atomicity, cancellation, partial writes and bounded file ingress.
- [x] Keep mode, terminator, draft and Rx/Tx selection compact; move history and sending tools into popups.
- [x] Verify synthetic timing/lifecycle tests and native 1x/2x rendering.

See [processing nodes](processing-nodes.md) and [terminal processing](terminal-processing.md).

## FLOW-8: Variable processor ports and paired Lineflow

- [x] Add validated processor port metadata and owner-thread asynchronous lifecycle output.
- [x] Execute 1x1/2x2 Lineflow, nested shared nodes and independent Rx/Tx traversal.
- [x] Replace the operation tree with a native Qt palette/canvas/properties editor.
- [x] Support shape-aware drag/drop and movable, resizable, persistent dock panels.
- [x] Select one shared 2x2 flow per terminal with atomic persistence and cancellation.
- [x] Verify binary routing, cross-port responses, idle output, bounds and native 1x/2x rendering.

- [x] Name processor ports and display input/output direction at node connectors.
- [x] Flip a shared node's port pairs with persisted occurrence metadata and runtime parity.

## FLOW-9: Compact Lineflow table

- [x] Use compact tinted rows, centered names/classes and numbered stages.
- [x] Align endpoints, wires and border-centered port chevrons on shared lane axes.
- [x] Add inline 180-degree rotation while preserving port identity and draft settings.
- [x] Generate meaningful unique occurrence names, with no suffix on the first instance.
- [x] Verify affected behavior, native 1x/2x captures and the Debug application build.

## FLOW-10: Duplex codecs

- [x] Register HEX Codec and Base64 Codec as native 2x2 nodes with named ports.
- [x] Expose independent encoder/decoder settings with usable defaults.
- [x] Reuse unary codecs while preserving separate incremental state and packet boundaries.
- [x] Verify bounds, reentry, cancellation, rotation and native settings forms.

## FLOW-11: Terminal-local processing and workspace restoration

- [x] Filter Lineflow palettes and terminal selectors by the current topology.
- [x] Restore each workspace's last session after terminal factories are available.
- [x] Move buffered-input/file/processing controls to status-bar actions and the Terminal menu.
- [x] Historical terminal profiles were superseded by the unified FLOW-28 selector.
- [x] Edit local diagrams with the existing Lineflow editor and prepare them in isolated registry scopes.
- [x] Preserve atomic saves, private occurrence refactoring, plugin leases and callback lifetimes.
- [x] Verify synthetic routing/persistence, failure cases, native 1x/2x layouts and affected builds.

## APP-12: Main-window shutdown

- [x] Exit after an accepted main-window close independently of auxiliary windows.
- [x] Preserve persistence-error close veto and normal resource destruction.
- [x] Verify bounded subprocess exit, open-console shutdown and affected builds.

## APP-14: Processing faults and terminal input controls

- [x] Preserve transport connections and requested state on processing errors.
- [x] Keep failed lanes blocked and stop Tx producers without resetting processors.
- [x] Show sending controls only for file or periodic production.
- [x] Add a checkable per-terminal Local echo toolbar/menu action.
- [x] Verify failure isolation, recovery, selection state and native Windows controls.

## FLOW-12: Packet processing contract

- [x] Use whole byte packets for all processor invocations and remove boundary modes.
- [x] Preserve packets through ingress, routers and compositions without implicit splitting.
- [x] Finalize codecs per packet and make HEX pair accumulation explicitly optional.
- [x] Keep Framer as an explicitly buffering stage and Pacer as configured timing transformation.
- [x] Rebuild hosted modules and verify packet boundaries, lifecycle and affected application tests.

## FLOW-13: Delimiter and timed framers

- [x] Simplify delimiter framing to a terminator and optional byte count, default zero.
- [x] Add idle-gap framing with asynchronous output during silence.
- [x] Preserve host memory bounds, cancellation and callback lifetime contracts.
- [x] Verify direct nodes, compositions, terminal routing and native settings forms.

## FLOW-14: Streaming regex benchmark

- [x] Verify native MSVC build compatibility and record upstream blockers.
- [x] Build pinned PCRE2-8 and Vectorscan with the same MinGW Release toolchain.
- [x] Validate binary packet boundaries and group extraction, including DFA continuation.
- [x] Measure repeated isolated throughput, component memory, process memory and compilation.
- [x] Record reproducible scripts, raw data and decision limitations without selecting a production engine.

## FLOW-15: Pattern framing and output templates

- [x] Pin PCRE2-8/JIT and its SLJIT dependency as submodules without configure-time downloads.
- [x] Add binary Pattern Framer with hard-partial matching and bounded cancellation-safe state.
- [x] Compose frames from nested numeric/named captures, byte literals and an empty/full-match default.
- [x] Verify template validation, packet boundaries, terminal routing and native generated settings.
## FLOW-18: Packet timestamp templates

- [x] Register a native Timestamp node with Qt date/time formatting and local/UTC selection.
- [x] Compile binary-safe output templates with packet/time placeholders and ANSI byte escapes.
- [x] Preserve packet boundaries, output ownership, cancellation and atomic byte limits.
- [x] Verify generated settings, binary templates and Framer-to-Timestamp composition.
## FLOW-19: Live Timestamp preview

- [x] Select a generated auxiliary preview through the Timestamp schema's x-widget.
- [x] Render actual substitutions with editable sample bytes and template-only ANSI coloring.
- [x] Refresh current time on randomized 100–1000 ms intervals while visible.
- [x] Verify draft updates, bounded output, timer shutdown and native plain/color rendering.
## FLOW-20: Prepared formatting and typed slots

- [x] Pin fmt 12.2.1 as an initialized submodule with no configure-time downloads.
- [x] Add Core Formatting schema, typed values, immutable prepared formatters and per-plan usage masks.
- [x] Evaluate only requested Timestamp clocks/date text while always advancing accepted packet indices.
- [x] Integrate datetime, Unix/boot units, standard number formatting and persistent live preview state.
- [x] Verify Debug/Release behavior and record a reproducible Release formatting benchmark.
## FLOW-21: Packet compression

- [x] Register native Compress/Uncompress nodes with generated settings.
- [x] Support independent zlib, gzip and raw DEFLATE packets with configurable compression parameters.
- [x] Enforce strict complete streams, checksums, output limits, bounded work and optional concatenated members.
- [x] Verify independent fixtures, packet composition, native forms and Python zlib interoperability.

## FLOW-23: Binary packet lengths

- [x] Register native Length Wrap/Length Unwrap nodes with generated settings.
- [x] Support prefix/suffix, 1/2/4/8-byte fields, byte order, field counting and signed adjustment.
- [x] Preserve whole packets and reject length mismatch, underflow, overflow and host-limit violations atomically.
- [x] Verify independent vectors, packet/configuration boundaries, lifecycle and native settings forms.

## SETTINGS-5: Discriminated variant forms

- [x] Generate common and selected-branch fields from root oneOf string const variants.
- [x] Preserve inactive drafts, validation errors, custom editor lifetimes and inheritance.
- [x] Project active processor/terminal configurations and preserve unknown settings.
- [x] Verify schema/model/GUI integration and native rendering at scales 1 and 2.

The supported subset and persistence contract are recorded in
[settings forms](settings-forms.md#discriminated-variant-forms).


## FLOW-24: Variable packet lengths

- [x] Add Fixed/Varint root oneOf settings to Length Wrap and Length Unwrap.
- [x] Support every Fixed width from 1 through 8 with integer step 1.
- [x] Encode canonical unsigned ULEB128/Protobuf uint64 prefixes, bounded to 1–10 bytes.
- [x] Count actual prefix width with the minimal self-consistent layout and enforce it on unwrap.
- [x] Reject malformed lengths and bound packet work/output without changing transport lifecycle.
- [x] Verify independent vectors, inactive draft normalization, actual Lineflow forms and native 1x/2x rendering.

See [processing nodes](processing-nodes.md#length-wrap-and-length-unwrap).

## FLOW-25: Packet checksums

- [x] Register independent Checksum Wrap/Checksum Unwrap nodes in Integrity.
- [x] Support Sum 8, XOR 8, exact named CRC presets and bounded Custom CRC parameters.
- [x] Add payload-only prefix/suffix fields with independent byte order and reflection.
- [x] Generate preset/custom forms with inactive draft retention and normalized Apply.
- [x] Verify independent vectors, custom reference recurrence, lifecycle, limits and Lineflow forms.

See [processing nodes](processing-nodes.md#checksum-wrap-and-checksum-unwrap).

## SETTINGS-6: Hexadecimal integer editing and reset alignment

- [x] Add a descriptor-selected hexadecimal editor preserving numeric configuration and invalid loaded types.
- [x] Present Custom CRC polynomial, initial register and final XOR in hexadecimal.
- [x] Align reset buttons with actual native frames and checkbox indicators in both settings hosts.
- [x] Verify typed uint32 edits, inheritance, branch retention and native rendering at scales 1 and 2.

## FLOW-26: Configurable packet byte stuffing

- [x] Register Stuffing Wrap/Stuffing Unwrap in Framing with hexadecimal byte editors and numeric persistence.
- [x] Support configurable delimiter, escape, two replacement codes and none/suffix/both boundaries.
- [x] Preserve independent whole packets and reject malformed bodies/boundaries atomically within host limits.
- [x] Enable Unwrap stream framing by default with bounded pending state, multiple outputs and split escape support.
- [x] Verify independent binary vectors, lifecycle, stream/Framer composition and native 1x/2x Lineflow forms.

See [processing nodes](processing-nodes.md#stuffing-wrap-and-stuffing-unwrap).

## FLOW-27: Paired processor families

- [x] Give Length, Checksum, Stuffing, HEX, Base64 and Compression separate family descriptor owners.
- [x] Assemble common plus selected-direction fields before unary form creation and construct only the selected implementation.
- [x] Offer three fixed-topology catalog choices per family and one generic duplex Codec implementation.
- [x] Share wire parameters once, retain independent direction state/limits and acknowledge both child cancellations.
- [x] Verify exact descriptors/editors, counted factories, bidirectional compositions, lifecycle and native 1x/2x forms.

## HELP-1: Contextual module documentation

Delivered as compiled Qt Help packages with native offline navigation and contextual F1.

- [x] Assess Markdown/schema generation and Doxygen API documentation boundaries.
- [x] Package module-owned help and generated parameter reference with stable context topics.
- [x] Add a short, compiled end-to-end developer tutorial for implementing, building, registering and unloading a custom processor plugin.
- [x] Add offline Widgets navigation, search and selected-node Help/F1 integration.
- [x] Verify missing topics, plugin unload, resource paths, links and native rendering.

## HELP-2: Third-party components and credits

- [x] Inventory direct source dependencies, copied icons and available Qt deployment SBOMs.
- [x] Collect selected Qt module and bundled-component notices; exclude project-owned artwork.
- [x] Package a versioned dependency manifest and verbatim license/NOTICE texts.
- [x] Add the Third-party components page with credits, source links and license viewing.
- [x] Verify packaged offline availability and exact notice coverage for shipped components.

The Windows x64 Release package includes the notice bundle and compiled help;
packaging acceptance is complete.

## PERF-1: Application performance investigation

- [x] Measure copied real workspace lifecycle in Release and Debug without connecting restored terminals.
- [x] Measure native resize, repaint/cache controls, history grid resize and synthetic processing throughput.
- [x] Exercise explicitly authorized COM3 binary loopback and retain byte-comparison results.
- [x] Attribute expensive paths with temporary scope timers and capture the bounded close-only hang stack.
- [x] Restore production sources and record prioritized remediation, reproducible probes and raw evidence.

See [application performance](application-performance.md) and
[processing performance](processing-performance.md). System-wide sampled CPU
tracing was unavailable under the current Windows policy.

## PERF-2: Prioritized performance remediation

- [x] Finish processor cancellation/retirement before Qt event-queue destruction.
- [x] Reduce cold row-layout work, repeated glyph metrics and unnecessary renderer cache invalidation.
- [x] Avoid full-history repair for height-only terminal resize.
- [x] Separate session save from global terminal configuration application.
- [x] Cache parsed schemas/defaults and lazily construct hidden processing editors.
- [x] Narrow unchanged/metadata-only workspace persistence without weakening transactions.
- [x] Reuse effective settings snapshots with correct overlay/schema invalidation.
- [x] Bound partial regex rescanning and reduce small-packet Lineflow overhead.
- [x] Measure and improve large-catalog search, drag validation and batched tab updates.

Remediation measurements and remaining limits are documented in
[application performance](application-performance.md) and
[large-catalog interaction](lineflow-editor.md#synthetic-large-catalog-timing).
General regex complexity and worst-case custom validation costs remain explicit limits.


## PERF-3: Cold catalog drag validation

- [x] Share immutable settings descriptors by exact normalized bytes within each bounded validation pass.
- [x] Parse a full owner draft once and reuse prepared metadata for all publication checks.
- [x] Route both editor drop-probe APIs through the direct draft validation path.
- [x] Preserve fresh provider checks, whole-catalog dependencies, bounds and authoritative commit validation.
- [x] Verify schema/default isolation, graph and provider lifetimes, native timing and affected Debug/Release builds.


## LOG-1: Workspace-aware application logging

- [x] Integrate the bounded asynchronous named logger in Core and bridge main-process Qt categories.
- [x] Add generated global preferences, rotation and a validated tag-level table.
- [x] Route active workspace logs beside its file and otherwise use the user application log directory.
- [x] Instrument application, storage, plugin, transport, editor and processing lifecycle/trace boundaries without payloads.
- [x] Verify file opt-out, routing/failure recovery, privacy, queue/rotation and shutdown in Debug/Release and native settings rendering.


## PERF-4: Native resize and drawing reuse

- [x] Measure empty and 10,000-history-line native width/height/diagonal resizing on isolated workspace copies.
- [x] Review mature terminal rendering/resize approaches and retain the existing Qt Widgets engine.
- [x] Remove full interior wide-cell repair on width changes and retain truncation/cursor/history contracts.
- [x] Reuse bounded prepared shapes and opaque raster fragments; preserve decorations, graphics and fractional-DPI fallback.
- [x] Cache unchanged palette SVG icons and avoid redundant viewport background preparation.
- [x] Record native DPI/pixel comparison, passed Release/affected Debug suites, paired results and the host-blocked full Debug rebuild limitation.


## VIEW-2: Lossless retained rows and visual wrapping

- [x] Retain the project renderer and start directly from dev; preserve VIEW-1 experiments in history.
- [x] Analyze VS Code/Scintilla source/display separation and retain scripted reference evidence.
- [x] Preserve history cells/revisions on width changes and budget actual retained cells.
- [x] Track automatic wrap boundaries and project source rows into independent visual rows.
- [x] Add a persisted visual-wrap setting and horizontal scrolling with wrapping disabled.
- [x] Map selection, copying, cursor, IME, mouse and image origins through the visual index.
- [x] Complete correctness, native visual/DPI, Debug/Release and resize/scroll verification; record the unrelated Pacer timing failure.

Later stages:

- [ ] Incremental/paged mapping and configurable disk-backed unlimited history.
- [ ] Whole-history search, line/rectangle selection, font zoom and whitespace/control visualization.


## APP-16: Session order and terminal interaction

- [x] Persist native tab order by object UUID through the existing session owner.
- [x] Preserve unavailable-provider slots and validate bounded presentation metadata.
- [x] Add selected-terminal wrap controls to View and the terminal toolbar.
- [x] Add Unicode double-click word selection across logical and visual wrapping.
- [x] Specify complete detached terminal windows, host-aware commands and lifecycle in [terminal windows](terminal-windows.md).

## APP-17: Detached terminal windows

- [x] Move the existing terminal panel between native tabs and secondary windows without replacing runtime state.
- [x] Provide host-aware menus, icon-only toolbars and status-bar controls.
- [x] Support native tab drag-out, explicit return, X-to-return and explicit terminal closure.
- [x] Persist detached geometry and toolbar/status visibility through the session owner; restore disconnected.
- [x] Cover save veto, provider recovery, reentrant host moves and complete application shutdown.
- [x] Verify Debug/Release builds and native interface at 100%, 125% and 200%; see [terminal windows](terminal-windows.md) for limits.

## PERF-18: Detached window resize

- [x] Remove full-document settings updates from native geometry events.
- [x] Capture presentation explicitly before save and provider unload.
- [x] Verify geometry-only changes preserve session metadata until capture and remain independent of metadata size.

## APP-18: Native terminal docking

- [x] Host existing terminal panels in native split/tabbed docks inside the main window.
- [x] Keep commands targeted to the focused terminal, with tab/dock/secondary-window transfers.
- [x] Persist bounded native dock layout and restore provider placement disconnected.
- [x] Verify identity, live connections, lifecycle, native gestures/appearance and Debug/Release builds.

## APP-19: Sticky terminal dragging

- [x] Tear ordinary tabs into complete windows during the held gesture after a sticky threshold.
- [x] Preview return, split, tabification and outer-edge docking destinations on Windows.
- [x] Convert unaccepted native dock tear-outs into complete secondary windows.
- [x] Preserve panel identity, live runtime state, focused commands and explicit presentation persistence.
- [x] Verify native gestures at 100%, 125% and 200%, Debug/Release builds and lifecycle scenarios; see [terminal windows](terminal-windows.md) for the Qt offscreen limitation.

## APP-20: Unified terminal tab groups

- [x] Define split/tab-group/window ownership and local command targets.
- [x] Replace per-terminal docks with native splitter trees of tab groups.
- [x] Add translucent ghost-tab drag/drop between windows and edge splits.
- [x] Keep terminal controls and status bars in each group, with configurable placement.
- [x] Return complete secondary-window group trees through window navigation.
- [x] Persist bounded layout trees and preserve unavailable-provider positions.
- [x] Verify lifecycle, native ghost-tab drag/cancellation at 100%, 125% and 200%, visual layouts and Debug/Release builds.


## APP-21: Distinct terminal group surfaces

- [x] Enclose toolbar, tabs, terminal and status bar in one clearly visible group frame.
- [x] Keep compact terminal controls attached to their group and remove global duplicates.
- [x] Provide direct hidden-tab selection from a drop-down menu.
- [x] Verify command targeting, overflow safety, native dragging and visual layouts.


## APP-22: Whole terminal group dragging

- [x] Render tab scroll buttons on opaque, clearly visible surfaces.
- [x] Scroll overflowing tab strips with the wheel without changing the terminal.
- [x] Move exact groups between native splits/windows and detach whole groups.
- [x] Verify runtime identity, persistence, shutdown reentry and native gestures.


## APP-23: Neutral terminal group frames

- [x] Retain uniform neutral panel boundaries without focus/click accent outlines.
- [x] Remove obsolete visual activation state; verify focused commands, group transfers and native appearance in Debug.


## APP-24: Window and tab naming

- [x] Use workspace/session paths and stable persisted numeric secondary-window suffixes.
- [x] Display plugin-provided terminal type/shell labels while preserving saved object names.
- [x] Fit the square hidden-tab button to the complete tab-strip height.
- [x] Verify persistence validation, plugin lifecycle, font/DPI geometry and native transfers.


## APP-25: Generated word names

- [x] Port the former syllable-based default naming implementation (superseded by APP-33).
- [x] Replace adjective/noun defaults for new sessions and unnamed terminals.
- [x] Remove the obsolete generator/dictionaries and verify prototype parity and name persistence.


## APP-26: Narrow hidden-tab button

- [x] Halve the menu button width while preserving full strip height; verify native 100%/200%, font changes and overflow navigation in Debug.


## APP-27: Disable the common toolbar

- [x] Disable the main toolbar in code while retaining group-local controls and stored preferences; verify Debug configuration/view tests and native appearance.


## APP-28: Default terminal connection shortcuts

- [x] Register shared editable defaults for active-terminal start, stop and reconnect, plus session-wide start/stop.
- [x] Resolve backend operations by semantic role and retain exact group/window targeting.
- [x] Preserve terminal Ctrl control bytes and explicit saved shortcut priority, including disabled bindings.
- [x] Complete Debug/Release regression suites and native Windows keyboard/settings verification.


## APP-29: Shortcut visibility and usable action-layout settings

- [x] Show canonical connection bindings in main/secondary menus and tab context menus.
- [x] Use Alt+C/V/X editing defaults and move remaining application defaults off plain Ctrl keys.
- [x] Replace raw action-selector YAML with native ordered list editors preserving drafts and unavailable plugins.
- [x] Complete Debug/Release and native Windows GUI acceptance.


## APP-30: Four-port Bypass

- [x] Register native.duplex-bypass with distinct named two-input/two-output ports.
- [x] Preserve independent packet boundaries, binary/empty payloads, limits and cancellation.
- [x] Verify Debug/Release CodecProcessorTests and application integration.


## APP-31: Input toggle shortcuts

- [x] Assign Ctrl+Shift+B to buffered input and Ctrl+Shift+E to local echo.
- [x] Verify focused main/secondary toggling and build Debug.

## APP-32: Terminal connection snapshots

Historical milestone. APP-35 supersedes the original open-state criterion.

- [x] Save actual per-terminal connected state before normal shutdown.
- [x] Restore open connections after rebuilding terminal layout and processing.
- [x] Preserve unavailable providers and clear explicitly closed views.
- [x] Verify mixed states, provider recovery and process-exit persistence.

## PERF-19: Docking, secondary close and startup investigation

- [x] Add isolated, disconnected configured-workspace and synthetic docking probes.
- [x] Compare native Windows Debug and Release through actual paint delivery.
- [x] Attribute slow framework calls with diagnostic scopes and controlled experiments.
- [x] Audit transport/processing thread affinity and define execution-boundary requirements.
- [x] Record evidence and prioritized remediation without changing docking behavior.

## PERF-20: Docking and startup remediation

- [x] Replace ancestor frame styles with native Qt drawing and preserve neutral pane boundaries.
- [x] Remove redundant reparent/layout work and unchanged tab/history writes.
- [x] Optimize live overlay path reads with mixed-layer equivalence coverage.
- [x] Defer hidden selector trees and batch initial plugin activation.
- [x] Verify Release suites, native dragging and 100%/200% group rendering.
- [x] Repeat isolated Release docking/startup benchmarks and retain source hashes.
- [x] Build the final Debug application without Debug verification runs.


## APP-33: Sequential default names

- [x] Use the lowest available positive number for unnamed sessions, terminals and Lineflow blocks/nodes.
- [x] Propose numbered workspace filenames and preserve explicit/saved names and UUID identities.
- [x] Remove the obsolete random-name implementation, prototype and tests.
- [x] Verify Release AppTests and LineflowEditorTests; build final Release and Debug applications.

## PERF-21: Default terminal worker execution

- [x] Keep GUI orchestration and settings ownership while constructing transport backends on I/O workers.
- [x] Instantiate prepared processors and nested Lineflow trees on independent processing workers.
- [x] Preserve bounded whole-packet queues, duplex ports, cancellation and provider retirement.
- [x] Verify all 61 Release suites, native Windows dragging and 100%/200% group captures.
- [x] Repeat isolated Release docking/startup measurements; preserve source hashes and record acceptance.
- [x] Build the final Debug application without Debug tests or benchmarks.

## APP-34: Complete targeted application builds

- [x] Diagnose the Debug startup access violation caused by stale transport plugin DLLs.
- [x] Make the application target depend on all three bundled terminal plugins and compiled help.
- [x] Verify the generated build graph, rebuild the Debug application target and confirm responsive startup.

## APP-35: Restore unavailable connection requests

- [x] Persist requested connection state through opening, failures and retry waits.
- [x] Verify Release recovery, explicit Stop, mixed snapshots and provider reload; AppTests and SessionTests pass.
- [x] Build the updated Debug application with bundled plugins.

## APP-36: Group-owned status surfaces

- [x] Remove the duplicate window status bar and its application-wide visibility setting.
- [x] Route diagnostics to the active terminal group or workspace page without discarding context.
- [x] Keep View / Status bar scoped to the selected group, including secondary windows.
- [x] Verify Release application/schema/form suites and native 100%/200% captures.
- [x] Build the final Debug application and bundled plugins.

## APP-37: Existing terminal type selection and subtle group frames

- [x] Select any registered terminal type in the existing terminal Connection page.
- [x] Preserve separate connection drafts and validate/apply only the selected form.
- [x] Save before replacing the transport, preserve identity/common widgets and leave the new type disconnected.
- [x] Handle save failures, concurrent changes and failed panel reconstruction.
- [x] Reduce native group frames to one pixel with a lower-contrast neutral palette blend.
- [x] Verify Release application/schema/form suites and native 100%/200% presentation.
- [x] Build the final Debug application and bundled plugins.

## FLOW-28: Unified terminal Lineflow, boundaries and observation branches

Priorities are ordered by dependency; reusable one-line compositions remain supported.

### 1. Unified terminal selection

- [x] Replace terminal Simplex/Duplex modes with Bypass/Lineflow and one 2x2 selection.
- [x] Retain one terminal-local diagram and filter the selector to supported topology.
- [x] Update routing, session/refactoring and lifecycle tests without legacy readers.

### 2. Fixed Lineflow endpoints and recording

- [x] Add configurable initial/final boundaries outside the processor palette.
- [x] Record byte packets with opt-in files, formats, directions, rotation and bounded I/O.
- [x] Record terminal text only after rows become immutable history; join soft wraps.
- [x] Offer optional active-screen flush at recording stop and handle errors without disconnecting transport.
- [x] Verify raw NUL/ESC data separately from rendered text, cancellation and file ownership.

### 3. Tap and composition editing

- [x] Add a 1x1 Tap that forwards original packets unchanged and processes owned copies in a bounded private branch.
- [x] Open the appropriate editor for every supported composition by double-click or a compact node button.
- [x] Preserve branch identity, per-instance configuration, refactoring, duplication and provider lifetimes.
- [x] Verify native 100%/200% editor presentation, affected Release suites and final Debug build.

## FLOW-29: Ordinary fixed boundary blocks

- [x] Use Device/Terminal names consistently in paired canvas and properties; Input/Output in unary diagrams.
- [x] Render boundaries with the ordinary node body and port markers, retaining only the lower Device pair and upper Terminal pair.
- [x] Preserve fixed positions, recording drafts and lane-aligned port directions.
- [x] Verify the Release editor suite, native 100%/200% captures and final Debug build.

## FLOW-30: Consistent boundary recording labels

- [x] Match Device/Terminal and Input/Output property groups to diagram boundary names.
- [x] Use sentence case and conventional acronym casing for recording choices while preserving stored values.
- [x] Verify four affected Release suites, native editor/property captures and the final Debug build.

## FLOW-31: Consistent native node presentation

- [x] Keep native node names in title case and settings/choices in sentence case, preserving acronyms.
- [x] Add explicit captions for string enums across all native codec, compression, framing and timestamp schemas.
- [x] Preserve processor IDs, configuration keys, stored enum values, defaults and validation constraints.
- [x] Exercise all 63 Release suites, correct the stale date/time help expectation and pass final affected suites.
- [x] Inspect native captures at 100%/200% and build final Release and Debug applications.

## SET-38: Editable file and directory pickers

- [x] Add descriptor-selected filePath and directoryPath editors with raw string input and standard Qt browse dialogs.
- [x] Support existing input files, new output paths and directories without writing during selection.
- [x] Apply pickers to Lineflow recording files and console working directories; retain shell suggestions with an executable browse button.
- [x] Verify cancellation, dialog ownership, raw substitutions, six affected Release suites and final open/save/directory checks.
- [x] Inspect native 100%/200% presentation and build Release and Debug applications.

## FLOW-32: Workspace-relative recording and Tap boundaries

- [x] Resolve enabled relative recording paths against the open workspace file directory through transient runtime overrides.
- [x] Preserve stored relative paths, directional substitutions and absolute-path behavior for packet and rendered-line recording.
- [x] Keep an empty Tap branch as a pass-through line; remove Input recording parameters and retain Output recording of processed copies.
- [x] Reject unresolved relative paths in standalone Core writers and invalid Tap Input recording explicitly.
- [x] Verify six affected Release suites, empty Tap execution, native 100%/200% captures and final Debug build.

## FLOW-11: Inline Python Code occurrences

- [x] Register 1x1 and paired 2x2 Python Code entries under Native / General.
- [x] Store checked source and typed parameters in each occurrence, using the diagram-owned runtime.
- [x] Reuse the Python editor without requiring file saves or reusable catalog publication.
- [x] Verify inline editing, persistence boundaries, binary processing and native rendering.
- [x] Build final Release and Debug applications.


## FLOW-33: Python plugin and embedded execution comparison

- [x] Move Python host/protocol, SDK, inspection, highlighting, environment commands and help into an optional PythonProcessor plugin.
- [x] Keep App's SourceEditorDialog language-neutral, with leased provider services and a non-Python reuse fixture.
- [x] Preserve workspace/inline Python APIs, diagram-owned helpers, cancellation, publication and unload safety.
- [x] Prototype cooperative embedded CPython with the same declarative node API and owned binary packets.
- [x] Compare native/pipes/embedded direct and threaded execution in three clean Release runs, recording cold initialization and limitations.
- [x] Verify real plugin enable/disable, partial factory retirement and native 100%/200% editor presentation.
- [x] Complete the final Release suite and Debug builds with and without the bundled Python plugin.


## FLOW-34: Python execution choice and compact source editor

- [x] Persist Separate process/Embedded execution per inline Python Code or saved Codeflow definition.
- [x] Lazily load optional embedded support with one interpreter owner and retained worker/helper lifetimes.
- [x] Preserve byte packets, paired ports, parameters, async cancellation and transport continuity in both modes.
- [x] Keep unsupported environments/Node children explicit and disable unenforced Embedded deadline controls.
- [x] Reorganize the common editor around code, a side inspector and a compact test pane with monochrome actions.
- [x] Keep private support DLLs out of the plugin catalog and include CPython attribution.
- [x] Complete Release lifecycle/full-suite checks, native 100%/200% captures and final Debug build.


## SET-39: One shared path editor everywhere

Implemented; final verification is recorded in docs/settings-forms.md.

- [x] Use the same reusable path widget everywhere a file, directory or executable path is edited: an editable text field plus a small icon-only selection button.
- [x] Preserve raw typing/pasting and choose the appropriate standard file/directory dialog for the context.
- [x] Replace custom path rows and large textual Browse buttons, including Source file and Python executable in the source editor.
- [x] Audit settings forms, dialogs and plugin-owned forms for consistent size, alignment and behavior.


- [x] Complete final Release suites, native 100%/200% acceptance and Debug build.

## FLOW-35: Compact left-aligned editor commands

- [x] Keep source editor commands at the left edge, followed by a bounded-width Name field.
- [x] Avoid presenting read-only inline names with an editable input frame.
- [x] Preserve source editing and execution behavior using standard Qt layouts.
- [x] Pass both affected Release suites and inspect native 100%/200% editable and inline headers.
- [x] Build the final Debug application.


## HELP-3: Codeflow reference and native widget examples

- [x] Add grouped single-click reference navigation and responsive article/example panes.
- [x] Add twelve Codeflow chapters, eleven complete examples and bundled illustrations.
- [x] Document all fifteen builtin widgets, exact options and plugin-owned editor boundaries.
- [x] Build isolated native previews from validated schema metadata without running scripts.
- [x] Add native maximize/full-screen controls and responsive illustrations.
- [x] Complete Release examples, lifecycle/context tests, native 100%/200% visual checks and Debug build.


## HELP-4: Syntax-highlighted help code

- [x] Preserve fenced source text and Python/YAML language metadata in compiled help.
- [x] Share lexical highlighting and a scalable monospace font between article and example pane.
- [x] Preserve blank lines, indentation, clipboard copying and history across presentation changes.
- [x] Complete Release formatting/context checks, native 100%/200% review and final Debug build.


## TERM-46: Cursor, line selection and group screen indicators

- [x] Add scoped cursor shape settings with lightweight rendering updates.
- [x] Add logical line selection after word selection. See TERM-49 for the current gesture.
- [x] Add coalesced active-terminal cursor/grid/history/alternate-screen indicators per group.
- [x] Preserve selected icon colors and remove obsolete selection tinting.
- [x] Complete Release regression/visual checks and final Debug build.


## FLOW-36: Hierarchical terminal processing properties

Implemented and verified; see docs/terminal-processing.md.

- [x] Present nested Lineflow occurrences and their property groups as a collapsible tree.
- [x] Interpret slash-separated group and field-title presentation for declared Python/native schemas without changing stored keys or occurrence paths.
- [x] Expose inline source parameter metadata through generic provider tools without implicit source execution.
- [x] Retain drafts, inherited values, unknown overrides and reset controls across collapse/expand.
- [x] Document terminal behavior and Python/native authoring metadata in topical and compiled help sources.
- [x] Complete affected Release suites, native 100%/200% visual checks and final Debug build.


## FLOW-37: Flat collapsible property sections

- [x] Keep the flat two-column property presentation with shaded full-width section headers.
- [x] Preserve nested slash paths, section folds, drafts and parameter bindings without visual indentation.
- [x] Resolve native editor dimensions before installing view cells, including first opening in a visible host.
- [x] Complete affected Release checks, native 100%/200% review and final Debug build.

## FLOW-38: Responsive property folding with native accessibility

- [x] Reproduce the Release property-opening/folding hang on isolated real-workspace copies and capture external watchdog stacks.
- [x] Project logical section ancestry into real flat table rows while retaining headers, nested folds, conditional fields, drafts and synchronous editor release.
- [x] Keep standard Qt accessibility enabled and complete repeated Release property/folding checks, including forced accessibility at 200% scale.
- [x] Pass Release AppTests, LineflowEditorTests, TerminalProcessingTests, InlinePythonCodeTests, CodeflowAppTests and CodeflowEditorTests.
- [x] Inspect native copied-workspace presentation at 200% with COM3 connected.
- [x] Complete the final Debug build.

Evidence and scope are recorded in [terminal processing](terminal-processing.md#flow-38-property-opening-hang)
and [property-opening records](benchmarks/property-opening/README.md).

## FLOW-39: Property column header accent

- [x] Highlight Parameter and Value with a soft blue background, blue border and dark text.
- [x] Inspect native Release captures at 100% and 200% scale and build Release and Debug.

## FLOW-40: Classic blue property header

- [x] Use the system highlight blue and highlighted text for property column headers.
- [x] Review the native Release capture and complete Release/Debug builds.

## FLOW-41: Compact property column headers

- [x] Reduce vertical header padding and add contrasting column and bottom separators.
- [x] Build Release and review the native visual capture.
- [x] Update Debug executable after the running application releases its file (LNK1168).

## PERF-42: Asynchronous ordinary persistence

- [x] Add a bounded ordered save worker with owner-thread completions and explicit draining.
- [x] Queue revision-aware settings, session and unchanged-processor workspace snapshots.
- [x] Route terminal creation, Save/Apply commands and favorites through the shared queue.
- [x] Keep main-window close responsive while saving and retain the window on write failure.
- [x] Complete nine Release durability/lifecycle suites and repeated isolated timing probes.
- [ ] Finish Debug linking after the running executable is released (LNK1168).

Scope and synchronous durability boundaries are documented in [application performance](application-performance.md#perf-42-queued-single-document-persistence).

## Audit follow-up

Use the [AUDIT-1 register](audit/recommendations.md) for evidence, effort, risks
and full acceptance criteria. P1 is the highest open priority. Phase numbers
below describe delivery order. Each numbered item is a separate feature or
documentation change. Record results in the relevant topical document before
checking it off. Keep the outstanding PERF-42 Debug link check visible separately.

### Phase 1. Restore reproducible checks

- [x] **FLOW-44 Inplace editor capture lifecycle** (P1 · V-01)
  Fix the Inplace capture lifecycle. Verify a fresh
  visible editor in 20 consecutive close/reopen captures on each of native and
  offscreen Qt. Reproduce independently before changing production behavior.
- [x] **TERM-47 Periodic sender Stop behavior** (P2 · V-02)
  Confirm periodic Stop visibility and align the
  assertion and capture. Verify cancellation without replay in both test paths.
- [x] **BUILD-3 Standalone ProcessingProfile linkage** (P2 · V-03)
  Resolve standalone ProcessingProfile Qt Help
  linkage and reproduce all 205 records with the documented build commands.
- [x] **DOCS-1 Connection retry and processing mode guidance** (P2 · A-05)
  Align project guidance with APP-35 retry intent
  and Bypass/Lineflow 2x2 selection. Link restart and selector tests and mark
  superseded descriptions as historical.

### Phase 2. Address high-priority risks

Start independent tracks once their fixtures are reproducible. Measure scheduling
and loaded close on the original histories before integrating storage changes.
Use the same host, build flags, traffic and view counts for comparisons.

#### Terminal memory and shutdown

- [x] **PERF-43 Compact terminal scrollback** (P1 · P-01)
  Prototype compact immutable scrollback. Reduce
  median private commit from 5,042 to at most 3,500 MiB for 32 views at 7,768
  rows each. Verify text, style, wide cells, selection and recording parity.
- [x] **PERF-44 Worker shutdown and save queue diagnostics** (P2 · A-02)
  Instrument worker joins and PERF-42 save drains.
  Detect a two-second synthetic stall without logging payloads. Retain plugin
  leases until completion and exclude callbacks after teardown.
- [x] **PERF-45 Responsive workspace shutdown** (P1 · P-03)
  Use PERF-44 to separate capture, save, join and
  destruction costs. Optimize the measured bottleneck and repeat after PERF-43.
  Across five loaded closes target median below 1 s and heartbeat p95 below
  50 ms. Retain owners on save failure and drain workers before unload.

#### GUI scheduling and byte handling

- [x] **PERF-46 Fair GUI scheduling across terminals** (P1 · P-02)
  Budget queued work fairly across 32 views
  receiving 4 KiB each. Target heartbeat p95 below 16.7 ms at 90% or more of
  baseline throughput. Keep a direct-call control and verify order, packet counts
  and parser replies.
- [x] **PERF-47 Terminal layout cache efficiency** (P2 · P-04)
  After PERF-46, profile layout rebuilds and cache
  hits. Accept a cache or indexing change only with at least 20% lower warm CPU
  cost, at most 5% miss regression and rendering parity at four scales.
- [x] **PERF-48 Packet copy reduction** (P2 · A-03)
  Measure copies by boundary on 64 KiB packets.
  Remove only proven redundant copies. Verify borrowed data, NUL, cancellation
  and unload behavior against the PERF-46 control.

#### Session catalog

- [x] **PERF-49 Session selection and name generation** (P1 · P-05)
  Reduce warm median time for both selection and
  name generation below 75 ms at 100 sessions. Revalidate path and UUID on open.
  Cover duplicate names, external renames, missing, unreadable and corrupt files.

#### Action scope and feedback

Use FLOW-44 and TERM-47 for capture acceptance. Prepare the user tasks here and
run the independent evaluations in phase 4.

- [x] **UI-46 Selected and bulk terminal actions** (P1 · UX-02)
  Align menu order and distinguish bulk actions
  from selected targets. Preserve shortcuts. Require zero wrong-target actions
  across mixed connection states in main and detached windows.
- [x] **FLOW-45 Live graph selection and draft properties** (P1 · UX-03)
  Identify live graph selection, the 2x2 requirement
  and staged properties before activation. Test Rx-only setup, Bypass draft
  retention and failed publication without losing settings.
- [x] **UI-47 Connection retries and processing faults** (P1 · UX-05)
  Distinguish transport retry from processing
  faults without hover. Reach node and lane details in one action without
  exposing payloads or implicitly bypassing processing.
  - [x] **UI-47.1 Explicit stop and recovery** — Distinguish an editor stop
    from a fault on both lanes and clear the status after restart.
- [x] **FLOW-46 Accessible editor feedback** (P2 · UX-04)
  Distinguish success, invalid drafts and storage
  failures without relying on color. Verify accessible feedback in both palettes.

#### Lineflow authoring

- [x] **FLOW-47 Bounded processor state and overflow handling** (P1 · LF-03)
  Define bounded pending state and explicit
  overflow handling. Test missing delimiters at the limit and one byte beyond,
  split frames, empty payloads and cancellation without silent loss.
- [x] **FLOW-48 Public Python runner and C++ plugin example** (P2 · LF-04)
  With BUILD-3 and FLOW-47 in place, publish a
  Python packet runner and minimal C++ plugin with setup and unload instructions.
  Run all ten vectors per language from a clean external checkout using public APIs.
- [x] **HELP-5 Python execution modes and recovery** (P2 · LF-06)
  Document trust, isolation and termination in
  Execution help. Verify one failure and recovery example per execution mode.

### Phase 3. Refine workflows and simplify implementation

- [x] **PERF-50 Lineflow dispatch throughput** (P2 · LF-01)
  Use FLOW-48 to profile one and two nodes.
  Consider opt-in batching only for compatible workloads with at least 20%
  throughput gain, preserved packet boundaries, output order and cancellation.
- [x] **FLOW-49 Synchronous C++ processor adapter** (P2 · LF-02)
  Build on the C++ example in FLOW-48 with a
  synchronous adapter or template. Verify exactly one completion for pass, drop
  and multiple outputs, no consumption on rejection and safe unload.
- [x] **FLOW-50 Processor schema and runtime validation** (P2 · LF-05)
  Cross-check schema, defaults and runtime
  validation in the public examples. Match host type and boundary errors and
  round-trip unknown fields.
- [x] **UI-48 Close view and session restoration** (P2 · UX-01)
  After UI-46, clarify Close view and explain
  restoration. Test object retention and clearing of connection intent.
- [x] **UI-49 Session identity, favorites and reset scope** (P2 · UX-06)
  After PERF-49, add directory hints, a Favorites
  heading and reset scope. Preserve UUID selection, empty favorites, unavailable
  IDs and inherited values outside the active layer.
- [x] **UI-50 Shortcut ordering and keyboard navigation** (P2 · UX-07)
  Label and naturally order all ten shortcut slots.
  Verify Close hit areas and keyboard focus on all four overflow fixtures.
- [x] **ICONS-3 Icon meaning and disabled visibility** (P2 · IC-01, IC-02, IC-03)
  Apply the [icon checks](audit/icons.md#findings-and-acceptance)
  after UI-46, FLOW-45, UI-47 and FLOW-46. Explain topology, disambiguate reused symbols
  and test disabled visibility at four scales in both palettes. Preserve approved
  shapes pending review.
- [x] **APP-38 Terminal creation and rollback** (P2 · A-01)
  After lifecycle checks in PERF-45, inject failures
  at terminal creation boundaries before extracting preparation and binding.
  Require no partial view publication or duplicate signals in 100 reopen cycles.
- [x] **PLUGINS-4 Transport registration failure recovery** (P3 · A-04)
  Inject registration failures across three
  transports. Share rollback logic only where cleanup contracts match.
- [x] **UI-51 First-launch workspace guidance** (P3 · UX-08)
  Explain the workspace prerequisite on first
  launch and check guidance before and after opening a workspace.
- [x] **ICONS-4 Versioned icon references** (P3 · IC-04)
  After visual changes, version reference captures
  against current action registrations and label historical images.

### Phase 4. Verify the integrated candidate

- [x] **PERF-51 Regression testing and sustained load**
  [Repeat the verification baseline](audit/integrated-performance.md)
  and all added suites, five visible runs and a 15-minute synthetic soak. Collect
  allocation and GPU profiles. Publish raw run references, outliers, regressions
  and confidence against each performance target. Keep hardware and external
  network tests opt-in.
- [ ] **UI-52 Usability and first-module evaluation**
  - [x] Repeat the [four-scale visual matrix and Python/C++ first-module comparison](audit/interface-evaluation.md).
  - [ ] Observe five unfamiliar participants using the [participant protocol](audit/interface-evaluation.md#participant-protocol).
    Require at least four correct predictions of Close view behavior and at least
    four unaided Rx-only setups. Record scope errors, icon interpretation and
    fault recovery separately. Keep these checks open until observed.

## TERM-48. Local console resize

- [x] Preserve the [Windows console transcript](local-console.md#term-48-local-console-resize)
  while reflowing text and sending grid changes to ConPTY throughout the
  drag, without a timer or a wait for frame release.

## SET-40. Runtime configuration service

- [x] Define [runtime requirements and acceptance](configuration-service.md#requirements-and-acceptance).
- [x] Share lazy configuration groups and invalidate them on committed paths.
- [x] Provide registered reads, inspection, notifications and snapshots.
- [x] Integrate live application, workspace, session and terminal contexts.
- [x] Verify [lifecycle, isolation and Release read costs](configuration-service.md#release-verification).

## SET-41. Settings GUI performance

- [x] Define the [specification and acceptance criteria](settings-gui-performance.md).
- [x] 0. Extend the native probe and capture comparable first-use and repeat timings.
- [x] 1. Defer font samples and reuse classification and measurements.
- [x] 2. Reuse serial port icons and limit hidden inventory work.
- [x] 3. Separate page registration from construction and reuse compiled schemas.
- [x] 4. Index search metadata and update only changed rows in stable order.
- [x] 5. Create page forms and previews on demand while retaining visited drafts.
- [x] 6. Implement [lazy oneOf fields and independent connection variants](settings-gui-performance.md#6-variants).
- [x] 7. Eliminate redundant draft, validation, preview and Apply work.
- [x] 8. Complete [acceptance](settings-gui-performance.md#8-acceptance-and-reporting).
  The [registered settings run](settings-performance.md#set-41-target-check) met all
  25 median targets in both configurations. First-pass Application navigation
  was 6.55 ms against the 8 ms target.

## TERM-49. Terminal selection and paste

- [x] Select a [word on double-click and a logical line on triple-click](terminal-display.md#word-and-line-selection).
- [x] [Paste directly in Interactive mode](command-input.md#interaction-and-settings) and preserve the buffered draft.

## Settings registration and window layouts

Follow the [settings layout specification](settings-layout.md). Deliver tasks in
the order below. Each phase builds on the previous phase's verified result.
Use the [interaction notes](settings-layout.md#interaction-and-acceptance)
as acceptance criteria for the corresponding tasks.
APP-40 activated the registered pages in all four windows. Preserve saved
paths, owner boundaries and SET-41 lazy construction. Each task includes its affected tests and documentation.

Priorities express criticality. P0 covers prerequisites and release blockers,
P1 covers core behavior, P2 covers usability improvements and P3 covers
documentation. Task order accounts for dependencies.

### Phase 1. Describe and resolve settings

- [x] **SET-42 Capture the current settings inventory and behavior** (P0)
  Map the [48 existing schema fields](settings-baseline.md) to their owners, paths, defaults, validators
  and [destinations](settings-layout.md#field-placement). Record
  deliberate scope changes. Capture baseline open, navigation and search costs
  with fixed synthetic targets. Verify round trips with unknown keys.
- [x] **SET-43 Parse layout and page descriptors** (P0)
  Parse versioned layouts, windows, category metadata, page declarations and
  extensions, scope restrictions and placement hints. Test the five specification
  examples, invalid ID/target combinations, schema limits and existing standalone
  forms used outside settings windows.
- [x] **SET-44 Resolve registrations and insertion points** (P0)
  Collect owner-qualified declarations before resolving references. Compose new
  categories, pages, groups and rows by stable ID. Check duplicate IDs, missing
  targets, restricted bindings and overlapping paths. Suspend unresolved
  contributions and restore them when the target returns.
- [x] **SET-45 Build the ordered tree for each target** (P0)
  Apply window overrides, scope narrowing and terminal-type filters. Resolve
  numeric order and relative constraints deterministically, including ties,
  absent anchors and cycles. Remove empty branches and resolve the initial page.
  Verify identical trees for reversed registration order and translated labels.

**Phase result.** A widget-free test builds all four two-level trees from
descriptors and confirms that unavailable fields cannot enter the search index.

### Phase 2. Open registration to plugins

- [x] **PLUGINS-5 Expose settings registration through PluginHost** (P0)
  Add layout and schema registration with host-assigned ownership, copied
  descriptors, per-target bindings and rollback on startup failure. Allow
  plugins without a terminal backend. Rebuild the SDK, host and bundled plugins
  together. Reject plugin attempts to redefine windows or write outside grants.
- [x] **PLUGINS-6 Register editors, previews and custom page bodies** (P0)
  Reuse the editor registry. Add preview and page factories with explicit
  insertion points for third-party groups and rows. Keep validation, draft
  state and Apply under host control. Test failed creation and teardown.
- [x] **ICONS-5 Resolve category and page icons by key** (P1)
  Support bundled glyphs and owner-qualified plugin icons. Add the approved
  star through the pinned icon resource process. Verify missing-key fallbacks,
  diagnostics, ownership and palette-aware 20 logical pixel tree icons.
- [x] **PLUGINS-7 Exercise registration across module boundaries** (P1)
  Build a test plugin from the [monitoring example](settings-layout.md#plugin-contributions-to-existing-categories-and-pages).
  Add a page to Connections, a group to Serial Port and a field to Communication.
  Also exercise a plugin-owned category. Load providers in both orders, disable
  each independently and restore it. Verify identical placement and isolated data.

**Phase result.** An SDK plugin extends existing categories, pages and groups
without modifying their descriptors or registering a terminal type.

### Phase 3. Compose and edit settings in the dialog

- [x] **UI-53 Build navigation and search from the resolved tree** (P0)
  Bind SettingsDialog to stable category and page IDs, explicit icons and the
  selected target. Keep selection across refreshes and fall back when a page
  disappears. Search eligible metadata before constructing forms. Test duplicate
  translated titles, no results and keyboard navigation.
- [x] **SET-46 Compose independent drafts on a shared page** (P0)
  Render contributions in page order with their own schemas, variants and
  storage bindings. Keep custom pages extensible. Validate dirty drafts before
  writes, reveal errors hidden by search and preserve conflicts and retry state.
  Verify that a plugin row never enters a terminal transport configuration.
- [x] **SET-47 Show inheritance and reset the current page** (P1)
  Show muted inherited sources and blue local sources with a reset arrow to
  the right of each editor, including equal-valued overrides. Restore factory
  or inherited values in the draft. Include eligible plugin rows hidden by
  search. Skip inactive, read-only and non-resettable
  controls. Test Apply, OK and Cancel with two dirty pages and changing parents.
- [x] **PLUGINS-8 Refresh open dialogs safely on plugin changes** (P0)
  Preserve unaffected selection and edits. Resolve affected dirty drafts or
  defer unload. Release dependent editors, icons, previews and callbacks before
  unloading code. Test removal of both the extension and the target provider
  with an open dialog, queued updates and repeated reloads.

**Phase result.** A native dialog can edit a mixed-owner page, reset just that
page and survive provider changes without losing unrelated drafts or settings.

### Phase 4. Move built-in settings into the four windows

- [x] **APP-39 Declare the application layout and general pages** (P1)
  Supply the five categories, window titles, initial pages and order overrides.
  Register Keyboard Shortcuts, Plugins, Logging, Toolbars and Status Bars.
  Keep plugin enablement and dependencies with the existing manager. Test
  disabling a provider whose settings are open.
- [x] **SET-48 Split the shared terminal preferences** (P1)
  Register Font & Colors, Screen, Input, Sending and Favorite Commands across
  all four scopes. Preserve live preview, shortcut and command behavior and
  all 15 shared field bindings. Verify edits and inherited resets per scope.
- [x] **TERM-50 Select the active connection type in General** (P1)
  Bind name and type to the selected terminal. Replace the eligible connection
  page and search results immediately on a draft type change. Keep per-type
  drafts, apply only the chosen type and restore the original on Cancel.
  Test connection intent and ensure editing alone never touches a device.
- [x] **TERM-51 Register Serial Port and workspace speed suggestions** (P1)
  Place Device, Communication and Control signals under Serial Port. Add
  workspace-only Custom baud rates with removable tags, an inline Add speed
  input and a right-aligned Add button. Test duplicates, limits and terminal-only
  port validation. Workspace defaults must work without a selected port.
  Keep arbitrary valid speeds editable.
- [x] **TERM-52 Register Socket and Local Console** (P1)
  Apply the per-field scope matrix to endpoints, local binding, TCP options,
  launch and environment. Preserve hidden saved values. Keep Run as administrator
  specific to each console. Verify type isolation using disconnected fixtures.
- [x] **FLOW-51 Integrate terminal Lineflow settings** (P1)
  Connect the terminal-only page to the existing Bypass, 2×2 Lineflow and
  Inplace controls. Preserve local definitions and inactive selections.
  Verify cancellation, validation failures and preview isolation.
- [x] **FLOW-52 Integrate workspace processors and favorites** (P1)
  Bind Processors and Favorites to their existing workspace owners. Preserve
  catalog transactions, shared favorites, explicit empty lists and unavailable
  IDs. Check that page reset cannot delete a processor definition.
- [x] **APP-40 Switch all settings entry points to registered layouts** (P0)
  Use the four existing menu actions and show the scope in each window title.
  Omit the Settings for selector. Revalidate the target on open and Apply.
  Close before target release. Confirm all 48
  original fields are accounted for. After checking callers, remove superseded
  page assembly, title matching, icon suffix rules and redundant schema copies
  and tests. Retain active validation and non-dialog consumers.
- [x] **APP-41 Retain Windows elevation for the current application run** (P1)
  Apply the [Windows privilege model](local-console.md#windows-console-privileges).
  Cover session continuity, plugin and script privileges and original user
  identity. Request UAC on the first elevated launch. Preserve standard
  operation on refusal. Verify no repeat prompt after approval during the
  same run and no saved consent across restarts.
- [x] **TERM-53 Launch each local console with its own privilege level** (P1)
  After APP-41, exercise all four launch combinations, including approval
  by another administrator. Preserve existing running shells. Refuse a launch
  if the requested identity or privilege cannot be established. Report the
  actual running shell privilege separately from the saved checkbox.
- [x] **UI-55 Indicate application and console privileges independently** (P2)
  Show application privilege and a shield beside the tab name only for a
  verified elevated shell. Use the tooltip **Running as administrator**.
  Test mixed tabs, checkbox edits, launch failure, exit and restart.

- [x] **TERM-53.1 Interactive Windows acceptance for APP-41, TERM-53 and UI-55**
  Verify approval, repeat launch, mixed privileges, session recovery and
  shield transitions on a Windows desktop with explicit opt-in.
- [ ] Verify real UAC refusal and approval under a different administrator account.
  These remain separate from the successful desktop run.
- [x] **UI-56 Shorten local console tab details** (P1)
  Keep the configured path in the tooltip and show only the executable filename.

**Phase result.** With the built-in providers alone, verify the
[window matrix](settings-layout.md#window-layouts) of 13 Application,
10 Workspace, 8 Session and 8 Terminal pages for each supported terminal type.
Only the current type appears in Terminal. Verify mixed console privileges
independently of the settings window.

### Phase 5. Verify the integrated settings workflow

- [x] **PLUGINS-9 Verify persistence and lifecycle end to end** (P0)
  Run the monitoring plugin against the real four windows. Cover reload,
  suspended targets, conflicting writes, save failure and retry, target
  replacement and restart. Compare owner documents for unintended writes,
  lost overrides and unknown keys. Check for retained widgets and plugin leases.
- [x] **UI-54 Verify settings layout and accessibility** (P1)
  Compare native captures in both palettes at 100%, 125%, 150% and 200%.
  Check labels, source indicators, icons, keyboard focus, previews, tag editing,
  resizing, Unicode, reset placement and mixed-privilege tab indicators.
  Use simulated privilege states for default tests. Record real Windows UAC
  acceptance separately when explicitly authorized.
- [x] **PERF-52 Measure registered settings and run regression suites** (P1)
  Repeat SET-42 workloads with and without extensions. Map split pages to
  equivalent actions and report new operations separately. Compare against
  [SET-41 targets](settings-gui-performance.md#8-acceptance-and-reporting),
  including the open first-pass Application navigation result. Run affected
  Debug and Release suites and full configured Release CTest. Record skips,
  timing misses and limitations separately.
- [x] **HELP-6 Publish settings and SDK examples** (P3)
  Update user help, plugin authoring instructions and implementation status.
  Verify every published YAML example and the SDK example from a clean build.
  Document extension IDs, icon keys, scope rules, reset behavior and diagnostics.

**Phase result.** Publish reproducible functional, visual and performance
evidence. Keep unmet checks open. Hardware and external network tests remain
opt-in.

## Lineflow C++ node SDK

Follow the [shared authoring contract](cpp-node-sdk.md). Each C++ class owns a
static fluent `describe(NodeType<Self>&)` builder. Plugins list types through
`registry.add<T>()`. Python remains the reference for validation, packet
handling and lifecycle. Deliver the [unified output call](cpp-node-sdk.md#unified-output-call)
in both languages together. Build the internal pieces in the listed order
and expose the complete public output contract at SDK-9. Each task includes
tests and an update to its topical documentation. P0 marks prerequisites and
safety gates, P1 core behavior, P2 tooling and P3 publication.

Run these 33 tasks in order. Keep the existing low-level Processor contract
available during the transition. Use synthetic packets and controlled peers.
Preserve existing catalog IDs, configuration keys, algorithms and packet
behavior as each node moves to the SDK. No saved graph conversion is required.

- [x] **SDK-1 Capture Python behavior in shared fixtures** (P0)
  Start with [Python SDK tests](../tools/tests/Python/SdkTests.py) and the
  [native catalog tests](../tools/tests/Processing/ProcessorCatalogTests.cpp).
  Store common inputs and expected results once. Use fixed packet bytes, port
  indices, completion order and error categories so language-specific error
  text cannot mask a behavior difference. Capture the pre-change baseline
  for PERF-53 and snapshot the Core and Python catalog entries for NODE-1
  before modifying either runtime.
  Record normalized descriptions, validation errors and exact packet sequences
  from the current Python SDK. Cover 1×1, reversed declarations in 2×2,
  missing handlers, duplicate flows, empty packets, NUL and mixed results.
  Record current staged Python output separately from target immediate
  calls. Add paired fixtures for status checks and awaited admission.
- [x] **SDK-2 Build static node descriptions and typed port bindings** (P0)
  Export the [C++20 builder](cpp-node-sdk.md#declaration-and-binding) through
  Termaster::PluginApi. Collect class metadata, `input`, `output` and
  `returns` bindings. Test private and inherited methods, lambdas, forward
  references, labels and flows. Reject wrong signatures at compile time and
  duplicate IDs, invalid shapes or unresolved outputs before publication.
- [x] **SDK-3 Infer settings from bound members** (P1)
  Implement [property chains](cpp-node-sdk.md#properties-and-children) for
  ordinary fields and read-only Property bindings. Compare defaults, member
  ranges, Draft 7 forms, conditions, groups, paths and widget options against
  SDK-1. Check invalid configurations before construction, editor rendering,
  isolated settings per occurrence and preservation of unknown owner fields.
- [x] **SDK-4 Adapt ordinary handlers to Processor** (P0)
  Bind the frozen description to each live instance before activation. Map
  validated return batches and immediate `output(data)` calls to bounded
  queues. Implement SendResult with Accepted, WouldBlock and Closed. Test
  mixed results, exceptions after admission, FIFO, cross-port routing and
  flipped occurrences. Ordinary handlers require no coroutine frame.
- [x] **SDK-5 Package native nodes as a hosted plugin** (P1)
  Export the public header via [PluginApi.cmake](../cmake/PluginApi.cmake).
  Add termaster_add_nodes to the [plugin helper](../cmake/TermasterPlugin.cmake)
  and link the SDK adapter. Call registerNodes once on
  startup. Build Prefix externally without declaration macros or node source
  generation. Verify class-owned metadata, registration order, atomic rejection
  of duplicate IDs and unload after retirement.
  A standalone Prefix plugin runs in Lineflow with the same
  effective settings and byte output as its Python counterpart. Count zero node
  constructions during registration, catalog browsing and form generation,
  then exactly two for two active occurrences.
- [x] **SDK-6 Bind activation and lifecycle to the processing worker** (P0)
  Keep instance ownership on the [processing worker](terminal-worker-execution.md).
  Exercise activation, cancellation and retirement through ThreadedProcessor
  before adding independent producers. Record the generation and callback
  order in tests so a delayed callback from a retired node fails the check.
  Gate input until start succeeds. Use a controllable startup completion to
  verify readiness, failed activation and cancellation. Check that settings,
  handlers and output members are bound before the first lifecycle callback.
- [x] **SDK-7 Schedule coroutine handlers per input** (P0)
  Add Task, async start/stop, packet-local context, sleep, Event and bounded
  waits. Repeat SDK-6 with suspended hooks. Test FIFO,
  concurrent Rx and Tx, timeout, preserved context and exception propagation
  across suspension with a controllable clock.
- [x] **SDK-8 Own background tasks, timers and shutdown** (P0)
  Bound tracked work, clear inherited packet context and route independent
  traffic. Race stop, reconnect and plugin unload against timers and suspended
  handlers. Test repeated cancellation, late wakeups and pinned leases.
- [x] **SDK-8.1 Publish from producer threads in C++ and Python** (P0)
  Make each [bound output](cpp-node-sdk.md#output-from-a-producer-thread)
  callable from a worker without a separate registration or mode flag.
  Use the same nonblocking SendResult as synchronous handlers. Verify
  independent traffic and worker ownership in native, Separate process and
  Embedded nodes. Discarding a blocked result must never schedule a retry.
  Exercise real producer threads without active input, external callbacks,
  concurrent producers, flipped ports, buffer mutation, queue saturation and
  wakeup races. Check owner-thread delivery, failure reporting, stop during
  a blocked read, joining and reload without stale output. Use bounded
  low-level publication until FLOW-54 connects downstream capacity feedback.
  A producer thread calls `this->output(data)` or
  `self.output(data)` while handlers run on the processing worker. The opposite
  lane progresses and retirement leaves no runnable stale work.
- [x] **FLOW-53 Define bounded output admission** (P0)
  First test a single bounded output queue in Core.
  Specify and implement capacity accounting, cancellation, failure and wakeups
  for invocation and independent traffic. Bound retained blocked results and
  registered waiters by count and bytes. Separate local queue admission from
  downstream capacity feedback and device delivery.
  Version changed hosted interfaces, rebuild plugins and reject mismatched
  binaries. Check ordinary callback behavior and zero-length floods.
- [x] **FLOW-54 Carry admission through the full graph** (P0)
  Connect registry wrappers, nested and flipped Lineflow, threaded execution
  and the App ProcessingRouter. Resume blocked producer queues without polling or
  duplicating packets. Saturate one lane while the other drains. Exercise
  reentrancy, fair resumption, root completion, replacement and teardown.
- [x] **SDK-9 Unify callable and awaitable outputs in C++ and Python** (P1)
  Connect the [Python SDK](../src/PythonProcessor/Runtime/termaster/Sdk.py),
  [separate process host](../src/PythonProcessor/Runtime/CodeflowHost.py)
  and [embedded adapter](../src/PythonProcessor/src/Embedded/EmbeddedRuntime.cpp).
  Expose `output(data)` and `self.output(data)` in native, Separate process
  and Embedded runtimes. Make the same result awaitable with `co_await` or
  `await`. Verify immediate success without suspension or duplicate insertion,
  capacity races, repeated awaits, closure, stale replies and cancellation
  before and after admission. Run Channel with a worker and coroutine sharing
  one output. Update the host, Python protocol, runner, SDK tests, help and examples
  together. Replace staged explicit calls with returned packets where needed.
- [x] **SDK-10 Verify duplex request and acknowledgement** (P0)
  Run the [ACK scenario](cpp-node-sdk.md#paired-request-and-ack) across all
  three runtimes with synthetic frames. Inject early, missing, late, duplicate
  and unrelated replies. Verify output before completion, cancellation under
  pressure, continued ordinary Rx and absence of implicit retries.
  An admitted request reaches the synthetic peer while its
  handler is waiting. The peer can answer on the same node without deadlock.
  In a one-slot queue, an immediately accepted call inserts exactly once.
  Discarding a blocked result inserts nothing. Awaiting a blocked result
  inserts once when capacity returns, or zero times if cancelled first.
- [x] **SDK-11 Resolve declared children and await their results** (P1)
  Use a bounded delimiter framer followed by a declared native hex encoder.
  Run identical split and joined input sequences in C++ and published Separate
  process Python nodes. Verify explicit rejection of declared children in
  Embedded and inline Python while those modes lack child support.
  Resolve `node.child(...)` bindings and both result forms. Compare with
  published Separate process Python nodes. Verify configuration, cycles,
  scope, leases, depth, deadlines, port mapping, independent traffic policy
  and cancellation of pending calls.
  Show [all child properties grouped by instance name](cpp-node-sdk.md#child-properties-on-the-panel)
  in the Properties panel for C++, Python and visual Lineflow compositions.
  Verify two instances of the same type in a nested composition. Check that
  each section has all its fields and editing or resetting one instance
  leaves the other unchanged.
- [x] **SDK-12 Match explicit framing and packet test tools** (P2)
  Provide BoundedFrameBuffer and PacketRunner. Extend both runners for
  deterministic duplex injection, synthetic capacity changes and clock control.
  Compare split delimiters, coalesced frames, overflow reset and empty results.
  The same child and framing fixtures run from a clean SDK
  consumer and the Python test harness without hardware.
- [x] **NODE-1 Prepare built-in registration and comparison fixtures** (P0)
  Use the SDK-1 snapshots of the [Core catalog](../src/Core/src/Processing/NativeProcessors.cpp)
  and [Python plugin entries](../src/PythonProcessor/src/Codeflow.cpp).
  Use the same builder in Core and plugins. Replace each registration under
  its original ID and owner. Keep mixed graphs working and roll back partial
  registration. Compare each replacement against SDK-1 before proceeding.
- [x] **NODE-2 Port Bypass, Duplex Bypass, Stub and Gate** (P1)
  Convert `native.bypass`, `native.duplex-bypass`, `native.stub` and
  `native.gate`. Verify pass-through, discard, explicit empty packets, Gate
  settings and independent traffic on both lanes.
- [x] **NODE-3 Port Timestamp** (P1)
  Convert `native.timestamp`. Preserve format validation, preview metadata
  and field grouping. Compare exact formatted packets with a fixed clock.
- [x] **NODE-4 Port HEX and establish the paired codec pattern** (P0)
  Convert `native.hex-encoder`, `native.hex-decoder` and `native.hex-codec`.
  Reuse [shared and directional settings](processing-core.md#paired-native-families).
  Test case, separators, split hex pairs and invalid input. Check inverse Rx,
  direct Tx, flipping and independent state for every duplex codec below.
- [x] **NODE-5 Port Base64** (P1)
  Convert `native.base64-encoder`, `native.base64-decoder` and
  `native.base64-codec`. Verify alphabet, padding, wrapping, whitespace,
  malformed input and the Format and Settings sections in Properties.
- [x] **NODE-6 Port Pacer** (P1)
  Convert `native.pacer`. Observe individual output times with a controlled
  clock. Verify packet boundaries, cancellation during a delay, backpressure
  and no duplicate output on resumption.
- [x] **NODE-7 Port the three framers** (P1)
  Convert `native.framer`, `native.timed-framer` and `native.pattern-framer`.
  Cover split delimiters, partial matches, multiple frames per packet, size
  limits and timer output without an active input. Stop with a partial frame
  and verify no stale output after restart.
- [x] **NODE-8 Port Length framing** (P1)
  Convert `native.length-wrap`, `native.length-unwrap` and `native.length-codec`.
  Check fixed and variable lengths, split headers, incomplete payloads and
  rejection of oversized frames before allocation.
- [x] **NODE-9 Port Checksum** (P1)
  Convert `native.checksum-wrap`, `native.checksum-unwrap` and
  `native.checksum-codec`. Replay known vectors, corrupted packets and
  configuration-dependent property forms.
- [x] **NODE-10 Port byte stuffing** (P1)
  Convert `native.stuffing-wrap`, `native.stuffing-unwrap` and
  `native.stuffing-codec`. Compare encoded bytes and decoded packets for
  reserved bytes, empty data, malformed input and configured size limits.
- [x] **NODE-11 Port compression** (P1)
  Convert `native.compress`, `native.uncompress` and `native.compression-codec`.
  Retain the compression implementation. Check all supported wrappers,
  corrupt streams, bounded expansion and cancellation.
- [x] **NODE-12 Port Tap and its private branch** (P0)
  Convert `native.tap` while preserving the [composition template](lineflow-boundaries.md#tap).
  Verify unmodified forwarding, discarded branch output, private branch
  editing, per-instance properties, error propagation and cancellation
  acknowledgement after branch quiescence.
- [x] **NODE-13 Port both inline Python nodes** (P0)
  Convert `native.python-code` and `native.duplex-python-code` through the
  Python plugin. Keep Codeflow as the execution provider. Preserve editor
  metadata, Check/Apply, source isolation, execution mode restrictions and
  unload safety. Run both shapes in Separate process and Embedded modes.
- [x] **NODE-14 Update bundled examples and benchmark nodes** (P1)
  Port [sample.prefix](../examples/ProcessorPlugin/src/PrefixPlugin.cpp) and
  all ten [packet examples](../tools/benchmarks/AuditLineflow/Vectors.h).
  Update their paired Python sources and shipped templates. Build the
  external plugin with the exported SDK and replay the original vectors.
  Retain independent low-level controls for performance comparisons.
- [x] **NODE-15 Verify catalog coverage and retire superseded code** (P0)
  Compare all 28 Core and two Python plugin entries with the baseline.
  Verify IDs, shape, labels, defaults, property paths, validation, exact
  packet traces and errors. Open saved graphs with repeated and flipped
  nodes, private overrides and nested children. Check edit, reset, reload
  and reconnect. Remove unused factories, duplicate schemas and obsolete
  tests after checking callers. Retain active algorithms and regression tests.
- [x] **SDK-13 Gate release on cross-runtime conformance** (P0)
  Run the shared positive and negative matrix in Debug and Release. Include
  shutdown, reload, failed starts and queue saturation. Run affected suites
  and full configured Release CTest. Record unavailable modes separately.
- [x] **PERF-53 Measure native node overhead and throughput** (P1)
  Replay the SDK-1 fixtures and the [Lineflow benchmark vectors](../tools/benchmarks/AuditLineflow/README.md)
  on the same toolchain and machine as the baseline. Include the
  [embedded comparison](../tools/benchmarks/CodeflowEmbedded/RunComparison.py)
  when configured. Keep unavailable modes visible in the report.
  Compare equivalent low-level native, SDK sync, SDK async and Python paths
  with fixed packet sizes, graph depths and queue limits. Set budgets from
  the SDK-1 baseline before comparison. Report p50/p95 latency, throughput,
  peak queued bytes and cancellation time, separating startup from steady state.
- [x] **HELP-7 Publish paired node recipes and build instructions** (P3)
  Build and run the published Prefix, threaded producer, ACK and child examples from a clean
  external project. Document supported execution modes, trust boundaries,
  diagnostics, admission guarantees and measured limitations.
  Publish reproducible parity and performance evidence with
  the working examples. Leave unresolved release gates open.

## Node documentation

The [C++ and Python contract](node-documentation.md) extends
[HELP-9](help-system.md#help-9-graphical-node-reference). See the
[verification record](help-system.md#node-documentation-verification) for results and limits.
P0 marks contract, safety and release gates. P1 covers required features and
content. Each migration includes descriptor edits, a rendered Help check and
replay of the documented examples. Preserve the existing runtime behavior.

### Phase 1 — Contract and baseline

- [x] **NDOC-1 Inventory all authoring surfaces** (P0)
  Capture the 28 Core and two Python catalog entries, property keys,
  defaults, topic IDs and packet fixtures. Inventory external examples,
  inline templates, benchmarks, generated snippets and test-only nodes
  separately. Detect omissions and duplicates by ID, including future additions.
- [x] **NDOC-2 Define the shared record and validation fixtures** (P0)
  Specify the exact bounded wire representation, asset ownership, diagnostics
  and lifecycle. Provide paired C++ and Python golden records for inline text,
  files, conditions, child instances, missing docs and malformed input.
- [x] **NDOC-3 Implement safe Markdown and asset resolution** (P0)
  Resolve owner-relative resources, validate text and image limits, link
  targets, directives and field keys. Reject traversal and active content.
  Verify atomic replacement and the generated-only fallback.

### Phase 2 — SDK and publication

- [x] **NDOC-4 Extend the C++ builder and schema adapters** (P0)
  Add node and property documentation, file sources and related IDs.
  Preserve guide links. Cover builder fields and complete YAML schemas.
  Check descriptor extraction without constructing an instance.
- [x] **NDOC-5 Extend Python metadata and inspection** (P0)
  Implement decorator fields, cleaned class docstrings, file precedence and
  property notes. Verify identical Check results across supported execution
  modes without running a handler. Test missing module roots and stripped docs.
- [x] **NDOC-6 Publish immutable documentation snapshots** (P0)
  Carry checked metadata through registry copies, workspace publication,
  inline drafts and composite child expansion. Verify replacement, failed
  Apply, reopen, provider removal and disposal without retaining factories.
- [x] **NDOC-7 Complete the coordinated SDK cutover** (P0)
  Move short hints to `description`, preserve C++ node guide IDs, update
  project callers and all embedded examples together. Rebuild consumers,
  verify schema equivalence and publish a source upgrade table. No aliases.

### Phase 3 — Help compilation and reading

- [x] **NDOC-8 Package articles and resources** (P1)
  Extend HelpCompiler and CMake for Core and external SDK consumers.
  Verify offline QCH text search, static fallback, asset paths and rebuilds
  after editing only a Markdown file or image.
- [x] **NDOC-9 Compose authored and generated sections** (P1)
  Implement the default layout and six optional directives. Verify ordering,
  fenced code, omitted sections, duplicate markers and parameterless nodes.
- [x] **NDOC-10 Render field notes and occurrence details** (P1)
  Keep the grouped list, selected details, diagram and YAML. Verify notes,
  repeated child names, flipped duplex lanes, selection across refreshes,
  keyboard navigation, resizing and zoom.
- [x] **NDOC-11 Connect guides, related topics and runtime pages** (P1)
  Verify F1, Contents, local find, links, history, disabled providers,
  missing targets and workspace switching. Exercise one native, one
  published Python and one inline page end to end before batch migration.

### Phase 4 — All production nodes

The following batches partition the complete production catalog. Include
shared, directional and conditional properties for each applicable shape.

- [x] **NDOC-12 Document routing and control** (P1)
  Cover `native.bypass`, `native.duplex-bypass`, `native.stub`,
  `native.gate` and `native.tap`. Show forwarding, suppression, the private
  branch and branch failures with concrete packet traces.
- [x] **NDOC-13 Document timing and framing** (P1)
  Cover `native.timestamp`, `native.pacer`, `native.framer`,
  `native.timed-framer` and `native.pattern-framer`. Show chunk splits,
  timing, multiple frames, limits and incomplete input.
- [x] **NDOC-14 Document text encodings** (P1)
  Cover `native.hex-encoder`, `native.hex-decoder`, `native.hex-codec`,
  `native.base64-encoder`, `native.base64-decoder` and `native.base64-codec`.
  Check alphabets, separators, padding, wrapping and invalid input.
- [x] **NDOC-15 Document length and checksum envelopes** (P1)
  Cover `native.length-wrap`, `native.length-unwrap`, `native.length-codec`,
  `native.checksum-wrap`, `native.checksum-unwrap` and `native.checksum-codec`.
  Show byte order, covered bytes, invalid sizes and verification failures.
- [x] **NDOC-16 Document stuffing and compression** (P1)
  Cover `native.stuffing-wrap`, `native.stuffing-unwrap`,
  `native.stuffing-codec`, `native.compress`, `native.uncompress` and
  `native.compression-codec`. Check reserved bytes, corrupted data,
  expansion bounds and independent duplex state.
- [x] **NDOC-17 Document Python nodes and both editor templates** (P1)
  Cover `native.python-code` and `native.duplex-python-code`. Verify template,
  checked and published metadata, execution modes, isolated drafts and F1
  after a failed Check. Retain the Codeflow guide.

### Phase 5 — Examples and author guidance

- [x] **NDOC-18 Migrate plugin and paired SDK recipes** (P1)
  Update `sample.prefix`, `example.prefix`, `example.producer`, `example.ack`
  and `example.child` plus the four Python counterparts. Exercise file
  assets, inline bodies, child notes, asynchronous output and guide links
  in an independently built SDK consumer.
- [x] **NDOC-19 Migrate benchmark pairs and internal fixtures** (P1)
  Update both languages for Pass, Upper, Replace, Filter, Delimiter, Binary,
  Checksum, Parameters, Duplex and Diagnostics. Update the test-only
  `example.heartbeat` probe and remaining SDK fixtures. Keep deliberate
  missing-documentation controls and test-only nodes outside production Help.
- [x] **NDOC-20 Update manuals and executable tutorials** (P1)
  Refresh C++ and Python guides, widget previews, source snippets and
  screenshots. Build and run extracted examples. Document third-party
  upgrades and the difference between package search and live references.

### Phase 6 — Acceptance

- [x] **NDOC-21 Enforce catalog and content coverage** (P0)
  Require full ID and field coverage against the live catalog and baseline.
  Check authored summaries, examples, links, images and conditions. Compare
  port shapes, settings, packet traces and failures. Detect stale records.
- [x] **NDOC-22 Verify UI and lifecycle across providers** (P0)
  Exercise narrow and wide layouts, light and dark palettes, keyboard-only
  use and 100% and 200% Windows scaling. Verify offline operation, bounded
  invalid input, unload, reload and absence of code execution on Help open.
- [x] **NDOC-23 Validate release packages** (P0)
  Build Debug and Release, run affected suites and full configured Release
  CTest. Verify exported SDK, packaged QCH and both Python modes in a clean
  installation fixture. Record coverage and any unverified cases in
  [Help verification](help-system.md) before closing the milestone.

## Interface designer

[WYSIWYG specification](interface-designer.md). Planned work in dependency order.
P0 covers safe integration and core workflows. P1 completes editing and release
coverage. Both priorities are required for milestone completion.

### Phase 1 — Command inventory and layout contract

- [ ] **LAYOUT-1 Inventory surfaces and defaults** (P0)
  Map every menu, toolbar and status control to command IDs, owners and allowed targets.
  Capture existing layouts and reserved regions.

- [ ] **LAYOUT-2 Define the layout model** (P0)
  Implement typed command, separator, space, stretch, dropdown and menu items. Validate
  bounds, placement, duplicates and cycles.

- [ ] **LAYOUT-3 Register the action catalog** (P0)
  Expose searchable labels, icons, shortcuts and target eligibility for built-in and plugin
  actions. Keep browsing categories separate from layout items.

- [ ] **LAYOUT-3.1 Define plugin placement registration** (P0)
  Specify and implement [contribute()](interface-designer.md#plugin-default-placement)
  for existing surfaces only. Validate ownership, target capabilities, containers,
  anchors and duplicates. Track registration handles and roll back failed startup.

- [ ] **LAYOUT-4 Define factory layouts and storage** (P0)
  Specify all eight target paths, explicit defaults and empty arrays. Test round trips,
  unavailable IDs and malformed input in isolated fixtures.

- [ ] **LAYOUT-4.1 Compose provider defaults** (P0)
  Resolve anchor chains, stable ordering, missing anchors and cycles before filtering.
  Share composition across preview, runtime and reset. Preserve explicit overrides,
  empty lists and in-progress edits independently per target.

### Phase 2 — Shared rendering and live routing

- [ ] **LAYOUT-5 Resolve visible items** (P0)
  Share ordered resolution across preview and runtime. Test hidden commands, empty menus,
  repeatable separators and spacer behavior.

- [ ] **LAYOUT-6 Build the Qt surface adapters** (P0)
  Render menus, toolbars and status controls from the model with native geometry, overflow and
  palette-aware icons.

- [ ] **LAYOUT-7 Isolate preview and runtime actions** (P0)
  Use inert preview bindings. Verify live window and terminal identity, shortcut uniqueness
  and safe handling of stale targets.

### Phase 3 — Visual editing

- [ ] **LAYOUT-8 Build the designer pages** (P0)
  Add Interface pages, target selection, actual-size preview, searchable catalog and separate
  structural elements. Preserve drafts when browsing.

- [ ] **LAYOUT-9 Implement placement and removal** (P0)
  Support insertion markers, reordering, auto-scroll, removal zone, double-click, Escape,
  Delete and rejected drops.

- [ ] **LAYOUT-10 Edit separators and spacing** (P1)
  Implement wide drag grips, fixed width and flexible spacing with distinct editing and
  runtime presentation.

- [ ] **LAYOUT-11 Edit menus and dropdowns** (P1)
  Support nested navigation, moving between containers, naming, icons and safe subtree
  removal.

- [ ] **LAYOUT-12 Add undo and accessible controls** (P1)
  Provide undo, redo, keyboard alternatives, focus recovery and screen reader feedback for
  every edit.

### Phase 4 — Settings and live surfaces

- [ ] **LAYOUT-13 Integrate settings transactions** (P0)
  Bind the designer through settings descriptors. Verify Apply, OK, Cancel, page reset,
  concurrent changes and failed persistence.

- [ ] **LAYOUT-14 Connect terminal toolbars** (P0)
  Replace group selectors with individual commands for embedded and detached groups. Verify
  split views, moves and new windows.

- [ ] **LAYOUT-15 Connect status bars** (P0)
  Apply both status layouts while protecting connection messages, retries and processing
  faults.

- [ ] **LAYOUT-16 Connect the main toolbar** (P1)
  Enable the main toolbar through View, initially hidden. Keep visibility independent of
  layout edits.

- [ ] **LAYOUT-17 Connect menus** (P0)
  Apply main menu, tab and terminal display layouts. Preserve dynamic entries, mouse
  reporting, keyboard routing and safe popup replacement.

- [ ] **LAYOUT-18 Add Customize entry points** (P1)
  Open the correct page and target from each host. Verify recovery with empty layouts and
  hidden toolbars.

### Phase 5 — Plugin lifecycle and cleanup

- [ ] **LAYOUT-19 Handle live provider changes** (P0)
  Test unload during editing, late registration, missing IDs, persistent positions and
  provider resource release.

- [ ] **LAYOUT-19.1 Verify contributed placements across provider changes** (P0)
  Cover reversed load order, rollback, unload during popup tracking, re-registration,
  manual removal, restart and page reset. Verify no plugin-owned surfaces are created.

- [ ] **LAYOUT-20 Retire selector editing** (P0)
  Remove raw group and command selector entry, old expansion logic and obsolete tests after
  all callers use typed layouts. Preserve unrelated settings.

### Phase 6 — Acceptance and documentation

- [ ] **LAYOUT-21 Verify behavior and persistence** (P0)
  Run model, command, settings, plugin and GUI suites. Exercise invalid layouts, reset,
  interrupted edits and shortcut conflicts.

- [ ] **LAYOUT-22 Compare preview and applied UI** (P0)
  Capture all targets at multiple scales and palettes. Verify keyboard-only workflows, narrow
  windows and overflow.

- [ ] **LAYOUT-23 Publish Help and release evidence** (P1)
  Document customization and contribute() examples with screenshots. Build Debug and Release, run
  configured Release CTest and record limitations.
