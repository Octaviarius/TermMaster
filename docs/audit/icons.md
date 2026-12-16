# Icon audit

Audit date: 2026-12-16. Expert assessment: **6/10**. The coherent vector family, palette-aware rendering and conventional editing symbols are strengths. Domain-specific topology glyphs and overloaded panel/arrow symbols increase learning cost. Scores below estimate recognition without a tooltip; they are not user-study results.

## Evidence and scope

Codegraph was queried with the explicit repository root before source inspection. Inventory covers all 41 Lucide SVGs bundled by Core, all nine Core processing/editor SVGs, the five App connection states, application branding, serial device symbols and legacy application resources. The following diagnostic sheets render the actual SVG files using Qt 6.12 QSvgRenderer at 16 and 24 logical pixels followed by 24 pixels at 15% opacity. They are **diagnostic renders, not application screenshots**. The disabled opacity matches the original audit build. See the [current command references](../iconography.md) for updated opacity and live registrations.

[100%](images/icons/Atlas100.png), [125%](images/icons/Atlas125.png), [150%](images/icons/Atlas150.png), [200%](images/icons/Atlas200.png).

![Actual SVG fragments at 100%](images/icons/Atlas100.png)

Existing real Qt toolbar/menu capture inspected: [light](../images/icons/disabled-85/scale-1/IconsLight.png); existing application capture inspected: [dark selected terminal tabs](../images/icons/scale-1/TerminalTabsSelectedDark.png). These historical references are not fresh acceptance of current commands: the older toolbar shows plug/unplug whereas current SerialPlugin and SocketPlugin register play/square. Current live application evidence belongs to the usability audit. Existing captures at 200% are linked in [iconography](../iconography.md). All four diagnostic sheets were generated, visually inspected and reproduced byte-for-byte in a separate render.

## Per-icon assessment

Each row corresponds to the identically named fragment in the sheets. “Preserve” indicates no material issue observed. All table judgments are expert assessments informed by rendered evidence and code analysis.

| Icon | Purpose | Clarity 1–10 | Problem | Proposal |
| --- | --- | ---: | --- | --- |
| app-window | Application settings, detached window | 6 | Window glyph does not distinguish settings from detachment | Use contextual tooltip |
| arrow-right | Send or Apply | 6 | Same arrow means transport and acceptance | Include target in tooltip |
| blocks | Processor catalog and third-party fallback | 6 | Generic blocks require context | Retain labels |
| cable | New serial and serial category | 8 | Creation is not encoded | Retain New serial tooltip |
| chevron-down | Expand, overflow or move down | 8 | Context-dependent | Describe target |
| chevron-up | Collapse, history or move up | 7 | History meaning is learned | Retain Recent commands tooltip |
| clipboard-paste | Paste | 9 | Conventional | Preserve |
| copy | Copy | 9 | Conventional | Preserve |
| eraser | Clear screen | 8 | Scope of clearing not encoded | Specify screen versus history |
| file-plus | New session, favorite or command panel | 6 | Three different domains | Scope tooltips |
| folder-open | Open workspace/session, browse, sending tools | 5 | Sending tools is not a file-open operation | Use dedicated sending-tools symbol |
| folder-plus | Create workspace | 8 | Folder metaphor fits workspace | Preserve label |
| keyboard | Shortcuts and local echo | 5 | Echo is not keyboard configuration | Use explicit local echo label |
| link | Link/reference resource | 7 | Reference semantics need context | Retain text |
| network | New socket and socket category | 7 | Suggests topology more than endpoint | Retain socket label |
| panel-bottom | Status bar and command UI | 5 | Different lower panels share glyph | Name panel in tooltip |
| panel-top | Toolbar | 8 | Conventional placement | Preserve |
| panels-top-left | Interface, attach, group drag, layout | 5 | Overloaded metaphor | Distinct tooltip for each action |
| pencil | Rename/edit | 8 | Target requires context | Name edited object |
| play | Connect, start, test | 6 | Serial connect can look like run/send | Explicit connection tooltip |
| plug | Connection category; bundled icon | 8 | Good connection metaphor | Preserve |
| plus | Add | 9 | Target requires context | Name target |
| puzzle | Plugins | 8 | Established convention | Preserve |
| redo-2 | Help forward | 7 | Looks like redo | Use forward navigation tooltip |
| refresh-cw | Refresh environment | 7 | Close to restart | State affected environment |
| rotate-cw | Restart/reconnect, flip channels | 5 | Flip is not restart | Dedicated channel-swap glyph |
| save | Save workspace/session/source | 9 | Scope not encoded | Scope tooltips |
| scan-text | Select all and logging settings | 5 | Could mean OCR or scan | Use logging-specific glyph |
| scissors | Cut | 9 | Conventional | Preserve |
| sliders-horizontal | Settings and processing configuration | 7 | Scope is contextual | Scope tooltip |
| square-terminal | New console and terminal category | 8 | Creation is not encoded | Preserve text |
| square | Disconnect, stop console, stop sending/test | 6 | Stop target ambiguous | Name stopped activity |
| terminal | Local console settings | 9 | Conventional | Preserve |
| text-cursor | Text/screen settings | 8 | Appropriate text metaphor | Preserve |
| text-wrap | Wrap lines | 9 | Conventional | Preserve |
| trash | Remove log tag | 9 | Deletion scope contextual | Name removed item |
| triangle-exclamation-point | Unavailable processor | 8 | Cause cannot be encoded | Keep diagnostic text |
| undo-2 | Reset override and help back | 6 | Reset resembles undo last edit | Explain inherited value restoration |
| unplug | Bundled disconnection glyph | 8 | Clear disconnection metaphor | Check active use before removal |
| workflow | Bundled workflow glyph | 6 | Not self-describing | Retain textual context |
| x | Close, remove favorite or layout item | 6 | Close and removal differ | Explicit Delete/Remove tooltip |
| Check | Validate source | 9 | Conventional | Preserve |
| Code | Source editor | 9 | Conventional | Preserve |
| Help | Help | 9 | Conventional | Preserve |
| Lineflow | Open Lineflow editor/Inplace | 4 | Circuit topology requires learning | Add Lineflow label in discovery surfaces |
| Processing | Processing panel | 4 | Abstract crossing leads | Explicit Processing tooltip |
| ProcessorComposite2 | Composite simplex | 4 | Partition and leads require legend | Text topology/type alongside |
| ProcessorComposite4 | Composite duplex | 4 | Tiny extra leads distinguish topology | Text topology/type alongside |
| ProcessorElementary2 | Elementary simplex | 5 | Chip shape does not imply simplex | Text topology/type alongside |
| ProcessorElementary4 | Elementary duplex | 4 | Tiny extra leads distinguish topology | Text topology/type alongside |

## Additional application resources

| Icon/resource | Purpose | Clarity 1–10 | Problem | Proposal |
| --- | --- | ---: | --- | --- |
| IconOrange.png/.ico | Application and ConsoleHost branding | 7 | Brand identification, not an action; recognition depends on familiarity | Preserve; verify shell sizes separately |
| IconBlue.png/.ico | Alternate asset | N/A | Not active application branding in inspected CMake/App paths | Do not imply active UI use |
| device-usb | Serial USB device | 8 | Port origin, not connection state | Preserve alongside port text |
| device-pci | Serial PCI device | 6 | Hardware knowledge required | Preserve descriptive port text |
| device-virtual | Virtual serial device | 5 | Abstract device classification | Preserve descriptive port text |
| connected/disconnected | Legacy SVG resources | N/A | Bundling alone does not establish visible use | Verify callers before cleanup |
| new-terminal, new-terminal-console, new-terminal-serial, new-terminal-socket, new-terminal-ssh | Legacy creation resources | N/A | Current factories use Core symbols; SSH resource does not establish backend support | Avoid claiming SSH support |
| cat-terminal, cat-appearance, cat-connections, cat-dialogs, cat-keyboard, cat-mouse, cat-shortcuts | Legacy category resources | N/A | Current SettingsDialog chooses Core symbols | Verify callers before cleanup |

The expanded sheets include every SVG under src/Res/Icon and SerialTerminal/Resources; duplicate device names at the bottom represent the separate legacy and plugin resources. These additional glyphs were visually inspected at 100%; brand PNG resampling is shown separately below. Native Qt title-bar, message-box and file-dialog icons are platform/style-owned and require per-platform acceptance. Plugin-supplied arbitrary QIcons cannot be exhaustively enumerated by this host inventory.

## Findings and acceptance

### IC-01 — P2: domain glyphs need a legend

Category: discoverability. Location: ProcessorSelector, LineflowCanvas, Icons::processorBlock. Reproduction: view elementary/composite 1×1 and 2×2 icons at 16 logical pixels. The sheets confirm only small lead/partition differences. Cause: topology and composition are encoded in fine geometry. Evidence: rendered inspection plus code; recognition impact is expert assessment. Users must learn the symbols or read labels/tooltips. Proposal: retain shapes and expose concise “Elementary · 1×1” / “Composite · 2×2” text and accessible descriptions wherever space permits. Alternative: a small topology badge. Effort: small/medium. Regression risk: denser selectors. Expected result: easier first-use identification. Acceptance: all four kinds have explicit descriptions, remain distinct at all four scales, and unfamiliar evaluators can identify them without documentation.

### IC-02 — P2: identical glyphs represent unrelated commands

Category: command recognition. Location: CommandEditor (folder-open for Sending tools), TerminalController (panel-bottom), LineflowCanvas (rotate-cw for flip), source editor (arrow-right Apply). Reproduction: compare table contexts. Cause: reusable icon names carry several meanings. Evidence: code confirmed; confusion is expert assessment. The Sending tools tooltip is clear after hovering, but the folder glyph alone does not reveal saved commands, files and repeat. Proposal: keep conventional file-open symbols for opening files; introduce an approved sending-tools/flip symbol or visible contextual label. Alternative: stronger scope-specific tooltips. Effort: small. Risk: muscle-memory disruption. Acceptance: tooltip names action and target; icon-only recognition is checked with unfamiliar users before replacing approved shapes.

### IC-03 — P2: unavailable controls become difficult to discover

Category: contrast and states. Location: Core PaletteIconEngine::_paintVector. Reproduction: inspect disabled column and historical toolbar capture. Cause: fixed 15% opacity, regardless of background. On the sheet, #202020 at 15% over #f0f0f0 produces approximately #d1d1d1 (about 1.34:1 contrast); antialiased edge pixels are lighter. This is a compositing estimate, not a measured live-screen ratio or a normative accessibility failure for inactive controls. State distinction is strong, but the glyph becomes hard to recognize. Evidence: code and rendered inspection. Proposal: evaluate a less severe fade with disabled-state explanation while preserving geometry. Alternative: retain approved fade and improve contextual guidance. Effort: small. Risk: reduced distinction between enabled and disabled. Acceptance: compare light/dark normal, disabled and selected states at 100/125/150/200%; inactive meaning remains recognizable without looking enabled.

### IC-04 — P3: visual references can mislead maintenance

Category: evidence quality. Location: docs/iconography.md and historical captures. Reproduction: compare captured Connect plug with current SerialPlugin play registration. Cause: references survive later semantic changes. Evidence: code and screenshot confirmed. Impact: reviewers may approve a stale command metaphor. Proposal: regenerate captures with version/build metadata after intentional icon changes. Alternative: explicitly label historical references. Effort: small. Risk: none to runtime. Acceptance: current reference captures match all current action registrations and include build/date/scale provenance.

## Preserve and limitations

Keep pinned local SVGs, license provenance, palette adaptation, bounded Qt pixmap caching and fractional-origin vector fallback. Current IconTests includes fractional origins and palette/state rendering; its existence is code evidence, not a substitute for the separate Release IconTests run, which passed. Checked/on icon states have no independent glyph: Qt checked affordances must remain visible and be tested in real widgets. Tooltips such as “Sending tools: saved commands, files and repeat” and “Stop queued, file and periodic sending” are good examples of scope-specific wording. The diagrams, processing panel, local echo, scope-specific settings and processor topology symbols generally require a tooltip or surrounding text; familiar editing icons do not.

No monitor DPI was changed, no device was connected, and no shell icon-size acceptance or screen-reader/user study was performed. Historical dark capture shows selected tab type symbols remain visible; arbitrary high-contrast palette selection remains unverified. Broader interaction checks are recorded by the primary usability audit.

## Current application crop verification

The following native QtTest crops preserve pixels from the [terminal menu](images/TerminalMenu.png), [dark toolbar](images/consoleDark.png), [processing strip](images/Lineflow.png) and [settings](images/ApplicationSettings.png). The [full editor](images/Paired.png) shows topology in context. The first offscreen run displayed placeholder squares in place of text, so all four fragments were recaptured with the Windows platform. Source strings and recorded button tooltips complement the visual review.

![Current terminal menu](images/icons/CurrentTerminalMenu.png)

![Current toolbar and terminal tabs](images/icons/CurrentToolbarTabs.png)

![Current processing strip](images/icons/CurrentProcessingStrip.png)

![Current settings category selection](images/icons/CurrentCategoryIcons.png)

Menu and toolbar play, square, restart, keyboard, wrap and sliders shapes correspond to the registered command family. The disabled square is much paler than its enabled neighbors, supporting IC-03. Selected console and settings rows retain their glyphs and readable text on blue selection. The processing strip places the composite processor icon beside the Lineflow editor icon and sliders: close visual similarity confirms the value of explicit contextual descriptions in IC-01. The strip alone cannot establish that users confuse these controls.

## Connection states and attribution

The last two atlas rows contain all five [status assets](../../src/App/Res/Status). They are status indicators. The 15% column is a diagnostic control, not a claim that status marks use a disabled state. The [retry capture](images/ConnectionRetry.png) includes actual tooltip details.

| Icon | Purpose | Clarity 1–10 | Problem | Proposal |
|---|---|---:|---|---|
| Busy | Opening or closing | 6 | Partial arc cannot encode direction | Retain explicit Connecting or Disconnecting text |
| Closed | Disconnected | 7 | Thin gray circle can resemble a radio button | Keep status text and tab hover |
| Failed | Connection failure | 8 | Cross can look like closing the tab | Keep the status on the opposite side from Close |
| Open | Connected | 8 | Check mark conveys success but cannot prove graph readiness | Separate graph health |
| Retry | Waiting for automatic reconnect | 5 | Clock communicates delay but not automatic retry | Show Retrying while waiting and name Stop |
| [Qt mark](../../src/App/Res/ThirdParty/Icons/Qt.png) | Third-party attribution | 9 | Library brand only | Preserve the attribution and associated text |

## Remaining glyph assessment

![Brand PNG fragments at 16, 24, 32 and 48 pixels](images/icons/Branding.png)

Branding fragments are diagnostic Pillow resampling of the actual PNG assets, not shell screenshots. Orange has a distinct silhouette at 24–48 pixels; at 16 pixels the small appendages merge. Blue uses a high-contrast tile and a simpler internal silhouette. Neither brand must communicate an action; preserving established identity is preferable to a speculative redesign. ICO frame choice and native Windows shell rendering remain unverified.

| Icon | Purpose/status | Clarity 1–10 | Observed issue | Proposal |
| --- | --- | ---: | --- | --- |
| device-usb | Active serial device origin | 8 | Familiar USB trident remains clear at 16 pixels | Preserve text identity and tooltip |
| device-pci | Active serial device origin | 6 | Card detail is dense at 16 pixels | Preserve readable device description |
| device-virtual | Active virtual serial origin | 5 | Circled V requires learned meaning | Spell out virtual in description |
| connected | Legacy connected resource | 7 | Filled plug indicates joining, not necessarily actual live connection | Keep actual state separate from resource name |
| disconnected | Legacy disconnected resource | 7 | Separated filled plug halves are compact | Preserve if active use is established |
| new-terminal | Legacy generic terminal creation | 6 | Monitor suggests terminal; no plus conveys creation | Do not replace active factory glyphs without requirement |
| new-terminal-console | Legacy console creation | 4 | Tiny Console text loses legibility at 16 pixels | Prefer current square-terminal |
| new-terminal-serial | Legacy serial creation | 4 | Tiny Serial text is not legible at 16 pixels | Prefer current cable |
| new-terminal-socket | Legacy socket creation | 4 | Tiny Socket text is not legible at 16 pixels | Prefer current network |
| new-terminal-ssh | Legacy SSH resource only | 4 | Tiny SSH text; no implemented support follows from asset | Do not expose unsupported action |
| cat-terminal | Legacy terminal category | 8 | Familiar terminal frame | Current family is more consistent |
| cat-appearance | Legacy appearance category | 6 | Paint brush suggests styling but is filled unlike Core | Keep current approved family |
| cat-connections | Legacy connections category | 7 | Networked screens are understandable but dense | Prefer current simpler symbols |
| cat-dialogs | Legacy dialog category | 7 | Speech bubbles can imply messaging | Require category label |
| cat-keyboard | Legacy keyboard category | 9 | Conventional keyboard | Preserve if used |
| cat-mouse | Legacy mouse category | 9 | Clear peripheral outline | Preserve if used |
| cat-shortcuts | Legacy shortcut category | 5 | Several key shapes are dense at 16 pixels | Prefer current keyboard plus text |
| IconOrange | Active application branding | 7 | Fine appendages merge at 16 pixels | Preserve identity; separately review ICO shell frames |
| IconBlue | Alternate asset, not active branding in inspected paths | 7 | Tile has stronger small-size silhouette | Do not substitute without branding requirement |

Scores for legacy resources assess the rendered shape, not a claim that those controls are currently visible. Menu/Lineflow glyphs already have individual rows in the Core inventory. No new issue beyond IC-01–04 is promoted from these supplemental observations; dense unused legacy assets do not create an established runtime usability defect.
