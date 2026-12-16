# Finding register and implementation plan

**Prioritize the cost of retained history, responsiveness and predictable actions on live terminals.** The audit introduced no runtime fixes. All targets below are proposed acceptance criteria. They are neither observed improvements nor existing service commitments.

P0 = production data loss, critical failure or hang. P1 = substantial impact. P2 = worthwhile correction. P3 = maintenance or polish. No production P0 was established. V-01 is high priority for test reliability. Its known scope is an opt-in test process.

Evidence: **M** measured, **R** reproduced, **C** code, **E** expert assessment, **H** hypothesis. A combined tag distinguishes a real observation from a proposed explanation or user impact. Effort S ≈ up to two engineering days, M ≈ three to five, L ≈ over five. Risk low/medium/high estimates regression exposure. Run order and dependencies appear below.

## Runtime and architecture

Details and reproduction are in [measurements](performance.md), [ownership and source anchors](architecture.md) and [verification](verification.md).

| ID · evidence | Trigger, cause and effect | Change, alternative and expected effect | Effort / risk · gate |
|---|---|---|---|
| P-01 P1 M/C | TerminalScreen::Cell, 32 histories. Per-view caps and 128-byte slots allow 5,042 MiB median private commit. | Prototype compact immutable history runs sharing style and text. Offer an explicit lower-history preset as an interim choice. Preserve user retention by default. | L/high · ≤3,500 MiB at unchanged 7,768 rows per view. Exact text, selection, style, wide cells and recording parity. |
| P-02 P1 M/C | TerminalDisplay::receive, 32×4 KiB aligned burst. Serial GUI processing delays the callback 56.4 ms p95. | Schedule bounded work across views with a time budget. Defer only redundant hidden layout when safe. Alternative: fair scheduling at existing GUI ingress. | L/high · repeat an equivalent **queued** workload with p95 heartbeat <16.7 ms and ≥90% baseline throughput. Keep direct-call control, ordering, parser replies and packet counts. |
| P-03 P1 M/H | App::closeWorkspace, populated histories. 2.45 s vs 98 ms before traffic. Reclamation likely contributes. Worker waits and saves are not separately attributed. | Time capture, sync, joins and destruction separately. Stage teardown after durable save. Consider chunked reclamation with a busy state. | L/high · p95 input heartbeat <50 ms during close and median completion <1 s across five loaded runs. Failed saves retain owners. No pending worker at unload. |
| P-04 P2 C/H | TerminalDisplay::_layout and _rebuildVisualRows. Cache hit checked after visible cell assembly. Evictions invalidate the reusable prefix. | Count rebuilt rows, allocations, selection notifications and cache hits. Try revision-first lookup or rolling source offsets where confirmed. | M/high · ≥20% less CPU on the relevant warm workload, ≤5% regression on misses. Check wrap, scroll, cursor, selection, graphics and Unicode at four scales. |
| P-05 P1 M/C | App::_chooseSession and nextSessionName load every document before both prompts. 100 empty sessions cost 227/181 ms. | Use bounded, invalidatable session metadata or asynchronous enumeration with loading feedback. Revalidate path, UUID and errors before opening. | M/medium · both warm medians <75 ms at 100. Verify external rename, unreadable file and duplicate names. |
| A-01 P2 C/E | TerminalController::_materialize spans 502 lines. Failure paths cross device, view and callback ownership. | Extract preparation and binding into private functions with one commit point. Alternative: initially isolate rollback tests only. | M/high · no partially published view after injected failures at each boundary. No duplicate signal after 100 reopen cycles. |
| A-02 P2 C/H | ThreadedSerialDevice destruction waits for plugin calls. SaveQueue::flush waits synchronously for work. Slow handlers can stall shutdown. | Add duration diagnostics without packet contents. Initiate cancellation earlier and keep leases during waits. Avoid forced thread termination. | M/high · a two-second synthetic block is observable, no premature unload, no callback after teardown. |
| A-03 P2 C/H | Router, threaded facade and registry have six potential owning-copy sites. Actual redundant bytes unknown. | Record bytes per boundary before trying an owned fast path. Keep defensive copying at borrowed boundaries. | M/high · prove fewer copied bytes at 64 KiB with unchanged raw-data ownership, unload, NUL and cancel tests. |
| A-04 P3 C/E | Repeated plugin setup/exception cleanup in three transports may drift. | Share failure-injection tests first. Introduce a private guard only if rollback contracts match. | S/medium · fail each registration step and verify identical cleanup without losing backend-specific actions. |
| A-05 P2 C/R | AGENTS and older connection sections disagree with current requested-state and terminal mode behavior. Incorrect maintenance could disable retry or write invalid keys. | Align guidance with APP-35 and current terminal processing. Mark historical sections clearly. | S/low · one active statement per behavior. Failed-request restart and 2×2 selector tests linked. No migration. |

## User interactions

[Visual evidence](usability.md), [walkthrough](user-scenarios.md) and [per-icon findings](icons.md) provide the conditions and affected controls. Recognition thresholds below require future participant testing.

| ID · evidence | Trigger, cause and effect | Change or alternative | Effort / risk · gate |
|---|---|---|---|
| UX-01 P2 R/E | Close terminal clears connection intent while retaining the object. Closed views return at restore. | Use “Close view” and a tooltip explaining reopening. Avoid destructive removal. | S/low · 4 of 5 unfamiliar evaluators correctly predict both object and connection state. |
| UX-02 P1 R/E | Terminal menu and context menu order differ. Bulk Start and selected Connect share a symbol and near-identical chords. | Align order, isolate bulk actions and name target count. Alternative: scope-aware tooltip before activation. | M/medium · zero wrong-scope actions in a scripted mixed-state matrix across main and detached windows. Preserve current shortcuts. |
| UX-03 P1 C/E | Processing mode and graph changes apply immediately beside staged properties. 1×1 blocks disappear from terminal selection by design. | Label live selection and “2×2 diagram required”. Offer a one-lane preset inside 2×2. Keep explicit property apply. | M/high · indicate scope before activation. Preserve Bypass draft and settings on failed publication. 4 of 5 novices assign Rx-only without help. |
| UX-04 P2 R/C | LineflowEditorDialog routes success and failure through the same red label. | Use palette-aware neutral success, distinct error text and accessible state. | S/low · success, invalid draft and storage failure distinguishable without color in both palettes. |
| UX-05 P1 R/E | A HEX fault can block both directions while the backend stays open. Automatic transport retry is clearest on hover. | Show persistent connection intent and separate graph fault status with node/lane navigation. Alternative: expand current group status on demand. | M/medium · users can distinguish retry from failed processing without hover. One activation reaches fault details. Never expose payload or implicitly bypass. |
| UX-06 P2 R/E | Duplicate names show UUIDs. Unlabeled favorites repeat Bypass. Reset semantics rely on context. | Add readable directory hints, Favorites heading and inherited value/scope tooltip. Keep full identities accessible. | S/low · duplicate-name selection remains stable. Empty favorites and unknown IDs survive. Reset affects only the active layer. |
| UX-07 P2 R/E | Shortcut table displays empty recent-slot labels and orders .10 before .2. Close is 16×16. | Label and sort slots naturally. Test padded Close and keyboard focus return without changing icon geometry. | M/medium · all ten slots readable in order. No overlap or inadvertent activation on the four overflow fixtures. |
| UX-08 P3 R/E | Welcome requests a session before any workspace exists. | Explain the prerequisite inline while retaining the two-stage page. | S/low · correct explanation before and after workspace opening. |
| IC-01–04 P2/P3 R/C/E | At small sizes topology is subtle, symbols overlap in meaning, disabled marks fade and some reference images are historical. | [Individual proposals and tests](icons.md#findings-and-acceptance) cover descriptions, contextual labels, disabled-state experiments and reference versions. | S–M/low–medium · check all four scales, both palettes and real action registrations. Preserve approved shape until reviewed. |

## Extension and test reliability

[Lineflow API evidence](lineflow-comparison.md) and [capture diagnostics](verification.md) describe reproduction, limitations and alternatives.

| ID · evidence | Trigger and impact | Proposed correction | Effort / risk · gate |
|---|---|---|---|
| LF-01 P2 M | Small pass-through packets pay fixed process and dispatch costs. | Profile one vs two nodes before adding opt-in framing or batching. Keep executor boundaries intact. | M/high · ≥20% better throughput on a nominated compatible workload, exact output sequence and cancellation accounting. |
| LF-02 P2 C/E | Each native synchronous author must implement callback and cancellation boilerplate. | Export a tested synchronous adapter or a small supported template. | M/high · pass, drop and multiple-output examples complete once. Rejection consumes nothing. Unload waits for completion. |
| LF-03 P1 C/H | User-owned pending buffers and script heap exceed the protection provided by packet quotas. | Provide a bounded helper and explicit reject/reset semantics. Alternative: ship tested guard examples. | M/medium · test no delimiter up to limit and limit+1, split frames, 0-length payloads and cancel. No silent discard. |
| LF-04 P2 C/E | Python probe imports a test Client. Native fixture bypasses package registration. External first-run setup is fragmented. | Deliver a public packet runner and one minimal plugin consumer with install/load/unload instructions. | M/medium · clean external checkout runs all ten vectors per language without private headers or importing repository tests. |
| LF-05 P2 C/H | Native schema/default and implementation validation can diverge. | Generate both from one descriptor or verify consistency in SDK tests. | M/medium · invalid types and boundary values match host validation, unknown fields round-trip. |
| LF-06 P2 C/E | Process containment can be confused with permission or heap isolation. Embedded code shares process lifetime. | Explain execution scope, termination and diagnostic differences in Execution help. | S/low · both modes have a failure/recovery example and a clear trust statement. |
| V-01 P1 R/H | Optional Inplace capture crashes during grab. Pending deletion is suspected. | Wait for a guarded editor to be destroyed and require a fresh visible editor before grab. Investigate production reopen only if separately reproducible. | S/medium · 20 consecutive native and offscreen close/reopen captures without fault or stale editor. |
| V-02 P2 R | Periodic sender capture expects hidden Stop but observes a visible control. | Establish expected behavior with the UX owner and update the optional assertion and screenshot together. | S/low · synthetic Stop is reachable, cancels safely and produces no replay. Capture and ordinary test pass. |
| V-03 P2 R | Standalone ProcessingProfile misses Qt Help dependency. | Add Qt Help to that diagnostic target or consume the existing target graph. | S/low · documented configure, link and all 205 records without linker workaround. |

## Independent work packages

| Order | Package and priority | Depends on | Exit condition |
|---|---|---|---|
| 1 | V-01–03 and A-05, reproducibility P1 | None | Optional captures stable and standalone benchmark reproducible. Replace conflicting guidance. |
| 2A | P-01 and P-03, memory and close P1 | Baseline fixtures, independent of UI | Keep 7,768 rows. Meet memory, teardown and save-failure gates. |
| 2B | P-02, P-04, A-02 and A-03, GUI and workers P1 | Instrument scheduling first. Compare with unchanged history before integrating 2A. | Meet heartbeat, throughput, packet and teardown gates. No speculative ownership changes. |
| 2C | P-05, catalog P1 | Independent of terminal and graph | Modal timing target with changed, missing and corrupt files covered. |
| 2D | UX-02–05, scope and feedback P1 | Capture fixes for acceptance, shared icon vocabulary | Mixed-terminal matrix and fault/recovery checks pass. |
| 2E | LF-03, LF-04 and LF-06, onboarding P1/P2 | Public SDK version and bounded protocol policy | First public runner, overflow tests and trust guidance delivered. |
| 3 | LF-01/02/05, UX-01/06–08, IC-01–04 and A-01/04 P2/P3 | Use phase 2 evidence. Separate branches by feature. | First-module comparison repeated, no regressions in keyboard, persistence, transaction or provider tests. |
| 4 | Acceptance | Candidates integrated | Repeat all suites, five visible runs, a [15-minute synthetic soak](integrated-performance.md#gpu-and-sustained-load), profiler attribution and a small independent usability study. Report confidence and regressions before changing defaults. |

## Effect versus effort

| Expected effect | Small | Medium | Large |
|---|---|---|---|
| High | V-01, UX-04, A-05 | P-05, UX-02/03/05, LF-03 | P-01/02/03 |
| Medium | V-02/03, UX-01/06, IC-01/02, LF-06 | P-04, LF-02/04/05, UX-07, IC-03 | Reassess after profiling |
| Conditional or low | IC-04, UX-08, A-04 | A-01/02/03, LF-01 | Avoid broad rewrites |

Effects outside measured controls are estimates. Compare future performance on the same host, build flags, fixture bytes and view counts. Preserve each raw run and report outliers. Do not trade silent data loss, hidden connection attempts or weaker plugin lifetime guarantees for passing a timing threshold.
