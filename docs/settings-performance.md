# SET-40. Native settings latency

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
