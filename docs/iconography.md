# Command iconography

Application menus and terminal toolbars use a local Lucide SVG subset, pinned in
[source metadata](../components/lucide/SOURCE.md) with the upstream
[license](../components/lucide/LICENSE). No network access is needed at runtime or
during CMake configuration. Qt Svg renders the vectors.

## Presentation

Toolbar and status bar toggles, including detached windows, previews,
editor, command and help controls, retain ButtonText on a checked fill of 76% Base
and 24% Accent, with a one-pixel Accent outline. This keeps the glyph
independent of the saturation of the native checked background.

Core's `Icons::icon()` creates a palette-aware QIcon engine. It resolves color at
paint time from the current QApplication palette: active ButtonText for normal, hover and Selected icon modes. Disabled icons retain the normal glyph and active color
with 40% painter opacity (60% fading), without an added background or frame. Native menu styles choose their own icon mode. Existing icon instances follow palette changes without
rebuilding commands. Device-independent rendering preserves stroke weight at
fractional and integer device pixel ratios.

The terminal group toolbar uses 16 logical pixel icons. Menus retain native Qt icon
metrics. Action icons use neutral text colors; connection status indicators keep
their separate state presentation. The application logo remains unchanged.

| Command | Lucide name |
| --- | --- |
| New console | square-terminal |
| New serial | cable |
| New socket | network |
| Connect / disconnect | play / square |
| Start / stop console | play / square |
| Restart / reconnect | rotate-cw |
| Refresh environment | refresh-cw |
| Clear screen | eraser |
| Settings | sliders-horizontal |
| Close view | x |
| Reset setting override | undo-2 |

Workspace, session, editing and plugin-management commands use the same icon
family. Command IDs, shortcuts, order, eligibility and execution are unchanged.

The compact reset button uses the active widget style and the shared icon
palette for normal and disabled states.

## Plugin boundary

PluginHost::Action may specify an `iconName` for a bundled host icon. Registration
resolves that name into a host-owned QIcon and rejects unknown names through the
existing invalid-action check. Plugins can still supply their own QIcon when no
bundled name is specified. Plugins depend on the SDK and Qt, never a second copy
of static Core or its icon engine. Plugins must be rebuilt against this SDK.

## Historical verification from November 2026

The following November screenshots predate the current connection commands,
Close view labels and disabled opacity. Use the December references below
when reviewing the current command set.

IconTests covers an existing icon across palette changes, normal/active/disabled/
selected states, unknown names, transparent padding, 16/24 logical pixel sizes
and device pixel ratios 1, 1.5 and 2. The native-widget capture fixture contains a
QToolBar and QMenu with enabled, disabled and selected presentations.

Native light/dark references at 100%:
[light](images/icons/scale-1/IconsLight.png),
[dark](images/icons/scale-1/IconsDark.png).
At 200%: [light](images/icons/scale-2/IconsLight.png),
[dark](images/icons/scale-2/IconsDark.png).

Related application references: two-line tabs with type glyphs, selected state
and first-line close buttons in [light](images/icons/scale-1/TerminalTabsSelectedLight.png)
and [dark](images/icons/scale-1/TerminalTabsSelectedDark.png) palettes; the compact
orange reset beside a numeric spinbox at [100%](images/icons/scale-1/Settings.override.png)
and [200%](images/icons/scale-2/Settings.override.png).

Verified on 2026-11-09 with Qt 6.12.0 / MSVC 19.44 Debug. The normal
`build/Desktop_Qt_6_12_0_MSVC2022_64bit-Debug` application and plugin build passed;
all 26 configured CTest suites passed. An isolated `build/IconUxVerification`
build was used during development while the original plugin DLLs were in use.
Native Windows captures at scale factors 1 and 2 were visually inspected.
Settings checks include bounds, scientific notation, exact wide integers,
untouched invalid values across focus changes, direct/accessibility value
setters, enum precedence and reset geometry. Tab checks cover short and long
parameters, IPv6, inherited/local settings, restoration, selection/palette
changes, type icons, first-line close alignment and reordering. Fixtures use
temporary data and disconnected synthetic devices; no real serial-device or
external-network acceptance was performed.

## Settings navigation

The two-level preferences tree uses distinct Lucide symbols: `app-window` for the
application category, `keyboard` for shortcuts, `panels-top-left` for interface,
`square-terminal` for terminals, `text-cursor` for text and screen, `cable` for
serial, `network` for sockets and `terminal` for local consoles. Selected rows keep their normal icon stroke color; Qt controls the row highlight and text. The five additional SVGs are unchanged files from the existing
pinned revision in [source metadata](../components/lucide/SOURCE.md).
Native scale-1 and scale-2 acceptance is recorded in
[settings forms](settings-forms.md#p3-verification).

## Historical disabled icon fading

The November build used 85% fading (15% opacity) for both palette-derived and
explicitly tinted glyphs. The active ButtonText color supplies the base color;
disabled palette colors do not apply an additional fade. Normal, hover and selected
presentations retain their existing colors, geometry and transparent padding.

Verified on 2026-11-09 with Qt 6.12.0 / MSVC 19.44 Debug: the normal application
and plugin build and all 28 CTest suites passed. IconTests verifies disabled alpha
and light/dark background compositing for palette and tinted icons across device
pixel ratios 1, 1.5 and 2, including existing icons after palette changes. Native
Windows application captures use a fixed 1280 by 800 logical pixel client area
and disconnected synthetic terminal fixtures. No hardware or external network
acceptance was performed.

Full application references at 100%:
[light](images/icons/disabled-85/scale-1/consoleLight.png),
[dark](images/icons/disabled-85/scale-1/consoleDark.png).
At 200%: [light](images/icons/disabled-85/scale-2/consoleLight.png),
[dark](images/icons/disabled-85/scale-2/consoleDark.png).
Native toolbar/menu fixture at 100%:
[light](images/icons/disabled-85/scale-1/IconsLight.png),
[dark](images/icons/disabled-85/scale-1/IconsDark.png).
At 200%: [light](images/icons/disabled-85/scale-2/IconsLight.png),
[dark](images/icons/disabled-85/scale-2/IconsDark.png).

## ICONS-3 · explain processor topology and increase disabled glyph visibility

The disabled painter now uses 40% opacity. The catalog renders Elementary or
Composite and the input/output counts, with accessible descriptions and full
tooltips. Contextual tooltips distinguish the status bar, buffered input,
duplex flip and source publication. Sending tools already names its actions.
No glyph shapes, tint rules or selected states changed.

Windows IconTests passed at 100%, 125%, 150% and 200% in both palettes.
The four processor glyphs rendered distinct pixels and retained their
selected-state geometry. Disabled alpha was checked for solid pixels and
across intersecting SVG strokes. Four editor suites passed. Visual checks
covered catalog labels and glyphs. An initial dark menu fixture used a light platform scheme and painted
low-contrast text. The December fixture now sets both the scheme and palette. Human recognition remains to be measured.

## ICONS-4 · version registry and terminal icon references

Windows 11 x64, MSVC 2022 Release, Qt 6.12.0. Captured 2026-12-16 with
production source at `329b039` and the accompanying reference fixture.
The [registry snapshot](images/icons/2026-12-16/Commands.json) records 83
command IDs with the three bundled transport plugins loaded. The sheets
render all 61 non-null command icons directly from the registry. The columns
show 16 and 24 logical pixels, disabled and selected. Window captures show
the same three disconnected synthetic views with the console selected.
Plugin-specific commands outside this fixture and standalone widget icons
are outside this snapshot. [SHA-256 sums](images/icons/2026-12-16/SHA256SUMS)
cover the inventory and 16 PNGs. The registry uses LF line endings so the
checksums also match Windows checkouts with automatic CRLF conversion.

| Scale | Light registry | Dark registry | Light UI | Dark UI |
| --- | --- | --- | --- | --- |
| 100% | [Commands](images/icons/2026-12-16/100/CommandsLight.png) | [Commands](images/icons/2026-12-16/100/CommandsDark.png) | [Window](images/icons/2026-12-16/100/consoleLight.png) | [Window](images/icons/2026-12-16/100/consoleDark.png) |
| 125% | [Commands](images/icons/2026-12-16/125/CommandsLight.png) | [Commands](images/icons/2026-12-16/125/CommandsDark.png) | [Window](images/icons/2026-12-16/125/consoleLight.png) | [Window](images/icons/2026-12-16/125/consoleDark.png) |
| 150% | [Commands](images/icons/2026-12-16/150/CommandsLight.png) | [Commands](images/icons/2026-12-16/150/CommandsDark.png) | [Window](images/icons/2026-12-16/150/consoleLight.png) | [Window](images/icons/2026-12-16/150/consoleDark.png) |
| 200% | [Commands](images/icons/2026-12-16/200/CommandsLight.png) | [Commands](images/icons/2026-12-16/200/CommandsDark.png) | [Window](images/icons/2026-12-16/200/consoleLight.png) | [Window](images/icons/2026-12-16/200/consoleDark.png) |

To reproduce, set QT_QPA_PLATFORM to windows and QT_SCALE_FACTOR to 1,
1.25, 1.5 or 2. Use a fresh TERMASTER_CONTROLS_CAPTURE directory for
each scale. Run `AppTests.exe consistentTerminalControls`. Check that
Commands.json matches across scales before accepting new captures. Record
the tested source revision and build when adding a new reference directory.
IconTests now also uses play, square and Close view in its synthetic menu
and sets the Windows scheme before applying each palette.

## Settings tree

Navigation uses 20 logical pixels. The star in
[Core resources](../src/Core/Res/Icons/star.svg) was fetched unchanged via the
physical Ethernet adapter from the [pinned Lucide revision](../components/lucide/SOURCE.md).
It uses the same [license](../components/lucide/LICENSE). Plugins register
qualified keys with registerSettingsIcon during startup. The host snapshots
the supplied normal, selected and disabled pixels at 100–200% before unload.
