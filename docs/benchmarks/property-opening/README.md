# Property-opening and folding acceptance

FLOW-38 checks the Windows desktop GUI while repeatedly opening processing
properties and folding individual sections. These records use Qt 6.12.0 /
MSVC2022 x64 Release and isolated copies of `G:/TMP/Tmaster`. Every run records
`sourceUnchanged: true`; the seven source fixture files were not edited.

Only the explicitly authorized physical COM3 device was restored connected.
Connection-stage checks succeeded. All other transports were disconnected, and
the probe sent no test packets or commands. This is GUI responsiveness acceptance,
not real-device data-delivery or throughput acceptance.

## Reproduced baseline

Both [device-fold-before](device-fold-before/Runs.json) and
[stack-before](stack-before/Runs.json) timed out, with watchdog limits of 30 and
20 seconds respectively. The first COM3 tab stalled during repeated folding at
480/600-pixel widths. The scenario individually folds Device, delivers the
intermediate paint with other groups visible, then unfolds it. A collapse-all
followed immediately by expand-all without painting the intermediate state did
not represent this reproduction. Window widths cycle through 1000, 600, 480 and
1200 pixels.

External CDB watchdog captures placed the GUI thread in Windows UI Automation
structure-change delivery: `qwindows`, `UIAutomationCore`,
`UiaRaiseStructureChangedEvent` and COM callbacks appeared on the stack. Private
scratch retains debugger logs. These captures support an accessibility-related
failure path; they do not prove an accessible-parent cycle or identify an exact
Qt internal defect.

## Flat-table result

The property view now uses a real flat `QTableWidget`. A private presentation
helper preserves logical section ancestry, nested expansion, conditional field
activity and stable editor instances without exposing a hidden tree topology.
Neutral full-width headers and slash captions remain. Editor deletion stays
synchronous before draft-model release, and standard Qt accessibility is enabled.

| Record set | Copies | Operations per copy | Process wall time, seconds | Result |
| --- | ---: | ---: | --- | --- |
| [table-after](table-after/Runs.json) | 3 | 72 | 10.00, 5.47, 3.73 | Normal exit; 216 operations completed |
| [accessible200-after](accessible200-after/Runs.json) | 3 | 72 | 8.61, 9.63, 6.12 | Normal exit; 216 operations completed; zero failed measurements |

Each copy exercises six restored terminals for twelve passes, for 432 completed
terminal property operations in total. The second set forces Qt accessibility
active at 200% scale and traverses the native accessible table. Process wall time
includes startup and teardown; it is not a per-operation latency measurement.
The small samples establish completion of this bounded scenario and do not
establish a general performance guarantee.

Release AppTests, LineflowEditorTests, TerminalProcessingTests,
InlinePythonCodeTests, CodeflowAppTests and CodeflowEditorTests passed. Native
copied-workspace presentation was inspected at 200% with COM3 connected; the table
grid and neutral headers remained intact. The final Debug application build passed.
The primary behavior and milestone status
are recorded in [terminal processing](../../terminal-processing.md#flow-38-property-opening-hang)
and the [roadmap](../../roadmap.md#flow-38-responsive-property-folding-with-native-accessibility).

## Reproduction controls

Set `TERMASTER_PROFILE_PROPERTIES_ONLY=1`; use `--properties-com3` only for an
explicitly authorized connected COM3 scenario. The option requires property-only
mode. Add `TERMASTER_PROFILE_PROPERTIES_ACCESSIBLE=1` for native accessible-table
traversal. Use `--capture-stacks` for a bounded local CDB capture on timeout.
Timeouts, nonzero process exits and failed measurements fail the runner.

Preparation and copying occur outside timed startup. Source hashes are checked
before and after each run set, and restored-startup preparation is independent
of argument order. Keep scratch and optional native captures private and outside
the source fixture. See the [runner instructions](../../../tools/benchmarks/ApplicationProfile/README.md#property-opening-and-folding-acceptance)
for invocation and opt-in boundaries.
