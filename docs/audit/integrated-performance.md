# Integrated performance verification

Production revision `dc4e71f`, Windows x64, MSVC 2022 and Qt 6.12.0 Release.
The only C++ changes during measurement were in the optional AuditProfile
executable. [All 73 suites](benchmarks/Phase4/Tests.csv) passed in 135.20 s.
Four symlink cases lacked host support. Eleven additional cases require
opt-in settings within otherwise passing executables. No serial hardware or
external network was exercised.

## Acceptance

Use the [original targets](recommendations.md) and [original runs](performance.md).
Each group below contains separate processes. Timing probes ran sequentially.
The [reproduction procedure](../../tools/benchmarks/ApplicationProfile/README.md#integrated-windows-verification)
uses one mode per process. An initial control left SHORT_HISTORY present as an
empty string in PowerShell 7.7. Its 1,000-row follow-ups were discarded. Every
accepted 32-view case had 108 columns, 7,768 history rows, 6,400 packets at
4 KiB, paint events and 33 restored definitions including the closed view.

| Finding | Result for this fixture | Confidence and limits |
|---|---|---|
| P-01, ≤3,500 MiB | [Five visible runs](benchmarks/Phase4/Visible.json) reached 250.9–256.4 MiB private commit after streaming, median 251.9 vs 5,041.5 MiB originally. | High for this synthetic stream. Styles and nonrepeating data affect compression. |
| P-02, p95 <16.7 ms and ≥90% throughput | [Three queued runs](benchmarks/Phase4/Queued.json) had p95 heartbeat 9.70–9.75 ms. Median throughput was 91.9% of the original direct median and 99.5% of the current direct median. | Moderate. The slowest run retained 89.8% of the original median. Individual gaps reached 20.43 ms. |
| P-03, p95 <50 ms and median <1 s | [Five loaded command closes](benchmarks/Phase4/Close.json) took 205.7–227.4 ms, median 206.7 ms. Heartbeat p95 was 21.9–27.8 ms. | High for idle main-window views. Active devices, detached windows and slow storage remain outside this case. |
| P-05, warm medians <75 ms each | [Catalog at 100](benchmarks/Phase4/Catalog.json) gave 69.86 ms Open and 67.50 ms New, vs 227.07 and 181.44 ms. | Moderate. Five warm samples each. First Open was 159.41 ms and one warm Open took 75.10 ms. |

P-02 uses equal packet counts divided by elapsed time. The median wall time
rose from 10.438 s in Gui1–3 to 11.306 s direct and 11.363 s queued.
Direct callback p95 increased from 56.41 to 57.57 ms. Queueing reduced the
median first callback p95 to 8.69 ms. The timer measures event-loop service,
not physical display latency. Delivery here uses the shared scheduler without
transport I/O.

The [1,000-row control](benchmarks/Phase4/Short.json) used 117.5 MiB after
load. In the [session probe](benchmarks/Phase4/Sessions.json), opening 32
definitions took 302.5 ms vs 327.9 ms and closing took 116.2 ms vs 123.2 ms.
Saving took 10.43 ms vs 9.81 ms. Single samples provide weak evidence of a
timing change. All measured restart stages succeeded.

## Layout and allocation profiles

P-04 requires a 20% warm CPU reduction and allows up to 5% more CPU on
misses. [Three runs per scale](benchmarks/Phase4/Layout.json) repeated the
400 warm and 400 alternating scroll renders against the archived pre-PERF-47
control. All twelve PNG hashes matched their respective baseline. Each
original value is one process sample. Windows CPU accounting advances in
15.625 ms steps here, so small changes have low confidence.

| Scale | Warm CPU ms before → median | Warm change | Miss CPU ms before → median |
|---|---:|---:|---:|
| 100% | 156.25 → 78.13 | −50.0% | 265.63 → 203.13 |
| 125% | 1,171.88 → 1,109.38 | −5.3% | 1,281.25 → 1,250.00 |
| 150% | 1,359.38 → 1,265.63 | −6.9% | 1,453.13 → 1,406.25 |
| 200% | 1,328.13 → 1,359.38 | +2.4% | 1,515.63 → 1,500.00 |

The default scale met both targets. All miss medians improved. Higher scales
missed the warm target. At 200% the individual warm samples ranged from
1,328.13 to 1,375 ms. Repeat with finer CPU attribution before changing
high-DPI drawing.

The separate [default heap profile](benchmarks/Phase4/Heap.json) counted
259,767 busy blocks (65.97 MiB) before and 1,369,284 (199.59 MiB) after
loading 32 views. Of the 133.62 MiB increase, 88.02 MiB came from 65–256
byte blocks. This narrows the next allocation investigation to small live
objects. HeapWalk cannot identify their owners or measure allocation rates.
Total private commit after load was 254.4 MiB in that process.

## Processor regression probes

The [native CSV](benchmarks/Phase4/Native.csv) matched the original 205
rows on case, size, repeat, iterations and output counts. Across 41 groups,
the median change in median elapsed time was −6.5%. The largest slowdown was
5.4% on framer-dense at 4 KiB. Pattern-partial-growing at 4 KiB ran 53.7%
faster. These are five repeats within one process, with low confidence for
small differences.

[Codeflow](benchmarks/Phase4/Codeflow.json) and
[embedded controls](benchmarks/Phase4/Embedded.json) ran separately.
The [dispatch rerun](benchmarks/Phase4/Dispatch.json) contains three
rotated orders at 300 iterations and 48 unpaired medians plus six paired
controls. All workers joined before interpreter finalization. Threaded
16-byte one/two-node rates in packets/s were 4,952/5,052 native,
3,295/2,766 embedded and 1,986/1,237 separate process. Relative to the
[phase 3 measurements](benchmarks/Dispatch.json), the range ran from
−11.8% (direct native, two nodes, 64 B) to +6.2% (threaded embedded,
two nodes, 1 KiB). Repeat the native case before attributing a regression.
LF-01 remains unproven. No compatible batching variant was measured, so
neither its 20% gain nor cancellation parity can be inferred.

The [structure scan](benchmarks/Phase4/Structure.json) uses the original
source selection. Published JSON omits machine paths, diagnostic streams
and unrelated menu and button inventories.

## GPU and sustained load

The first hidden GPU run had no paints and was excluded. The replacement
[foreground workload](benchmarks/Phase4/GpuWorkload.json) had 200–223
paints per stream. The [18 samples](benchmarks/Phase4/Gpu.json) on an
RTX 3090 showed 5–45% system-wide GPU utilization, 1–7% memory-controller
utilization and 1,987–2,003 MiB in use. WDDM exposed no engine or memory
instances for this process. Desktop and unrelated workloads are included
in the adapter readings. There is no process-level GPU attribution.

The [90-second control](benchmarks/Phase4/ShortSoak.json) completed
156 blocks with 39,000 packets, zero paints and 10,000 history lines.
Private commit peaked at 27.10 MiB and fell to 19.16 MiB after close.
Each block contains 250 synthetic 4 KiB packets and two memory samples.
The hidden window excludes interactive painting.

The [15-minute journal](benchmarks/Phase4/Soak.jsonl) spans
900.018 active seconds in one process. It contains 1,532 consecutive
blocks (383,000 packets). History reached 10,000 rows at block 2 and stayed
there. Private commit then ranged from 26.89 to 27.36 MiB. The first and last
100 full-history blocks had median samples of 27.05 and 26.97 MiB.
The slowest turn was 18.28 ms in block 766. No paints occurred.

The duration was shortened during the run. The controller stopped the probe
after the first complete block at or beyond 900 seconds. The journal was
verified independently with summarize_journal. Its SHA-256 is
`4bdc98b4323fa3a1558b64763cfc5b1e3e72bb77d892f216566e5ceb57d64859`.
The stopped probe produced no shutdown measurement. The 90-second control
and five close runs cover shutdown separately. The interval provides no
evidence of day-long stability.
