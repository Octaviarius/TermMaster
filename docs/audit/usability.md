# Interface review

This is an expert walkthrough of the running Qt application and test fixtures. No study participants, observed user errors, measured learning times or screen-reader acceptance are implied. [Task evidence](user-scenarios.md), [icon inventory](icons.md), [menu and geometry record](benchmarks/Full.json), [test boundaries](verification.md).

## First use and scope

![First launch with workspace choices](images/Welcome.png)

A new user gets two clear starting actions. The disabled session row teaches the dependency but says “from this workspace” before one exists. Keep both rows and explain the prerequisite inline. With a workspace open, the same choices remain above session creation. The [session picker](images/SessionPicker.png) distinguishes identical names by UUID, which is correct for identity but difficult for humans. A relative directory or last-opened hint would help.

The existing division into File (workspace), Session, Terminal and Tools works for experienced users. Application settings live in Tools, workspace settings in File, session settings in Session and terminal settings in Terminal. Keep these contexts and title each settings window with its scope and active target. Inherited values are particularly sensitive here. [Application preview](images/ApplicationSettings.png) updates live and displays characters, colors and styles. [Serial](images/Type-Serial.png), [socket](images/Type-Socket.png) and [console](images/Type-Console.png) settings share right-aligned labels and a predictable page tree. An unavailable configured serial port remains legible. The tall orange reset beside the port has more visual weight than the adjacent refresh command. Explain what will be inherited before a reset.

## Daily terminal work

![Current terminal menu in the native Windows test](images/TerminalMenu.png)

The seven top-level menus allow a reasonable first choice. Inside Terminal, the serial snapshot contains 17 visible nonseparator commands, including disabled ones. The console menu adds environment actions. The same play glyph means both “Start all” and “Connect”. The corresponding shortcuts differ by one modifier. Group separators help, but bulk operations deserve an explicit target count and a distinct group. Keep selected-terminal actions directly available. The [context menu](images/TabContextMenu.png) places Clear and Close first, separates Reconnect from Connect with Send file, and interleaves input, movement, status and rendering. Repeat one stable order across surfaces. Preserve state eligibility and revalidate the target on activation.

Two-line tabs expose type and endpoint. The [dark fixture](images/consoleDark.png) keeps white text, blue selection and status separation, while disabled square icons nearly disappear. [Overflow](images/OverflowMenu.png) makes hidden tabs recoverable. [Retry details](images/ConnectionRetry.png) clearly separate requested state, actual state, error and automatic retry on hover. The group status alone says connection failed. Surface continuing retry and the Stop command without requiring hover. The [buffered editor](images/Buffered.png) makes the draft and terminator visible, but its folder icon opens several sending tools. A label in the corresponding menu and an accessible name would improve discovery. This frame precedes an optional capture assertion failure.

**Keyboard and focus.** Alt+C/V/X, Ctrl+Shift+S/X/R, Ctrl+Shift+B/E, F1 and F11 are exposed through menus. The [shortcut editor](images/Shortcuts.png) permits reassignment. Workspace.Recent.10 follows .1 and precedes .2, with blank labels in this fixture. Prefer natural numeric ordering and a useful description even for unpopulated slots. The terminal must retain control of ordinary text and terminal control chords. In the measured view most toolbar buttons have Qt NoFocus, while menu equivalents remain available. Tab order across every dock and assistive technology was not validated. Verify an entirely keyboard-driven path to favorite toggling, Inplace editing, focus return and bulk-action cancellation before claiming parity.

## Lineflow and Codeflow

![Two-channel editor with independent directions](images/Paired.png)

Catalog, graph and properties support an effective left-to-right workflow. The vertical Device → Terminal Rx path and reverse Tx path are coherent. The arrows, port labels and selection fill remain useful when color is unavailable. The [single-channel editor](images/Editor.png) identifies an unavailable processor by triangle and identifier. The [catalog popup](images/ProcessorSelector.png) shows Bypass twice, once in favorites and once under Native. A separator alone leaves the first section unnamed. This is a general processor selector fixture. The terminal itself filters for two-channel diagrams.

The [terminal strip](images/Lineflow.png) contains mode, diagram, local editor and properties controls. Mode and processor activation call `applyDraft` directly in [TerminalProcessingPanel](../../src/App/src/Gui/Terminal/TerminalProcessingPanel.cpp#L93). The adjacent [property table](images/TerminalProcessing.png) has explicit Revert and Apply. This difference is easy to miss on a connected terminal. Mark immediately effective choices and retain focus and the previous selection on failure. In the [local diagram](images/AppliedNodeRemoval.png) a successful “Changes applied.” uses the same fixed red-brown error label as failures. [LineflowEditorDialog](../../src/App/src/Gui/Processing/LineflowEditorDialog.cpp#L277) sets the color, `_message` at 714 sets only the text, and line 1211 reports success through it. This is a reproducible status ambiguity.

The [Codeflow editor](images/CodeflowEditor-100.png) separates Properties, Ports and Execution from Input, Output and Diagnostics and explicitly says when checked code has not been published. The row of Save, Check, Play, Arrow, Restart and Stop still asks a first-time developer to infer the difference between checking, testing and applying. Keep the compact toolbar and add a text action path, scoped tooltips and a concrete first-packet example. The [plugin manager](images/PluginWindow.png) has a useful empty state, filter and diagnostic area. The screenshot is an intentionally empty plugin folder.

## Ergonomics and accessibility

- The measured Close target is **16×16** logical pixels, the overflow target **18×35**, and common tools **26×24**. At a hypothetical 300 px travel and horizontal target widths 16 vs 24, the Shannon form log₂(1+D/W) changes from 4.30 to 3.75 bits. This illustrates [Fitts’ law](https://assets.interaction-design.org/literature/topics/fitts-law). There is no calibrated movement time. Test hit padding without enlarging the approved artwork or overlapping neighboring tabs.
- [Hick’s law](https://assets.interaction-design.org/literature/topics/hick-s-law) suggests more effort when choosing among unfamiliar commands. A 17-item menu has about 4.1 bits of uncertainty only under an equal-choice assumption. Grouping by target and frequency is more useful than hiding uncommon commands indiscriminately. Validate using first-attempt selection and scope errors.
- [100%](images/Tabs100.png), [125%](images/Tabs125.png), [150%](images/Tabs150.png), [200%](images/Tabs200.png) native Qt scale overrides produced 680×420, 850×525, 1020×630 and 1360×840 images of the same overflow fixture. Five readable two-line headers, the selection indicator and the right overflow control remained visible. At 125% the last close glyph is close to the right navigation arrow. Verify their hit regions with pointer tests. A small fixture, 1000×650 welcome, 1100×760 editors and 1280×800 terminal were examined. Changing scale factors is not equivalent to moving a live window between physical monitors.
- The example preview colors #e5e7eb on #15191f have approximately 14:1 luminance contrast. That pair does not cover every ANSI combination. Disabled icons, grey type metadata, small diagram ports, selected rows and fixed message color deserve explicit contrast checks on both palettes. Preserve the visible focus outline and independent shape/text indicators. Windows font enumeration logged DirectWrite warnings for some legacy fonts. No missing glyph conclusion is drawn from the offscreen backend.

## Nielsen heuristic review

Using the [Nielsen Norman Group summary](https://media.nngroup.com/media/articles/attachments/Heuristic_Summary1_A4_compressed.pdf#page=1) as an evaluation framework.

| Heuristic | Observed strength | Proposed change |
|---|---|---|
| 1 Status visibility | Connection details and checked revision | Distinguish success, active retry and processing failure, UX-04/05 |
| 2 Familiar concepts | Workspace then session is explicit | Explain Inplace and 1×1 versus 2×2 in task language, UX-03 |
| 3 Control and freedom | Cancel, Revert and draft preservation | Explain close-view persistence, UX-01 |
| 4 Consistency | Common settings tree | Align menu ordering and live vs staged controls, UX-02/03 |
| 5 Error prevention | Port availability and type-change warning | Make bulk scope unmistakable, UX-02 |
| 6 Recognition | Search, endpoint names and preview | Label favorites and distinguish duplicate sessions, UX-06 |
| 7 Efficiency | Rebinding and context menus | Expose useful recent-slot names, UX-07 |
| 8 Minimalism | Terminal retains most of the window | Keep detail on demand and compact target hints, IC-01 |
| 9 Recovery | Concrete connection errors | Show failing graph lane with a path to the node, UX-05 |
| 10 Help | Contextual help preserves drafts in tests | Link current state to runnable examples, LF-04 |

[Finding register](recommendations.md) assigns priority, cost, risk and acceptance tests. Uplift remains a hypothesis until validated with representative users.
