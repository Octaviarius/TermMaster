# Native settings latency for SET-40 and SET-41

## Comparison

Compare dev 23cef85 and the [SET-40 runtime cache](configuration-service.md)
using the same [probe](../tools/benchmarks/ApplicationProfile/SettingsProfile.cpp)
from SET-40. Windows x64, MSVC 2022 Release /O2, Qt 6.12.0 windows platform,
100% scaling, 1100 × 760 dialogs. Both binaries ran with isolated data, a new
workspace and session, one disconnected synthetic COM999 terminal, and the
Serial, Console and Socket plugins from the corresponding build. No port was
opened. Plugin inventory and native fonts remain machine-dependent.

Six pairs of new processes alternated version order. Each process opened
Application, Workspace, Session and Terminal in that order four times.
The first Application open per process took **388.09 ms before and 421.89 ms
after** (medians of six, ranges 355–504 and 383–437 ms). This measures first
use within a process. OS caches were not flushed. The paired results vary in
direction. A reliable cache-related first-open regression is not established.

The table excludes the first cycle. Each reopening constructs a fresh dialog.
The first and second page passes cover text, serial, logging, shortcuts and
interface in Application, serial and text in Workspace and Session, display
and connection in Terminal. Search inserts each character of font and baud
with a paint between edits. Setting a complete query uses setText. No-results
replaces font with a nonmatching string. All 3552 records across both builds
passed checks on platform, step counts, widget counts and ordering.

Time in ms runs from action dispatch through return of the first Qt event
dispatch containing a settings-window paint. Handler time ends at synchronous
return. This includes Qt work and can include other pending events. It excludes
physical input, compositor presentation and monitor scanout. P95 uses linear
interpolation including endpoints. N is per build. Repetitions within one
process are correlated.

| Scope | Operation | N | Before p50 | After p50 | Before p95 | After p95 | After handler p50 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Application | Reopen | 18 | 223.97 | 220.16 | 285.86 | 239.16 | 190.63 |
| Application | First page visit | 90 | 7.77 | 7.70 | 9.36 | 9.25 | 1.90 |
| Application | Repeat visit | 90 | 7.28 | 7.07 | 9.05 | 8.90 | 1.51 |
| Application | One character | 144 | 3.08 | 3.09 | 4.69 | 4.81 | 0.44 |
| Application | Set font query | 18 | 4.28 | 4.18 | 4.66 | 5.12 | 1.81 |
| Application | Clear font | 18 | 5.27 | 5.29 | 6.20 | 5.94 | 1.23 |
| Application | Clear baud | 18 | 6.21 | 7.17 | 7.13 | 7.83 | 3.80 |
| Application | No results | 18 | 2.58 | 2.56 | 3.50 | 3.34 | 0.43 |
| Workspace | Reopen | 18 | 205.58 | 204.14 | 218.48 | 219.73 | 177.61 |
| Workspace | First page visit | 36 | 6.49 | 6.37 | 7.24 | 7.42 | 1.41 |
| Workspace | Repeat visit | 36 | 6.40 | 6.49 | 7.04 | 7.74 | 1.18 |
| Workspace | One character | 144 | 2.47 | 2.44 | 3.97 | 3.63 | 0.39 |
| Workspace | Set font query | 18 | 3.86 | 3.91 | 4.93 | 4.95 | 1.50 |
| Workspace | Clear font | 18 | 5.00 | 5.18 | 5.65 | 5.81 | 1.17 |
| Workspace | Clear baud | 18 | 5.84 | 6.59 | 6.58 | 7.45 | 3.58 |
| Workspace | No results | 18 | 2.71 | 2.53 | 3.35 | 2.78 | 0.39 |
| Session | Reopen | 18 | 198.74 | 193.00 | 212.21 | 216.33 | 172.11 |
| Session | First page visit | 36 | 6.21 | 5.81 | 7.51 | 7.64 | 1.31 |
| Session | Repeat visit | 36 | 6.10 | 6.26 | 7.15 | 7.37 | 1.08 |
| Session | One character | 144 | 2.47 | 2.45 | 3.24 | 3.51 | 0.39 |
| Session | Set font query | 18 | 3.68 | 3.68 | 4.27 | 4.58 | 1.30 |
| Session | Clear font | 18 | 5.11 | 5.06 | 5.97 | 5.89 | 1.20 |
| Session | Clear baud | 18 | 5.59 | 6.75 | 6.78 | 7.35 | 3.73 |
| Session | No results | 18 | 2.53 | 2.50 | 3.46 | 3.15 | 0.38 |
| Terminal | Reopen | 18 | 239.85 | 242.96 | 245.28 | 255.69 | 202.93 |
| Terminal | First page visit | 36 | 9.79 | 10.54 | 12.92 | 13.61 | 1.07 |
| Terminal | Repeat visit | 36 | 9.58 | 9.59 | 13.55 | 13.84 | 0.83 |
| Terminal | One character | 144 | 2.47 | 2.50 | 4.87 | 5.07 | 0.37 |
| Terminal | Set font query | 18 | 3.41 | 3.57 | 4.63 | 4.31 | 1.12 |
| Terminal | Clear font | 18 | 4.74 | 4.86 | 5.21 | 5.67 | 1.21 |
| Terminal | Clear baud | 18 | 10.40 | 26.79 | 25.28 | 28.25 | 20.18 |
| Terminal | No results | 18 | 2.51 | 2.50 | 3.08 | 2.81 | 0.38 |

Repeat opening changed by less than 3% in every scope. The first page pass
and typing remain fast compared with dialog construction. In Application the
median synchronous handler took 1.90 ms for a page switch and 0.44 ms for a
typed character. A long search debounce would add noticeable latency here.

## Cost attribution

Separate instrumented runs used three pairs of three cycles each. Reopen
medians below cover six samples per condition. Conditions alternate order.
Nested scopes are inclusive and cannot be summed. Diagnostic substitutions
existed only in the scratch build. They remove functionality to estimate
cost and are not proposed UI changes.

1. [FontFamilyEditor](../src/Core/src/Gui/Settings/SettingsWidgetRegistry.cpp)
   prepares all 290 installed families even for a hidden page. In the first
   Application open the fixed-pitch checks took 146.81 ms even though the
   filter accepted all fonts. Per-family size hints took 142.47 ms. On repeat
   opens the pitch checks dropped to 0.13 ms but 590 delegate size hints still
   cost 133.50 ms. The explicit width loop measures sample text in each font.
   Retaining only the configured item during refresh gave these results.

| Operation | Full selector ms | Configured item only ms |
| --- | ---: | ---: |
| Application first open | 405.46 | 107.12 |
| Application reopen | 227.72 | 88.47 |
| Workspace reopen | 212.05 | 69.10 |
| Session reopen | 205.68 | 67.86 |
| Terminal reopen | 254.78 | 115.15 |

2. [PortModel decoration](../src/SerialTerminal/src/Gui/Serial/PortSelector.cpp)
   requests a native standard icon for the unavailable configured port.
   In another paired experiment returning an empty icon only at that fallback
   reduced terminal port field initialization from 26.87 to 1.08 ms, terminal
   reopening from 238.25 to 190.71 ms, visiting Connection from 12.61 to
   6.42 ms and clearing baud from 27.15 to 10.27 ms. The contribution may
   differ with available hardware or other icon paths.
3. [Row visibility](../src/Core/src/Gui/Settings/SettingsFormWidget.cpp) was
   the main cost in slow clears. In a 26 ms clear, the two filter passes used
   18.95 ms. Each pass traverses a QHash and calls setRowVisible even for
   unchanged rows. A separate control with QT_HASH_SEED=0 and Terminal first
   (four pairs of three cycles) gave 9.06 vs 8.86 ms for clearing baud. The
   main comparison's 10.40 vs 26.79 ms gap did not persist. Order sensitivity
   is plausible. The control changed two factors and cannot isolate either.
4. [SettingsDialog](../src/App/src/Gui/Settings/SettingsDialog.cpp) eagerly
   creates 710 descendant widgets for Application, 501 for Workspace, 476 for
   Session and 479 for Terminal. Application builds seven forms. Repeated
   opening cost 173.20 ms inside form construction including the font selector,
   15.54 ms in editor factories, 5.35 ms for four schemas, 1.16 ms filtering
   pages and 0.42 ms reloading models. Terminal builds four forms for two
   navigation entries. Faster cached reads have little leverage on these costs.

## Recommended sequence

1. Defer font samples and popup sizing until needed. Avoid pitch queries for
   the all-fonts filter. Cache measurements by font, style and DPI, with
   invalidation for font database, style and screen changes. Verify missing
   families, clipping and popup latency.
2. Reuse native port icons per style and invalidate on style changes. Preserve
   unavailable-port indications. Recheck connection page and clear latency.
3. Apply visibility changes only to changed rows in stable layout order.
   Build search metadata once per schema or variant. Retest both hash modes.
4. Defer hidden forms and variants while preserving drafts, plugin leases,
   validation, Reset, conflict handling and Apply. Measure first visits as well
   as opening to detect shifted work.

## Reproduction

Enable TERMASTER_BUILD_APPLICATION_PROFILE and build the SettingsProfile target.
The comparison uses identical probe sources on both revisions. Pass absolute
paths to an isolated directory containing the three terminal plugins and to
a new output file. Use a fresh process for every sample pair.

```text
SettingsProfile.exe <plugins> <output.json> 4 0
```

The final argument rotates the first scope (0 Application, 3 Terminal).
For scope attribution use a disposable source copy. Run
`python tools/benchmarks/ApplicationProfile/Instrument.py apply <empty-backup> --settings`,
rebuild the target, run the probe, then run the same script with
`restore <backup>` and rebuild. Trace arrays contain calls, inclusive ms
and exclusive ms. Keep instrumented results separate from comparison timings.
The temporary font and icon omissions are excluded from the shipped probe.


## SET-41 stage measurements

Native Windows Release with the same isolated three-plugin fixture, one process
and three cycles per development checkpoint. Values are milliseconds. Cold is
the first Application open. A/W/S/T are median reopens by scope. Visit, return
and typing pool warm operations across scopes. Clear is Terminal clear-baud.
The last five columns are single additional operations through event draining
after the three cycles. Popup and font filtering therefore see a warm process.
These samples guide development. Use the paired run for acceptance.

| Stage | Cold | A | W | S | T | Visit | Return | Type | Clear | Popup | Mono | Apply | Console | Varint |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 446.66 | 223.76 | 210.12 | 192.83 | 237.71 | 6.65 | 6.73 | 2.45 | 26.68 | 15.30 | 6.80 | 258.03 | 15.27 | 1.57 |
| 1 | 103.31 | 87.02 | 69.03 | 50.35 | 109.44 | 6.46 | 6.55 | 2.69 | 11.06 | 18.62 | 178.75 | 14.25 | 14.63 | 1.95 |
| 2 | 104.70 | 72.32 | 56.49 | 54.43 | 54.71 | 7.01 | 7.46 | 2.58 | 8.48 | 23.78 | 212.28 | 15.91 | 18.70 | 5.04 |
| 3 | 80.21 | 60.04 | 50.97 | 47.41 | 39.17 | 6.59 | 6.96 | 2.51 | 8.04 | 18.81 | 192.29 | 13.62 | 18.30 | 1.90 |
| 4 | 82.00 | 65.85 | 53.30 | 45.48 | 37.20 | 6.82 | 6.71 | 2.53 | 6.13 | 19.19 | 191.16 | 12.87 | 14.51 | 1.72 |
| 5 | 52.70 | 35.32 | 36.12 | 33.76 | 34.65 | 11.21 | 7.39 | 2.48 | 5.48 | 22.64 | 101.76 | 6.57 | 13.77 | 1.59 |
| 6 | 54.25 | 34.65 | 35.26 | 37.40 | 31.51 | 11.25 | 7.11 | 2.52 | 5.57 | 27.33 | 116.71 | 6.61 | 14.48 | 2.55 |
| 7 | 59.21 | 39.59 | 42.29 | 42.13 | 42.69 | 11.13 | 7.91 | 2.50 | 10.86 | 25.32 | 121.19 | 5.75 | 13.80 | 2.48 |
| 7b | 46.94 | 27.44 | 29.30 | 31.30 | 25.83 | 10.71 | 6.52 | 2.55 | 10.31 | 14.49 | 176.12 | 5.38 | 14.54 | 2.30 |
| 7c | 44.98 | 59.01 | 31.77 | 35.13 | 28.22 | 10.64 | 6.16 | 2.38 | 10.14 | 24.69 | 177.68 | 5.44 | 13.76 | 2.30 |
| 7d | 51.92 | 32.91 | 34.69 | 33.67 | 36.36 | 12.06 | 7.40 | 2.16 | 1.97 | 20.97 | 188.76 | 6.56 | 19.13 | 3.00 |
| 7e | 50.33 | 32.49 | 36.61 | 33.96 | 30.14 | 10.62 | 6.47 | 2.50 | 1.61 | 19.77 | 176.43 | 5.29 | 13.52 | 2.20 |
| 8 | 50.20 | 33.01 | 35.66 | 33.89 | 31.61 | 10.33 | 6.65 | 2.47 | 1.68 | 24.80 | 174.90 | 5.60 | 13.33 | 2.48 |

Rows 7b and 7c cover preview and inventory reuse, then validation of
model-only logging drafts. Row 7d batches Qt layout changes while filtering.
Row 7e retains invalid numeric text across hide and focus events.
Row 8 uses the full paired candidate sample. The single-run outliers remain
in the table.

## SET-41 paired acceptance

See [operation counts, p50, p95, cold ranges and first-use timings](settings-gui-results.md).
The baseline executable and its three plugins were preserved at stage 0.
The candidate at ce22ad8 uses the same actions, page order, fixture and Windows
platform. The comparison used Qt 6.12.0, MSVC 2022 x64 Release, 100% scaling
and 1100 × 760 dialogs. Each pair alternated which revision ran first.
Each process executed four cycles with the same scope order. Reopens and
navigation exclude the first cycle. The probe at stage 0 predates deferred classification. For the candidate the
same filter action additionally waits for the family selector to be usable in
its settled measurement. Handler and first-paint boundaries are unchanged.
All 12 processes passed the probe.
Each revision contributed 1872 observations. No device was opened.

The table reports time through paint in ms. The speed ratio divides the
baseline median by the candidate median. The [specification](settings-gui-performance.md)
sets separate targets by scope.

| Operation | Baseline | Candidate | Ratio | Target | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| Application first open | 413.58 | 50.20 | 8.2× | < 100 | Met |
| Application reopen | 225.90 | 33.01 | 6.8× | < 50 | Met |
| Workspace reopen | 211.29 | 35.66 | 5.9× | < 70 | Met |
| Session reopen | 193.07 | 33.89 | 5.7× | < 70 | Met |
| Terminal reopen | 250.52 | 31.61 | 7.9× | < 70 | Met |
| Application visit | 7.51 | 10.50 | 0.7× | < 8 | Open |
| Workspace visit | 6.05 | 9.24 | 0.7× | < 8 | Open |
| Session visit | 6.34 | 9.44 | 0.7× | < 8 | Open |
| Terminal visit | 10.03 | 10.51 | 1.0× | < 8 | Open |
| Application return | 7.08 | 6.96 | 1.0× | < 8 | Met |
| Workspace return | 6.27 | 7.73 | 0.8× | < 8 | Met |
| Session return | 6.14 | 7.60 | 0.8× | < 8 | Met |
| Terminal return | 9.71 | 5.93 | 1.6× | < 8 | Met |
| Application typing | 3.01 | 2.87 | 1.0× | < 3 | Met |
| Workspace typing | 2.52 | 2.45 | 1.0× | < 3 | Met |
| Session typing | 2.49 | 2.38 | 1.0× | < 3 | Met |
| Terminal typing | 2.54 | 2.45 | 1.0× | < 3 | Met |
| Application clear font | 5.28 | 4.75 | 1.1× | < 8 | Met |
| Workspace clear font | 5.11 | 4.71 | 1.1× | < 8 | Met |
| Session clear font | 5.14 | 4.64 | 1.1× | < 8 | Met |
| Terminal clear font | 4.97 | 4.52 | 1.1× | < 8 | Met |
| Application clear baud | 6.17 | 1.81 | 3.4× | < 8 | Met |
| Workspace clear baud | 5.89 | 1.77 | 3.3× | < 8 | Met |
| Session clear baud | 5.87 | 1.75 | 3.4× | < 8 | Met |
| Terminal clear baud | 11.22 | 1.68 | 6.7× | < 8 | Met |

### First-use costs and remaining work

- **First page visits** remain expensive. Opening text settings from Application
  took 7.51 → 15.24 ms, and opening Display from
  Terminal took 6.75 → 14.36 ms. Finding a field on an
  unvisited page took 6.76 → 14.32 ms. The first pass now
  includes editor construction. Across scopes the first pass took
  6.73 → 10.33 ms and the return pass took 6.72 → 6.65 ms.
- **Search and return tails** include page changes. In Terminal, entering
  `fo` after `f` took 4.86 → 6.44 ms through paint, while the handler fell
  from 1.26 to 0.98 ms. This step accounts for much of the typing p95
  increase from 4.89 to 6.48 ms. On the second pass, returning to Text
  and screen in Workspace and Session took 8.22 and 8.35 ms respectively
  despite handlers of 1.16 and 1.05 ms. Scope medians mask these individual
  slow returns. The additional time is in event dispatch and painting.
- **Font filtering** now classifies all families on the first pitch request. Its handler took 4.45 ms,
  with 6.58 → 174.90 ms to the complete list.
  Subsequent proportional and all-font changes took
  165.25 → 0.90 ms and 123.85 → 0.77 ms. The first popup settled in
  21.70 → 24.80 ms.
- **Variants** retain separate drafts. First Socket activation settled in
  5.55 → 9.22 ms, returning to Serial
  in 7.94 → 3.82 ms. The first varint
  branch took 1.63 → 2.48 ms.
- **Apply** settled in 261.07 → 5.60 ms. Application
  close took 33.28 → 32.81 ms and Terminal Cancel
  took 29.51 → 26.98 ms. Every measured dialog
  was destroyed before the next iteration.

### Diagnostic run

One additional three-cycle process at 7d used the scope timers from
[Instrument.py](../tools/benchmarks/ApplicationProfile/Instrument.py). Timings
below are illustrative inclusive costs. They overlap and are excluded from
the paired results.

- Four descriptors compiled in the measured operations. No editor factory ran
  on any second page pass. Each opening created one model and one form.
  The first varint switch created one editor and the return created none.
- On the second Application cycle, opening Text and screen spent 8.12 ms
  materializing the page. The form took 7.95 ms, including 5.58 ms to build
  15 rows and 3.34 ms in 16 factories including the preview. Reload took
  0.15 ms and validation 0.04 ms. The display page of Terminal spent 8.29 ms
  materializing. Keyboard shortcuts took 2.95 ms to materialize inside an
  8.9 ms selection handler. Layout and showing the page remain material costs.
- The profile recorded 53 font size hints but only two selected-family
  measurements. The first popup issued one inventory request and three size
  hints. Pitch classification made 290 Qt calls in 34 slices. No opening
  requested classification. The full sequence contained 51 preview renders.
  Editing and resetting the font size each produced one validation, one preview
  render and zero row changes.
- The serial plugin recorded 156 decoration requests, two standard icon
  lookups and 13 refresh calls. In the previous diagnostic run, clearing
  Terminal baud showed seven rows in 6.77 ms. Batching layout invalidations
  reduced the same seven-row filter pass to 0.09 ms. With QT_HASH_SEED=0
  and unchanged scope order the uninstrumented four-cycle control measured
  1.57 ms to clear baud in Terminal, compared with 1.68 ms across the paired
  candidate runs.

### Correctness and visual checks

The full Release build passed all 73 configured CTest targets. A separate
Debug build passed 14 affected targets covering settings, schema, forms,
App, workspace, session, terminal plugins, serial inventory, socket settings,
Lineflow and processor properties and families. Individual QtTest skips
covered opt-in fixtures, independent SDK or interoperability probes and
symlink cases unavailable on this host. No physical device or external
endpoint acceptance was attempted.

Native Windows capture runs at Qt scale factors 1, 1.25, 1.5 and 2 exercised
navigation, filtered serial visibility, terminal type changes, shortcuts,
font samples, selection contrast, reset controls and the rich preview.
The current tree includes pages added since the historical references.
The font popup width also follows the new bounded estimate. All 32 captures
matched byte for byte before and after the numeric draft correction.
The tests also checked keyboard opening, font database invalidation, retained
invalid text after filtering, hidden-branch search and repeated dialog teardown.
These checks used software scale overrides on one desktop. They do not measure
physical monitor transitions or establish process-wide heap leak freedom.

Acceptance remains open for first visits. The next measurement should separate
control creation, layout activation and first paint on Text and screen,
Keyboard shortcuts and Serial. Further font work should measure time until
the full filtered list is usable, including the cold Qt font queries.

## SET-41 follow-up

Stage checks use the same native Release fixture as above. The initial comparison
is one process per revision against b7aad67. Single runs are diagnostic only.

### Font classification

The first pitch filter settled in 170.36 → 6.85 ms on this 290-family host.
The Windows MSVC build reads shared DirectWrite metadata for consistent family
and Win32 alias names. Unresolved names and mixed pitches use sliced Qt queries,
as do other platforms. The registry discards both sources on font database
changes. The All filter still avoids classification. A native Qt test compared
both lists in full, including order and retention of the selected family.
The offscreen form suite and focused App tests passed. Other font collections
may have different metadata and fallback costs.

### Inherited fields

Rows reserve the action width with a spacer until the first override, then
retain the same button on reset. A three-cycle check measured first-pass
navigation at 9.55 ms and returns at 6.07 ms. The Application text page
handler fell from 10.58 to 8.09 ms compared with the initial diagnostic.
Focused App checks, the form suite and native tests covered button creation,
keyboard traversal, geometry before and after the edit, style and font changes,
visibility and repeated reset.

### Shortcut table

A three-cycle check measured the first keyboard shortcuts visit at 7.66 ms
(4.11 ms handler), down from 14.58 ms (8.61 ms handler). The return took
5.99 ms. The table reuses native column widths until proxy rows, data, font,
style, language or scale change. Assignment changes update the shortcut column
without sorting the command IDs again. The App fixture checked resizing on
filter and font changes, editing and persistence. The form suite passed.

### Returning to visited forms

Native paint tracing showed two full passes over the groups on returning to
Text and screen. The scroll area and content no longer request independent
opaque repaints. The content fills the exposed region using the same palette
brush because the Windows frame would otherwise leave a white background.
The three-cycle check measured 4.37 ms for returns and 8.68 ms for the first
pass. The form suite and focused App checks passed. The 100% Appearance,
Serial, Socket, Reset and Shortcuts images matched the previous captures.

### Static preview

The blink timer repainted an idle preview twice in 1.15 seconds even with a
hidden cursor and static text. The same fixture now records zero idle paints
and resumes periodic paints for blinking text. Focused visible cursors still
request updates. The terminal display, form and focused App checks passed.
The native three-cycle run measured 7.69 ms for first-pass navigation,
4.43 ms for returns and 2.50 ms for typing.

### Cold DirectWrite outlier

The first paired run found a 94.62 ms synchronous DirectWrite outlier. A
single registry-owned worker now builds only the native pitch map. All Qt
font and widget access remains on the GUI thread. Database changes disconnect
stale results and clear queued inventory requests. Worker shutdown drains
before catalog destruction. The next check measured a 0.24 ms handler and
19.82 ms to a usable filtered list. The native and offscreen tests exercise
closing an editor during classification, database invalidation, rapid filter
changes and both complete lists. Focused App tests also passed.

### Form messages

Clean forms allocate the empty state and validation summary only on first use.
Full-width controls receive their accessible names without temporary labels.
The form suite checks empty-state creation, visibility and clearing. Focused
App checks passed. Two three-cycle runs measured 7.98 and 9.38 ms for first
navigation and 4.70 and 4.55 ms for returns. This reduces object counts, with
no isolated timing gain established by these runs.

### Group frames

Windows 11 native frame and title painting cost about 1 ms per pass over the
text groups in the event trace. Plain groups reuse the native pixels through
the bounded Qt pixmap cache at integral scale, with a 2 MiB entry ceiling.
The key includes geometry, scale, DPI, palette, font, visual state, direction
and title. Fractional scale and unsupported cases use standard Qt painting.
No field content enters the cache. First-pass and return medians were 8.27
and 3.65 ms. The focused App and form tests passed. Native captures at four
scales matched the previous text, shortcuts, serial and socket pages.

### Frame cache budget

The first comparison with a 2 MiB limit measured 8.72 ms on Application
visits and 3.14 ms for typing there. Large frames competed with the smaller
reusable groups in Qt's shared cache. The entry ceiling is now 1 MiB.
Larger groups use normal native painting. A three-cycle run measured 7.77 ms
for first navigation, 3.63 ms for returns and 2.40 ms for typing. Focused
App checks and the form suite passed.

### Follow-up acceptance

The final comparison used b7aad67 and 64edb7b with the same Qt 6.12.0 MSVC
x64 Release kit, native Windows 11 style, 100% scale, 1100 × 760 dialogs,
290 system families and disconnected fixtures. Six pairs alternated execution
order, four cycles per process. Each revision produced 1,872 observations.
All probes passed the same functional checks with matching action sequences,
dimensions and scale. The table gives p50 through paint in milliseconds.
The [full report](settings-gui-follow-up.md) includes sample counts, p95,
handler, first paint and completion. First-pass timings include the step
back to the initial page. Return timings cover the second pass.

| Scope | Operation | Before | After | Goal | Result |
| --- | --- | ---: | ---: | ---: | --- |
| Application | Cold open | 50.57 | 54.88 | < 100 | Met |
| Application | Reopen | 34.62 | 32.98 | < 50 | Met |
| Workspace | Reopen | 35.94 | 34.46 | < 70 | Met |
| Session | Reopen | 35.61 | 32.65 | < 70 | Met |
| Terminal | Reopen | 33.17 | 31.39 | < 70 | Met |
| Application | Visit | 11.30 | 8.64 | < 8 | Open |
| Workspace | Visit | 9.09 | 7.32 | < 8 | Met |
| Session | Visit | 9.25 | 6.70 | < 8 | Met |
| Terminal | Visit | 10.04 | 7.67 | < 8 | Met |
| Application | Return | 7.07 | 4.43 | < 8 | Met |
| Workspace | Return | 7.38 | 3.90 | < 8 | Met |
| Session | Return | 7.17 | 3.75 | < 8 | Met |
| Terminal | Return | 6.09 | 3.75 | < 8 | Met |
| Application | Typing | 2.98 | 2.79 | < 3 | Met |
| Workspace | Typing | 2.43 | 2.38 | < 3 | Met |
| Session | Typing | 2.48 | 2.42 | < 3 | Met |
| Terminal | Typing | 2.46 | 2.29 | < 3 | Met |
| Application | Clear font | 4.77 | 4.23 | < 8 | Met |
| Workspace | Clear font | 4.83 | 4.36 | < 8 | Met |
| Session | Clear font | 4.61 | 4.26 | < 8 | Met |
| Terminal | Clear font | 4.64 | 3.96 | < 8 | Met |
| Application | Clear baud | 1.78 | 1.77 | < 8 | Met |
| Workspace | Clear baud | 1.80 | 1.86 | < 8 | Met |
| Session | Clear baud | 1.72 | 1.71 | < 8 | Met |
| Terminal | Clear baud | 1.62 | 1.72 | < 8 | Met |

Across scopes the first pass changed from 10.56 to 8.57 ms, the second from
6.80 to 4.07 ms and typing from 2.53 to 2.44 ms. The first font filter
returned from its handler in 0.25 ms and settled in 11.47 ms (p95 19.56),
down from 139.42 ms (p95 160.07). Initial popup completion changed from
23.05 to 22.60 ms. Native metadata lookup still depends on system font
availability. The earlier asynchronous trial saw a 112 ms completion outlier
with a responsive handler. A separate inventory or hardware may differ.

**24 of 25 targets met.** Acceptance remains open for first-pass Application
navigation at 8.64 ms. The first Text and screen visit still costs 12.24 ms
with 7.89 ms in its handler. Connection takes 9.13 ms, Logging 8.03 ms,
Keyboard shortcuts 7.86 ms and the return to Interface 7.68 ms. These
individual medians do not determine the median of the pooled observations.
No unvisited page is prepared in the background. The first Application open
also rose by 4.31 ms, with overlapping cold ranges and six observations per
revision. The first override creates its button during editing, with edit
completion rising from 3.98 to 4.40 ms. Apply completion stayed near 5.5 ms.

The largest remaining first-use operations include the display preview and
initial Console form (13.30 ms settled). The first Terminal display visit
fell from 14.64 to 11.55 ms. The Terminal scope meets its aggregate target
because the return to Connection is cheaper. No widget pool was introduced.

### Follow-up verification

The Release build passed all 73 configured CTest targets on rerun. In Debug,
14 affected targets passed on the first run, including App and TerminalDisplay.
LineflowEditorTests passed after updating its two tests that required a hidden
button before the first override. Both configurations now verify reset height,
editor geometry and button identity on checksum branch changes. These were
test-only changes after the paired run. Opt-in hardware and external network
acceptance were excluded.

Native App captures at 100%, 125%, 150% and 200% matched 28 of 32 previous
images byte for byte. The four Console captures differed only in vertical
scrollbar thumbs (40, 88, 82 and 46 pixels respectively). Field positions,
text and preview pixels matched. The comparison used software scale factors
on one Windows desktop. Native form tests also verified keyboard traversal,
font inventory invalidation and inherited control geometry.

## PERF-52 registered settings

Windows 11 x64, MSVC 2022 Release, Qt 6.12 Windows, scale 1, 1100 × 760.
Run SettingsProfile with the [SET-42 fixture](settings-baseline.md#navigation-measurements).
Alternate bundled and extended processes, reversing the order on odd
offsets. Use offsets 0 through 3 with four cycles and --navigation-only.
The extended folder also contains MonitoringPlugin.dll. Only those runs
set TERMASTER_PROFILE_MONITOR=1. The probe checks the Monitoring page in
Workspace and Terminal and its absence elsewhere. All 1,184 original
operations per configuration matched by scope, round and action. The prior
SET-42 sample is historical. The two current configurations are paired.

Display and terminal select Font & Colors, serial and connection select
Serial Port, appearance selects Toolbars, and logging and shortcuts retain
their own pages. Split pages change the amount of work. First open means
round zero per process. Page and repeat are separate passes per window.
Times are milliseconds through the first paint. Each latency cell gives
median / nearest-rank p95. Split cells give median synchronous handler +
median remainder through paint. Those two medians need not sum to the
median total. Samples within each process are correlated.

| Window | Operation | N each | SET-42 | Bundled | Split | Monitoring | Split |
| --- | --- | ---: | --- | --- | --- | --- | --- |
| Application | First | 4 | 36.19 / 48.47 | 31.96 / 43.62 | 22.08 + 10.24 | 30.48 / 40.66 | 21.13 + 9.42 |
| Application | Reopen | 12 | 32.12 / 38.00 | 28.22 / 32.90 | 21.27 + 7.69 | 28.22 / 31.84 | 21.15 + 7.33 |
| Application | Page | 80 | 9.04 / 13.26 | 6.37 / 8.63 | 3.09 + 3.42 | 6.50 / 8.10 | 3.14 + 3.39 |
| Application | Repeat | 80 | 4.56 / 5.85 | 2.98 / 4.47 | 0.29 + 2.64 | 2.98 / 4.34 | 0.29 + 2.67 |
| Application | Type | 128 | 2.55 / 4.25 | 2.01 / 3.51 | 0.34 + 1.63 | 1.92 / 3.49 | 0.35 + 1.57 |
| Application | Clear font | 16 | 4.15 / 4.72 | 2.03 / 3.57 | 0.26 + 1.78 | 2.16 / 3.84 | 0.25 + 1.91 |
| Application | Clear baud | 16 | 1.74 / 2.30 | 3.62 / 5.83 | 0.34 + 3.29 | 3.64 / 7.79 | 0.34 + 3.23 |
| Application | Paste font | 16 | 3.52 / 4.02 | 2.98 / 4.32 | 0.52 + 2.40 | 3.00 / 4.11 | 0.51 + 2.47 |
| Application | No matches | 16 | 1.08 / 1.54 | 1.01 / 2.95 | 0.31 + 0.68 | 0.94 / 1.35 | 0.29 + 0.63 |
| Workspace | First | 4 | 33.00 / 49.90 | 29.53 / 43.98 | 20.92 + 8.61 | 29.48 / 53.58 | 21.63 + 8.20 |
| Workspace | Reopen | 12 | 30.86 / 39.29 | 28.55 / 36.47 | 21.25 + 7.99 | 29.61 / 44.23 | 21.74 + 7.62 |
| Workspace | Page | 32 | 7.36 / 10.24 | 6.23 / 8.91 | 2.13 + 3.34 | 5.87 / 10.09 | 2.08 + 3.50 |
| Workspace | Repeat | 32 | 3.85 / 4.80 | 3.20 / 4.00 | 0.26 + 2.94 | 3.15 / 5.35 | 0.25 + 2.88 |
| Workspace | Type | 128 | 1.48 / 4.01 | 1.21 / 3.25 | 0.27 + 0.91 | 1.25 / 3.21 | 0.29 + 0.95 |
| Workspace | Clear font | 16 | 4.32 / 5.04 | 1.70 / 2.23 | 0.23 + 1.46 | 1.88 / 3.18 | 0.24 + 1.65 |
| Workspace | Clear baud | 16 | 1.69 / 2.63 | 3.69 / 4.52 | 0.38 + 3.34 | 4.00 / 4.39 | 0.37 + 3.63 |
| Workspace | Paste font | 16 | 3.45 / 4.34 | 2.92 / 5.14 | 0.49 + 2.41 | 3.00 / 4.29 | 0.52 + 2.47 |
| Workspace | No matches | 16 | 1.00 / 1.58 | 1.01 / 3.57 | 0.27 + 0.69 | 1.04 / 1.55 | 0.30 + 0.72 |
| Session | First | 4 | 32.44 / 47.34 | 29.74 / 44.53 | 21.72 + 8.18 | 34.91 / 44.62 | 25.66 + 9.00 |
| Session | Reopen | 12 | 31.51 / 38.55 | 28.78 / 38.06 | 21.64 + 7.46 | 29.32 / 31.09 | 21.95 + 7.30 |
| Session | Page | 32 | 7.37 / 10.28 | 5.20 / 7.09 | 1.77 + 2.54 | 4.42 / 7.51 | 1.85 + 2.61 |
| Session | Repeat | 32 | 3.73 / 4.42 | 2.47 / 4.02 | 0.23 + 2.23 | 2.48 / 3.00 | 0.24 + 2.22 |
| Session | Type | 128 | 1.44 / 3.86 | 1.19 / 2.58 | 0.28 + 0.91 | 1.14 / 2.87 | 0.28 + 0.89 |
| Session | Clear font | 16 | 4.14 / 4.93 | 1.49 / 3.00 | 0.23 + 1.25 | 1.43 / 1.61 | 0.22 + 1.19 |
| Session | Clear baud | 16 | 1.55 / 2.07 | 3.13 / 3.60 | 0.34 + 2.79 | 3.15 / 4.12 | 0.33 + 2.80 |
| Session | Paste font | 16 | 3.23 / 3.85 | 2.88 / 4.27 | 0.48 + 2.39 | 3.05 / 5.00 | 0.50 + 2.54 |
| Session | No matches | 16 | 0.94 / 1.64 | 0.92 / 3.10 | 0.26 + 0.66 | 1.07 / 1.95 | 0.29 + 0.77 |
| Terminal | First | 4 | 38.00 / 50.98 | 35.04 / 46.09 | 24.80 + 10.31 | 37.95 / 46.72 | 27.41 + 11.11 |
| Terminal | Reopen | 12 | 30.12 / 35.98 | 29.35 / 46.94 | 20.80 + 8.44 | 29.64 / 46.04 | 20.64 + 9.10 |
| Terminal | Page | 32 | 11.34 / 15.06 | 5.58 / 9.55 | 1.64 + 4.05 | 5.71 / 11.82 | 1.56 + 3.97 |
| Terminal | Repeat | 32 | 3.81 / 4.29 | 2.81 / 3.89 | 0.28 + 2.54 | 2.86 / 3.85 | 0.28 + 2.62 |
| Terminal | Type | 128 | 2.01 / 4.21 | 1.86 / 3.23 | 0.31 + 1.49 | 1.78 / 3.16 | 0.30 + 1.44 |
| Terminal | Clear font | 16 | 3.89 / 4.61 | 1.64 / 2.09 | 0.28 + 1.35 | 1.58 / 2.06 | 0.25 + 1.31 |
| Terminal | Clear baud | 16 | 1.55 / 2.13 | 4.58 / 5.83 | 0.74 + 3.73 | 4.75 / 5.85 | 0.84 + 4.00 |
| Terminal | Paste font | 16 | 2.95 / 3.54 | 3.04 / 5.06 | 0.53 + 2.53 | 2.97 / 3.51 | 0.54 + 2.43 |
| Terminal | No matches | 16 | 1.16 / 1.92 | 0.95 / 3.14 | 0.28 + 0.67 | 0.96 / 3.81 | 0.27 + 0.66 |

Across the four offsets, first Application open ranged from 29.84 to
43.62 ms bundled and 29.26 to 40.66 ms with Monitoring. The slowest
initial page steps were 13.61 ms for Logging and 15.82 ms for Terminal
Font & Colors in the bundled runs. With Monitoring they were 9.31 and
14.60 ms for Application and Terminal Font & Colors. Some page p95 values
exceed 8 ms. The acceptance target is per-scope median latency.

### Additional operations

After the original navigation sequence the probe clears search and
visits Screen and Input in every scope, Lineflow in Terminal and
Monitoring where applicable. These operations are excluded from the
original page samples. Each cell covers 16 visits.

| Window | Page | Bundled first | Bundled repeat | Monitoring first | Monitoring repeat |
| --- | --- | --- | --- | --- | --- |
| Application | terminal.input | 3.26 / 3.65 | 1.78 / 3.08 | 2.98 / 3.79 | 1.71 / 2.63 |
| Application | terminal.screen | 3.95 / 5.17 | 1.83 / 2.80 | 3.81 / 5.09 | 1.75 / 3.57 |
| Workspace | acme.monitor.capture | — | — | 1.96 / 2.66 | 1.34 / 2.25 |
| Workspace | terminal.input | 2.98 / 3.79 | 1.64 / 2.33 | 3.12 / 12.77 | 1.68 / 2.27 |
| Workspace | terminal.screen | 3.71 / 4.59 | 1.74 / 3.32 | 3.72 / 5.02 | 1.76 / 3.96 |
| Session | terminal.input | 3.16 / 3.94 | 1.62 / 1.88 | 3.09 / 4.06 | 1.70 / 2.81 |
| Session | terminal.screen | 3.83 / 8.64 | 1.67 / 2.56 | 3.87 / 4.86 | 1.75 / 2.08 |
| Terminal | acme.monitor.capture | — | — | 2.00 / 2.77 | 1.29 / 3.14 |
| Terminal | processing.lineflow | 4.49 / 5.86 | 1.38 / 1.56 | 4.36 / 4.90 | 1.34 / 3.01 |
| Terminal | terminal.input | 3.03 / 4.30 | 1.74 / 4.52 | 3.11 / 3.86 | 1.71 / 2.42 |
| Terminal | terminal.screen | 3.55 / 4.21 | 1.73 / 2.41 | 3.53 / 5.03 | 1.83 / 2.95 |

A separate bundled process ran one full cycle at offset zero. The probe
now waits for a visible popup paint instead of counting an earlier dialog
paint during the native animation. The SET-42 popup had no usable sample.
The following single observations are diagnostic only. Settled time also
includes queued event delivery and completion of asynchronous font filtering.

| Operation | Handler | Total | Settled |
| --- | ---: | ---: | ---: |
| unvisited | 2.93 | 6.47 | 6.63 |
| firstPopup | 15.20 | 174.00 | 179.51 |
| secondPopup | 5.57 | 162.09 | 168.39 |
| filter1 | 0.99 | 1.40 | 7.58 |
| filter2 | 0.47 | 0.86 | 0.88 |
| filter0 | 0.36 | 0.73 | 0.84 |
| edit | 1.06 | 4.63 | 5.02 |
| reset | 0.65 | 3.18 | 3.31 |
| apply | 2.21 | 4.52 | 5.07 |
| close | 7.58 | 7.58 | 13.59 |
| variant/console | 5.94 | 8.65 | 9.35 |
| variant/socket | 1.02 | 2.70 | 2.76 |
| variant/serial | 0.88 | 2.49 | 2.55 |
| cancel | 4.52 | 4.52 | 7.97 |
| branch/varint | 0.95 | 2.23 | 2.59 |
| branch/fixed | 0.22 | 1.14 | 2.16 |

### SET-41 target check

Six additional pairs used four complete cycles per process, offset zero,
with bundled and Monitoring order reversed on odd runs. The first
Application open is cold within each process. The operating system caches
remain warm. Compare the 25 [targets](settings-gui-performance.md#8-acceptance-and-reporting)
by scope, including the return to the initial page on each pass.

| Window | Operation | N each | Goal p50 | Bundled p50 / p95 | Monitoring p50 / p95 |
| --- | --- | ---: | ---: | --- | --- |
| Application | First | 6 | < 100 | 44.31 / 44.81 | 46.31 / 50.52 |
| Application | Reopen | 18 | < 50 | 29.28 / 32.05 | 29.12 / 31.70 |
| Application | Page | 120 | < 8 | 6.55 / 9.19 | 6.55 / 8.75 |
| Application | Repeat | 120 | < 8 | 3.00 / 4.86 | 3.08 / 4.50 |
| Application | Type | 192 | < 3 | 2.05 / 3.79 | 2.14 / 3.37 |
| Application | Clear font | 24 | < 8 | 1.94 / 2.36 | 1.89 / 2.39 |
| Application | Clear baud | 24 | < 8 | 3.60 / 4.35 | 3.72 / 4.72 |
| Workspace | Reopen | 18 | < 70 | 29.88 / 33.52 | 29.69 / 32.57 |
| Workspace | Page | 48 | < 8 | 5.50 / 8.83 | 5.36 / 8.44 |
| Workspace | Repeat | 48 | < 8 | 3.12 / 4.33 | 3.26 / 3.95 |
| Workspace | Type | 192 | < 3 | 1.18 / 3.23 | 1.12 / 3.19 |
| Workspace | Clear font | 24 | < 8 | 1.71 / 2.87 | 1.89 / 2.34 |
| Workspace | Clear baud | 24 | < 8 | 3.60 / 4.37 | 3.90 / 4.29 |
| Session | Reopen | 18 | < 70 | 29.23 / 42.15 | 29.07 / 41.39 |
| Session | Page | 48 | < 8 | 4.89 / 7.40 | 4.65 / 7.47 |
| Session | Repeat | 48 | < 8 | 2.54 / 3.59 | 2.66 / 3.46 |
| Session | Type | 192 | < 3 | 1.12 / 2.88 | 1.17 / 2.53 |
| Session | Clear font | 24 | < 8 | 1.39 / 1.89 | 1.44 / 2.34 |
| Session | Clear baud | 24 | < 8 | 3.18 / 3.83 | 3.33 / 4.65 |
| Terminal | Reopen | 18 | < 70 | 31.80 / 40.24 | 33.74 / 40.71 |
| Terminal | Page | 48 | < 8 | 6.18 / 10.84 | 6.94 / 12.41 |
| Terminal | Repeat | 48 | < 8 | 2.89 / 3.71 | 3.01 / 4.10 |
| Terminal | Type | 192 | < 3 | 1.86 / 3.41 | 1.78 / 3.32 |
| Terminal | Clear font | 24 | < 8 | 1.58 / 1.95 | 1.58 / 2.25 |
| Terminal | Clear baud | 24 | < 8 | 4.25 / 5.60 | 4.61 / 5.36 |

| Full probe | Bundled p50 / p95 | Monitoring p50 / p95 | Bundled settled p50 | Monitoring settled p50 |
| --- | --- | --- | ---: | ---: |
| unvisited | 6.61 / 7.27 | 6.47 / 7.58 | 6.82 | 6.64 |
| firstPopup | 173.86 / 175.05 | 172.82 / 175.44 | 179.38 | 177.71 |
| secondPopup | 162.55 / 164.26 | 164.06 / 165.03 | 167.74 | 168.31 |
| filter1 | 1.59 / 1.73 | 1.64 / 2.96 | 9.66 | 8.82 |
| filter2 | 0.91 / 1.05 | 0.94 / 1.41 | 0.97 | 0.97 |
| filter0 | 0.81 / 0.97 | 0.81 / 0.95 | 0.83 | 0.85 |
| edit | 3.91 / 4.28 | 3.95 / 4.44 | 4.03 | 4.05 |
| reset | 2.00 / 2.35 | 2.25 / 2.47 | 2.19 | 2.41 |
| apply | 5.21 / 5.43 | 4.81 / 4.99 | 5.78 | 5.46 |
| close | 5.60 / 6.90 | 5.65 / 6.78 | 11.40 | 11.82 |
| variant/console | 8.69 / 9.77 | 7.83 / 9.15 | 9.01 | 7.95 |
| variant/socket | 2.50 / 4.03 | 2.78 / 3.19 | 2.56 | 2.87 |
| variant/serial | 2.77 / 2.95 | 3.28 / 3.83 | 2.85 | 3.36 |
| cancel | 5.25 / 6.28 | 5.55 / 7.24 | 8.28 | 8.80 |
| branch/varint | 2.17 / 2.60 | 1.94 / 3.22 | 2.83 | 2.40 |
| branch/fixed | 0.98 / 1.47 | 1.08 / 1.24 | 2.17 | 2.26 |

The 25 scoped median targets passed in both configurations. First
Application open ranged from 42.86 to 44.81 ms bundled and 43.26 to
50.52 ms with Monitoring. The prior 8.64 ms Application page result fell
to 6.55 ms in both configurations. The table compares corresponding
actions on the new split pages. It cannot isolate the effect of any
single optimization. Native combo animation is included in popup timing.

### Regression checks

The configured Release suite passed 75 of 75 targets. Affected Debug
tests passed 27 of 27, including application integration, registered
settings, schemas, form controls, transport plugins, console lifecycle,
processor properties and Lineflow. Debug used the Qt kit platform plugin
directory. Individual QtTest skips numbered 16 in Release and 13 in Debug.
These included opt-in screenshots, native drag, desktop launch, large
catalog timing, an independent SDK consumer and unavailable symlink
creation. Debug also lacked the optional disabled-plugin help fixture.
The desktop helper ran separately on Windows. See the [native layout
checks](settings-layout.md#dialog-integration) and [interactive console
checks](local-console.md#interactive-windows-verification). No serial
hardware or external endpoint was used.
