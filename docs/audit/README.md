# Termaster audit · 16 December 2026

**Overall assessment: 6/10.** The current desktop application has useful safeguards for packet integrity, workspace persistence and asynchronous cancellation. The biggest measured constraints are the cost of retaining screen history and processing simultaneous bursts on the GUI thread. The most immediate UX improvements are clearer action scope, explicit processing state and unambiguous feedback after an edit.

Baseline `284db50`. Windows Release, Qt 6.12.0 and MSVC x64. No production source, UI, data format or runtime architecture changes. All findings refer to this checkout and synthetic fixtures.

The assessment below records the original baseline. Phase 1 resolved
[the three diagnostic failures](verification.md#optional-capture-and-diagnostic-failures)
and [the guidance conflict](architecture.md#documentation-drift-and-tests).
Phase 2 results are recorded in [verification](verification.md#phase-2)
and [application performance](../application-performance.md).
Phase 3 [verification](verification.md#phase-3) includes the new
[icon references](../iconography.md) and [dispatch measurements](benchmarks/Dispatch.json).
Phase 4 records [performance and sustained load](integrated-performance.md)
and [interface and first-module checks](interface-evaluation.md).
The five-person study is pending.
The original findings and screenshots describe the baseline. Use the
[roadmap](../roadmap.md#audit-follow-up) for current implementation status.

## Decision summary

| Area | Expert score | Reason and evidence |
|---|---:|---|
| Performance and resource scaling | 5/10 | A single 4 KiB input turn was 2.44 ms median. At 32 simultaneous tabs the median turn took 52.49 ms and private commit reached about 4.92 GiB. [Measurements](performance.md) |
| Architecture and maintainability | 7/10 | Clear worker ownership and bounded queues. The 502-line materialization path and duplicated ownership copies complicate maintenance. [Architecture](architecture.md) |
| Interface and accessibility | 6/10 | Good settings preview and error details. Bulk action scope and immediate changes need clearer cues. [Usability](usability.md) |
| Everyday workflows | 7/10 | Restoration and preserved drafts work. Saved views return after Close and recent items are hard to identify. [Scenario paths](user-scenarios.md) |
| Icon recognition | 6/10 | Familiar editing symbols, ambiguous topology and overlapping command metaphors. [Inventory and actual fragments](icons.md) |
| Python authoring | 8/10 | One short source file and generated scalar properties. Host testing and retained-state policy need better tooling. [Python](lineflow-python.md) |
| C++ authoring | 5/10 | Precise byte and callback contracts. Simple transformations still require lifecycle expertise. [Native](lineflow-cpp.md) |
| Lineflow integration | 7/10 | All ten examples work at the tested API boundaries. Deployment paths have different overhead and isolation. [Paired examples](lineflow-comparison.md) |
| Verification | 7/10 | 73/73 standard suites passed. Two opt-in capture failures and one standalone linker issue reduce confidence in optional checks. [Commands and exceptions](verification.md) |

Scores are ordinal engineering judgments. Five denotes usable behavior with material friction, seven a sound core with specific gaps, nine strong evidence across common and edge scenarios. Overall judgment gives priority to responsiveness and the impact of mistakes on active terminals. There were no participant studies.

## Ten highest-impact findings

| Rank | ID | Finding |
|---:|---|---|
| 1 | P-01 | At 32 tabs, retaining 7,768 rows per tab raised private commit from 96 to 5,042 MiB. |
| 2 | P-02 | Aligned 32 × 4 KiB bursts delayed a queued GUI callback by 56.4 ms p95. |
| 3 | P-03 | Closing the populated workspace took 2.45 s median. An empty-history close at the same active count took 98 ms. |
| 4 | P-05 | At 100 empty sessions the picker took 227 ms and the new-name prompt 181 ms. Both load the catalog synchronously. |
| 5 | UX-05 | An open device can have both processing lanes blocked after one malformed packet. Retry intent also outlives a failed connection. |
| 6 | UX-02 | Selected and bulk start controls use similar symbols and shortcuts. Consequences differ materially. |
| 7 | UX-03 | Live graph selection is adjacent to staged property edits. A reusable 1×1 operation cannot serve as the terminal root. |
| 8 | V-01 | The opt-in Inplace capture crashes during a widget grab. Standard interaction tests passed. |
| 9 | LF-03 | A packet size limit does not bound persistent module state. Framing authors need explicit limits. |
| 10 | LF-01 | In the matched threaded prototype a 1 KiB pipe-backed packet took 434 µs p50 for one node and 794 µs for two. |

The most informative control changed only the fixture history setting. Keeping 1,000 rows lowered 32-tab private commit from 5,039 to 744 MiB and close time from 2.21 to 0.37 s. Turn p95 went from 61.1 to 65.2 ms. **Shorter history is a retention trade-off, not a latency fix.** A separate hidden-window run stabilized near 221.5 MiB for one saturated view over a 90-second test. No result establishes day-long leak freedom.

## Ten small changes to start with

1. Guard the Inplace capture across deferred deletion and verify editor identity.
2. Resolve the optional Stop assertion against intended periodic-send behavior.
3. Link Qt Help in the standalone processor benchmark.
4. Use a neutral success message after applying a Lineflow edit.
5. Explain that Close view retains a disconnected session definition.
6. Name the affected terminal count in bulk actions.
7. Mark immediate graph selection and the 2×2 root requirement.
8. Keep retry intent visible without hover.
9. Label Favorites and populate recent-slot names in natural order.
10. Publish bounded Python and C++ first-packet examples with one common expected byte sequence.

## Implementation order

First stabilize optional diagnostics and align stale documentation. Then run independent memory/close, GUI scheduling, catalog, UX and SDK work packages. Compare them on matched fixtures before integrating. The [finding register](recommendations.md) contains effort, risk, acceptance criteria, dependencies and an impact matrix. The [comparison with ten tools](comparisons.md) supports focused improvements. It provides no competing product speed claims.

The main architectural risks are blocking teardown, costs multiplied across per-view limits, lifetime mistakes at provider boundaries and too many responsibilities in terminal creation. For external authors, the largest gaps are a supported host-independent test workflow, native registration/packaging guidance and reusable cancellation or buffering contracts. Preserve explicit packet boundaries, opt-in recording, scoped favorites, atomic publication and plugin leases.

## Scope limits

- Tests used the real App event loop, native Qt fixtures, local helper processes and synthetic or loopback traffic. There was no physical device or external transport acceptance. Neither a full manual tour of every OS dialog nor a screen-reader review was completed.
- The current terminal supports Bypass and Lineflow. Simplex and Duplex were checked as single-lane operations and paired diagrams. No separate terminal mode switches exist.
- Native examples share one class and exercise the public Processor ABI. End-to-end external plugin packaging was not demonstrated. Python examples use the actual process host. A separate prototype controls facade and packet size for comparisons.
- GPU attribution, actual heap allocation counts, end-to-photon timing and a long-duration visible soak remain open. No speculative performance gain is treated as delivered.

[Raw benchmark files](benchmarks/) · [Screenshots and atlases](images/) · [Verification details](verification.md)
