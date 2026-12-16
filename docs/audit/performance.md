# Performance and resource use

**The largest observed cost was retaining and processing terminal history across tabs.** At 32 tabs, a 128 KiB burst took a median 50.1 ms just to deliver to displays. The median full turn was 52.5 ms. Private commit approached 5 GiB and closing a populated workspace took about 2.45 seconds. Reducing the retained line count relieved memory pressure and close time. It did not improve burst latency in the control run.

## Scope and method

Baseline `284db50`, Windows 11 x64, Ryzen 9 5900X (24 logical processors), Qt 6.12.0, MSVC 19.44 Release /O2, Ninja. Standard scheduling, shared machine, warm OS caches possible. Test data under a local temporary directory. Windows Qt platform for visible measurements. No physical serial I/O, external endpoints or saved user workspace. [Reproduction and suite results](verification.md).

[AuditProfile](../../tools/benchmarks/ApplicationProfile/AuditProfile.cpp) uses the real App, plugins and GUI event loop with disconnected serial definitions. Its isolated options replace application data. The startup path corresponds to the [entry point](../../src/main.cpp). No interaction with the installed profile. Data from three fresh processes [1](benchmarks/Gui1.json), [2](benchmarks/Gui2.json), [3](benchmarks/Gui3.json). Run 1 predates the extra cell-size and history fields. Each runs 1, 8 and 32 tabs in ascending order. Later populations can benefit from warmed caches. Reported values are medians across the three runs, including medians of nearest-rank percentiles. Raw time arrays are p50, p95, p99 and max in milliseconds. One-off experiments are identified below.

### Lifecycle

Empty App construction median 94.5 ms. Main entry to first zero-delay GUI callback 362.3 ms (358.0–362.8). No process image load or OS compositor timing. App plugin discovery, settings and activation are included. Fresh profiles make the result sensitive to first-write costs.

| Tabs | Save session | Save workspace | Restore workspace | Session close / open¹ | First presentation on restart¹ | Add / close one view | Close before / after stream |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 7.15 | 9.11 | 35.03 | 41.8 / 43.2 | 415.5 | 12.22 / 5.18 | 26.8 / 67.2 |
| 8 | 7.99 | 8.93 | 92.96 | 53.8 / 91.9 | 437.9 | 15.37 / 6.06 | 37.4 / 458.8 |
| 32 | 10.43 | 11.12 | 291.34 | 123.2 / 327.9 | 574.5 | 20.68 / 8.34 | 98.1 / 2450.4 |

All times in ms. ¹ [Separate lifecycle run](benchmarks/Sessions.json), one sample per size. Each restart starts ApplicationProfile in a child with a marked synthetic copy, disconnected snapshots and a seeded last workspace. It checks actual paint events and restored counts. A later same-path open inside that child takes the recent-workspace shortcut and is excluded from the restore column. Save workspace follows save session, so it is largely clean. Add and close measure synchronous returns for an extra empty view. Close after streaming includes **one extra stored object**, while active view count stays constant. Reopening restored 2, 9 and 33 objects as designed. See UX-01.

Switching tabs before traffic (100 changes per run) took p50/p95/p99 of 2.95/3.41/3.52 ms at 8 and 3.52/4.29/5.16 ms at 32. In the [additional control](benchmarks/Full.json), after traffic stopped, the values were 3.26/4.21/4.61 and 4.37/5.76/7.21 ms. These include one event pump. Interactive switching during a continuously backlogged stream needs a separate experiment.

### Session catalog scaling

[Catalog probe](benchmarks/Catalog.json) creates empty sessions through App and triggers the actual Session.Open and Session.New actions. A zero-delay callback observes the active modal dialog and rejects it. This measures time to nested event dispatch, including synchronous preparation and dialog construction. It excludes user input, final presentation and session activation. Median of five repetitions after discarding the first per command and population, ms.

| Saved sessions | 1 | 10 | 50 | 100 |
|---|---:|---:|---:|---:|
| Open session picker | 10.75 | 26.59 | 101.27 | 227.07 |
| New session name prompt | 10.51 | 22.91 | 91.71 | 181.44 |

[App::_chooseSession](../../src/App/src/App.cpp#L1991) loads each document for its name. [nextSessionName](../../src/App/src/App.cpp#L61) also loads and checks every entry before proposing a name. Both paths block the command handler. The timing includes other setup work. No cost per YAML field was isolated. P-05 proposes a bounded metadata snapshot with revalidation, including external edits and missing documents.

### GUI load profile

One selected view in an 1100×760 window. Each round enqueues a zero-delay callback, calls `TerminalDisplay::receive` once per tab with printable ASCII ending in CRLF, and pumps events twice. There are 200 rounds of 64 B followed by 200 of 4096 B per tab. Each round is a synchronous synthetic burst. The application transport normally delivers budgeted events. Real traffic need not align into these bursts.

| Tabs × bytes | Receive p50 / p95 / p99 | Callback p95 | Full turn p50 / p95 / p99 | Aggregate MiB/s | CPU %¹ |
|---|---:|---:|---:|---:|---:|
| 1 × 64 | .071 / .115 / .142 | .119 | .964 / 2.806 / 3.258 | .042 | 54 |
| 8 × 64 | .432 / .590 / .665 | .593 | 1.235 / 1.785 / 2.122 | .386 | 99 |
| 32 × 64 | 1.971 / 2.610 / 3.072 | 2.620 | 3.040 / 4.210 / 4.693 | .660 | 95 |
| 1 × 4096 | 1.510 / 1.720 / 2.030 | 1.723 | 2.435 / 2.950 / 4.026 | 1.549 | 99 |
| 8 × 4096 | 11.704 / 13.354 / 17.265 | 13.363 | 12.985 / 15.857 / 18.847 | 2.305 | 96 |
| 32 × 4096 | 50.101 / 56.401 / 61.727 | 56.414 | 52.488 / 58.397 / 65.292 | 2.395 | 99 |

¹ Process user + kernel CPU time divided by wall time, 100% = one logical CPU. Timer granularity affects short cases. Full turn includes event dispatch and Qt painting work. The viewport event filter observed 200–221 paints per 200 rounds across all tabs. This provides a receive-to-event-pump proxy. Paint completion per packet, display scanout and device-to-screen latency were not measured. Aggregate rate includes all tabs and deliberate presentation overhead. It is not a transport speed limit.

```mermaid
xychart-beta
    title "4 KiB per tab, p95 GUI turn"
    x-axis "Open terminals" [1, 8, 32]
    y-axis "Milliseconds" 0 --> 65
    bar [2.95, 15.86, 58.40]
    line [16.67, 16.67, 16.67]
```

The line is an illustrative 60 Hz frame interval. At 32 tabs synchronous receive occupies about 95% of the median turn. An optimization confined to the final paint has limited leverage here. At one tab with tiny packets the relationship reverses. Measure event and paint scheduling before changing the parser.

### History control and soak

Private commit uses GetProcessMemoryInfo PrivateUsage. Working set, virtual reservation, live objects and committed memory are different metrics. The three-run median before → after streaming was 24.0 → 178.2, 40.5 → 1277.6 and 96.1 → 5041.5 MiB. After final restoration and closure, 59.5 MiB remained versus 20.4 MiB at startup. This residual includes caches and allocator retention. It does not establish a leak.

| Single paired comparison | 1 tab | 8 tabs | 32 tabs |
|---|---:|---:|---:|
| [10,000 configured, 7,768 observed lines](benchmarks/Full.json), MiB | 178.4 | 1278.3 | 5039.4 |
| [1,000 configured and observed](benchmarks/Short.json), MiB | 45.9 | 201.4 | 744.3 |
| Close with longer history, ms | 85 | 419 | 2214 |
| Close with shorter history, ms | 32 | 111 | 369 |
| 4 KiB turn p95 longer / shorter, ms | 2.91 / 3.16 | 15.55 / 17.57 | 61.09 / 65.22 |

These controls include 100 additional post-load switches at 8 and 32. Only the fixture setting changed. At 32 tabs the shorter configuration used 85% less memory at the checkpoint and closed 83% faster, at the cost of discarding earlier lines. Eviction work and host variation could explain the slightly worse latency. No automatic history reduction is recommended.

[TerminalScreen::Cell](../../src/Core/inc/Termaster/Core/Terminal/TerminalScreen.h) measured 128 bytes before external text storage. At 108 columns, 7,768 full-width history rows alone would require about 102.4 MiB of cell slots per view. This estimate excludes row capacity, strings and active data. The two-million-cell limit is per screen. A maximum-sized allocation of that many slots corresponds to 256 MiB before overhead. The cap is meaningful, yet aggregate exposure scales with view count.

[Hidden-window soak](benchmarks/Soak.json) used one tab, 38,500 packets of 4096 bytes over 90.45 s. No paint events were recorded. History reached 10,000 rows. From block six through 154 the last sample within each block was 221.48–221.88 MiB. After closure 20.29 MiB remained. This is a bounded saturation check. It cannot exclude slow leaks, reconnect leaks, sustained visible rendering costs or day-long drift. A per-process GPU engine query returned no attributable samples. GPU load is unknown. Heap allocation counts and copy bandwidth were not collected. See [specific copy sites](architecture.md).

## Processor profiles

[Native CSV](benchmarks/Native.csv) contains 205 observations. Median elapsed time per iteration across five measured repeats after warmup, µs. A 20,000-iteration loop may include event handling. Direct bypass omits the graph. The graph columns below use the ordinary serialized benchmark, with event-driven variants preserved in the CSV.

| B | Direct bypass | Lineflow 1 / 4 / 16 bypass nodes | HEX | Base64 | Compression |
|---:|---:|---:|---:|---:|---:|
| 1 | .269 | 20.39 / 21.52 / 32.56 | .492 | .500 | 2.02 |
| 64 | .261 | 20.55 / 23.48 / 34.81 | 1.85 | 1.19 | 2.37 |
| 4096 | .287 | 19.62 / 21.34 / 34.12 | 73.07 | 33.53 | 16.07 |

The nearly flat one-node cost across sizes suggests a fixed scheduling component. The direct/graph gap includes different dispatch paths. Dense framing at 4096 B cost 170.37 µs per input. Many emitted frames make this a different workload from a single-output codec.

[Matched prototype](benchmarks/Embedded.json), same host harness, threaded facade, 500 packets at 1 KiB and 50 at 64 KiB after 16 excluded warmups. Metadata discovery took 311 ms, embedded initialization 100 ms. Fresh pipes and reused interpreter state make startup comparisons asymmetric.

| Backend | Nodes | 1 KiB p50 / p95 µs | 1 KiB MiB/s | 64 KiB p50 / p95 µs | 64 KiB MiB/s |
|---|---:|---:|---:|---:|---:|
| Native | 1 | 163 / 295 | 5.00 | 176 / 213 | 328.81 |
| Native | 2 | 189 / 262 | 4.71 | 206 / 274 | 278.53 |
| Python pipe | 1 | 434 / 525 | 2.15 | 518 / 936 | 109.86 |
| Python pipe | 2 | 794 / 947 | 1.19 | 982 / 2138 | 53.18 |
| Python embedded | 1 | 241 / 346 | 3.72 | 263 / 307 | 225.26 |
| Python embedded | 2 | 357 / 477 | 2.42 | 408 / 545 | 137.36 |

One-node direct p50 at 1 KiB was 3.2, 275.8 and 51.2 µs respectively. This isolates an important facade cost. Embedded execution changes fault and cancellation behavior. Keep backend choice explicit. The [separate Codeflow run](benchmarks/Codeflow.json) observed 250 paired Rx and Tx packets each, 2,419 packets/s combined, p95 1.138 ms and max completion skew 1.691 ms. These are processor outputs. Physical writes, queue admission and peer delivery are separate events. The [ten authoring examples](lineflow-comparison.md) use different boundaries and provide p99 values.

See [P-01 through P-05 and LF-01](recommendations.md) for experiments, risks and acceptance targets.
