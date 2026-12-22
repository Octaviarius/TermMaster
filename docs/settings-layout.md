# Settings registration and window layouts

**Status — registered settings are active in all four windows.** The
[roadmap](roadmap.md#settings-registration-and-window-layouts) tracks the
remaining checks. The [window matrix](#window-layouts) gives the bundled
pages. The [plugin guide](plugins.md#settings-registration) covers startup
registration and the runnable SDK example.

[App](../src/App/src/App.cpp) and
[TerminalController](../src/App/src/Gui/Terminal/TerminalController.cpp)
supply live settings owners. [SettingsDialog](../src/App/src/Gui/Settings/SettingsDialog.cpp)
uses stable category and page IDs and creates [forms](settings-forms.md) on demand.
Core parses [SettingsLayout](../src/Core/inc/Termaster/Core/SettingsLayout.h) and page
annotations in SettingsSchema. The bounded reader validates the five examples
below in SettingsSchemaTests. Forms without a page keep their implicit groups.
Explicit group references in page descriptors are resolved across contributions.
SET-44 adds [SettingsRegistry](../src/Core/inc/Termaster/Core/SettingsRegistry.h).
The host supplies an application owner ID and grants each schema a binding
with its owner and canonical logical node. Binding paths include the storage
namespace. The schema contributes only relative keys. Duplicate declarations,
overlapping paths and invalid grants fail before insertion. Resolution reports
missing targets and invalid scope widening by owner. An extension with a
missing group is suspended as a unit, including its own insertion points.
Removing a provider leaves unrelated registrations intact. Resolving again
after re-registration restores eligible contributions. Catalog snapshots
retain the original schemas so duplicate field names across owners stay
independent. Existing storage paths are retained.

### Projecting a window

SET-45 adds `SettingsRegistry::Catalog::project`. Resolve the catalog after
collecting declarations. Project it for a scope, terminal type and optional
selected page ID. A variant selector callback can read the current draft.
The descriptor default applies when the callback is absent. Project again
when the target or selection changes. The resulting tree contains the window
title, selected page, ordered categories and pages, eligible groups and rows,
search text by page ID and diagnostics. Projection never constructs widgets,
opens devices or reads settings files.

Within a group, name a sibling with its property key or `owner/key`. Ambiguous
anchors follow the same numeric fallback as absent anchors. Ignore only the
constraints in a cycle. Keep the remaining constraints and order ready items
by ascending order, owner ID and local ID. Preserve a visible selected page
before consulting the initial page policy.

[Registry tests](../tools/tests/SettingsSchema/SettingsRegistryTests.cpp)
exercise the 17 page identities with synthetic fields for all four
scopes and three terminal types in both registration orders.
[Schema tests](../tools/tests/SettingsSchema/SettingsSchemaTests.cpp)
also combine the five YAML examples below and check visibility in the
workspace, serial and socket views. AppTests verifies the same projections in the live dialogs.

### Phase 1 verification

The [SET-42 baseline](settings-baseline.md) records navigation costs and
measurement limits. On Windows with Qt 6.12 and MSVC x64, all 74 configured
Release CTest suites passed. Fifteen individual checks were skipped by their
fixtures (opt-in captures, timings, drag gesture, external SDK consumer and
unavailable symlink creation). After adding combined example assertions,
the four settings suites passed in Release and Debug. Debug used the Qt kit's
platform plugin directory for offscreen forms. No physical device or external
network acceptance was performed.

## Authoring model

1. Choose an existing category ID or declare a category in a layout document.
2. Declare a page in a settings schema, or extend an existing page by ID.
3. Declare groups and fields. Bind each field to the owner's data independently
   of its position in the window. Select the editor through `x-widget`.
4. Register the descriptors and any factories with the host during startup.
   The host resolves references after registration, then builds each window
   for its actual target.

The left tree has exactly two levels, **category → page**. Groups are sections
of the page on the right. Fields are rows within those sections. Scope selects
the window and editable owner. It never adds a tree level or a scope switcher.

| Object | Identity | Presentation | Owner |
| --- | --- | --- | --- |
| Window | Scope and live target identity | Title, initial page, category order | App |
| Category | Global category ID | Title, icon, order | Declaring module |
| Page | Global page ID | Parent category ID, title, icon, order, scopes, optional terminal type | Declaring module |
| Group | Page ID and group ID | Title, order | Declaring contributor |
| Field | Page ID, contributor ID and property key | Group, label, editor, order, optional narrower scopes | Binding owner |

IDs are stable, nonempty, case-sensitive strings. Use qualified IDs for plugin
contributions, for example `acme.monitor.capture`. Titles are translatable.
Renaming a label, changing an icon or moving a field cannot change its stored
path. An ID such as `connections.serial` is opaque. Its prefix does not assign
a parent. The host supplies the owner from the plugin lifecycle context.

## Categories and windows

The application contributes the following layout. Plugins may contribute
additional `categories` using the same envelope. Only App defines `windows`.

```yaml
version: 1
type: termaster.settings-layout
description: Settings categories and window defaults
content:
  categories:
    - {id: environment, title: Environment, icon: app-window, order: 10}
    - {id: interface, title: Interface, icon: panels-top-left, order: 20}
    - {id: terminal, title: Terminal, icon: square-terminal, order: 30}
    - {id: connections, title: Connections, icon: plug, order: 40}
    - {id: processing, title: Processing, icon: workflow, order: 50}
  windows:
    application:
      title: Application settings
      initial: interface.toolbars
    workspace:
      title: Workspace settings
      initial: terminal.fontColors
    session:
      title: Session settings
      initial: terminal.fontColors
    terminal:
      title: Terminal settings
      category-order: {connections: 5}
      initial: {connection-for-current-type: true}
```

Open Application from Tools, Workspace from File, Session from Session and
Terminal from the selected terminal's Settings action. Each opens its own
window and draft. A target must exist before its action is enabled. Recheck
identity on invocation and Apply. Close the window before releasing its target.

`category-order` overrides only the named positions for that window. All
other categories retain their declared order. No window needs a list of
installed plugins. Select the first eligible connection page for the current
terminal type when requested. If the preferred page is unavailable, select the
first visible page. Preserve a valid selection when refreshing the tree.

### Icons

- Categories and pages declare `icon` independently. Resolve a bundled name
  through [Icons](iconography.md), or a qualified key supplied by the owning
  plugin, for example `acme.monitor.captureIcon`. Register the latter with a
  QIcon before resolving the layout. Keep the provider loaded for its lifetime.
- Use the existing palette-aware rendering and 20 logical pixel tree icon size.
  Omitted icons use `app-window` for categories and `sliders-horizontal` for pages.
  An unknown explicit key also produces a diagnostic with the owner and ID.
- Never derive a glyph from a translated title or ID suffix. An extension
  cannot replace another owner's icon. Field and group icons are optional
  editor presentation details outside the navigation tree.

## Declaring a page and fields

This abbreviated Serial Port descriptor illustrates the annotations.
The root title labels the page. The schema description documents the resource.
The host supplies the binding for the serial transport in each scope.

```yaml
version: 1
type: termaster.settings-schema
description: Serial connection fields
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  title: Serial Port
  x-page:
    id: connections.serial
    category: connections
    icon: cable
    order: 20
    scopes: [application, workspace, session, terminal]
    terminal-type: serial
  x-groups:
    - {id: device, title: Device, order: 10}
    - {id: communication, title: Communication, order: 20}
  properties:
    portName:
      title: Port
      type: string
      minLength: 1
      x-settings-path: transport/portName
      x-widget: serialPortSelector
      x-group: device
      x-order: 10
      x-scopes: [terminal]
    baudRate:
      title: Baud rate
      type: integer
      default: 115200
      minimum: 1
      maximum: 2147483647
      x-settings-path: transport/baudRate
      x-widget: serialBaudRateSelector
      x-group: communication
      x-order: 10
```

`x-page.scopes` is an explicit nonempty set. A field without `x-scopes`
inherits the enclosing contribution's scopes. A field may only narrow that set.
`terminal-type` matches a registered type ID **only in the Terminal window**.
Omitting it makes the page independent of terminal type. Keep terminal-specific
requirements such as a valid port in the terminal validator. A workspace
editing baud rate alone must never have to supply a port.

### Extending a page

A second descriptor can add fields from a different settings node to the
same page. This example adds suggestions to Serial Port and retains the workspace binding `serial/baudRates`.

```yaml
version: 1
type: termaster.settings-schema
description: Workspace serial speed suggestions
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  x-page:
    target: connections.serial
    scopes: [workspace]
  x-groups:
    - {id: speeds, title: Custom baud rates, order: 40}
  properties:
    baudRates:
      title: Custom baud rates
      type: array
      default: []
      uniqueItems: true
      maxItems: 256
      items: {type: integer, minimum: 1, maximum: 2147483647}
      x-settings-path: serial/baudRates
      x-group: speeds
      x-order: 10
      x-widget: integerTags
      x-widget-options: {placeholder: Add speed, fullWidth: true}
```

Use exactly one of `x-page.id` and `x-page.target`. An extension inherits
the target category, title, icon, position and type filter. Its optional
`scopes` may only narrow the page scopes. To add a row to an existing group,
reference its ID in `x-group` without redeclaring it. To add a group, declare
a new page-local ID. Reject unresolved explicit references during composition.
Keep the existing unnamed Settings group for fields without `x-group`.

The `integerTags` editor shows removable values with an inline input and
an Add button. Preserve the accessible label when suppressing a duplicate
visual label. Validate entries against the array schema before accepting them.

## Plugin contributions to existing categories and pages

The same operations are available to App, terminal plugins and plugins with
no terminal backend. A plugin can contribute to a host or another plugin's
category, page or group without editing its descriptor or obtaining its
settings node. Each registration carries its own host-approved binding.

| Intent | Descriptor | Result |
| --- | --- | --- |
| Add a category | Declare a unique entry under `content.categories` | A new root when it has visible pages |
| Add a page to an existing category | New `x-page.id` and existing `x-page.category` | A sibling of the existing pages |
| Add a group to an existing page | Existing `x-page.target` and new `x-groups[].id` | A section alongside existing groups |
| Add a field to an existing group | Existing `x-page.target` and existing `x-group` | A new row in that section |

For example, a monitoring plugin registers these two independent schemas.
The first places its own page in the built-in Connections category.

```yaml
version: 1
type: termaster.settings-schema
description: Monitoring preferences
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  title: Monitoring
  x-page:
    id: acme.monitor.capture
    category: connections
    icon: scan-text
    order: 50
    scopes: [workspace, terminal]
  x-groups:
    - {id: display, title: Display, order: 10}
  properties:
    timestamps:
      title: Show timestamps
      type: boolean
      default: true
      x-settings-path: timestamps
      x-group: display
      x-widget: boolCheckBox
      x-order: 10
```

The second contributes both a row in the existing Communication group and
a new Diagnostics group on the serial plugin's page. This plugin does not
register a terminal type or duplicate any serial schema.

```yaml
version: 1
type: termaster.settings-schema
description: Monitoring options on the Serial Port page
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  x-page:
    target: connections.serial
    scopes: [terminal]
  x-groups:
    - {id: acme.monitor.diagnostics, title: Diagnostics, order: 35}
  properties:
    showRate:
      type: boolean
      title: Show measured transfer rate
      default: false
      x-settings-path: serial/showRate
      x-group: communication
      x-widget: boolCheckBox
      x-order: 60
    showErrors:
      type: boolean
      title: Show error counters
      default: false
      x-settings-path: serial/showErrors
      x-group: acme.monitor.diagnostics
      x-widget: boolCheckBox
      x-order: 10
```

With a serial terminal selected, both additions appear. For a socket terminal
only Monitoring appears from this plugin. The two serial rows resolve relative
to the monitoring plugin's binding. The serial plugin never receives these
fields as transport options. A page reset includes eligible contributed rows.

### Registration contract

- Expose owner-scoped layout and schema registration through
  [PluginHost](../src/Core/inc/Termaster/Core/Plugin/PluginHost.h).
  Call `registerSettingsLayout(yaml)` and
  `registerSettingsSchema(yaml, binding)`. The host copies descriptor bytes,
  resolves the binding per target and tracks registrations for removal.
  Register icons with registerSettingsIcon and factories with registerSettingsWidget.
  A custom page factory supplies the page body. The host still composes
  standard extension groups alongside it. Publish stable group IDs for any
  insertion points inside that body.
- Collect declarations first, resolve references second. Registration order
  must not change visibility. Reject duplicate declarations, overlapping
  writes to the same owner path and references outside the granted binding.
  Report the contributing module, affected ID and cause. Missing dependencies
  suspend only the affected contribution. Re-resolve when providers return.
- Sort siblings by ascending integer order, then stable ID qualified by owner.
  Allow one optional `before` or `after` sibling reference as a constraint
  on categories, pages and groups, or `x-before` / `x-after` on fields.
  Use a stable topological ordering with the numeric order as the tie-breaker.
  For missing or filtered anchors use numeric order. Diagnose cycles and
  discard cyclic constraints. Keep all eligible siblings.
- Keep schema validation local to each contribution. Combining rows into one
  page must preserve each schema's required fields, variant selection, paths,
  defaults and editor options. Never concatenate independent Draft 7 property
  maps. Keep the existing [descriptor limits](settings-forms.md).
- Rebuild an open view using stable IDs and retain unrelated drafts. Before
  unload, resolve affected unsaved edits or defer unload. Destroy dependent
  editors, previews, icons and callbacks before releasing plugin code.
  Remove only that owner's registrations. A missing target must never cause
  a dependent extension to create a placeholder page or erase saved data.

## Window layouts

The following matrix defines the initial layout with the three built-in
terminal providers installed. A, W, S and T denote Application, Workspace,
Session and Terminal. An asterisk on T restricts the connection page to its
registered type. The page order applies within its category. Category IDs
and window-specific positions come from the layout above.

| Category ID | Page ID | Title | Icon | Order | Windows |
| --- | --- | --- | --- | ---: | --- |
| environment | environment.shortcuts | Keyboard Shortcuts | keyboard | 10 | A |
| environment | environment.plugins | Plugins | puzzle | 20 | A |
| environment | environment.logging | Logging | scan-text | 30 | A |
| interface | interface.appearance | Appearance | app-window | 5 | AW |
| interface | interface.toolbars | Toolbars | panel-top | 10 | A |
| interface | interface.menus | Menus | sliders-horizontal | 20 | A |
| interface | interface.statusBars | Status Bars | panel-bottom | 30 | A |
| terminal | terminal.fontColors | Font & Colors | text-cursor | 10 | AWST |
| terminal | terminal.screen | Screen | app-window | 20 | AWST |
| terminal | terminal.input | Input | keyboard | 30 | AWST |
| terminal | terminal.sending | Sending | arrow-right | 40 | AWST |
| terminal | terminal.commands | Favorite Commands | star | 50 | AWST |
| connections | connections.general | General | sliders-horizontal | 10 | T |
| connections | connections.serial | Serial Port | cable | 20 | AWST* |
| connections | connections.socket | Socket | network | 30 | AWST* |
| connections | connections.console | Local Console | square-terminal | 40 | AWST* |
| processing | processing.lineflow | Lineflow | workflow | 10 | T |
| processing | processing.processors | Processors | blocks | 20 | W |
| processing | processing.favorites | Favorites | star | 30 | W |

The `star` glyph is bundled for both favorites pages. The existing `scan-text` glyph identifies Logging.

| Window | Visible categories in order | Initial page | Page count |
| --- | --- | --- | ---: |
| Application | Environment, Interface, Terminal, Connections | Toolbars | 13 |
| Workspace | Terminal, Connections, Processing | Font & Colors | 10 |
| Session | Terminal, Connections | Font & Colors | 8 |
| Terminal | Connections, Terminal, Processing | Current connection type | 8 |

### Field placement

The following lists use existing property keys where available. Rows inherit
the page windows unless a scope suffix narrows them.
Retain existing values outside the editable scopes. Group IDs are explicit
extension targets within the page and remain stable across translations.

| Page | Public group IDs in order | Sections and fields in display order |
| --- | --- | --- |
| Keyboard Shortcuts | `commands` | Commands — `assignments` |
| Plugins | `installed` | Installed plugins — enabled state and dependency information |
| Logging | `output`, `rotation`, `tags` | Output — `minimumLevel`, `console`, `file`. Rotation — `maximumFileBytes`, `retainedFiles`. Tags — `tagLevels` |
| Toolbars | `groups` | Terminal groups — `embeddedToolbar`, `secondaryToolbar` |
| Status Bars | `groups` | Terminal groups — `embeddedStatus`, `secondaryStatus` |
| Font & Colors | `text`, `colors` | Font — `fontFamily`, `fontSize`. Colors — `foreground`, `background`. Live terminal preview |
| Screen | `cursor`, `screen` | Cursor — `cursorShape`. Display — `wrapLines`, `scrollback` |
| Input | `input`, `clipboard` | Keyboard — `inputMode`, `localEcho`. Clipboard — `pastePolicy` |
| Sending | `commands`, `periodic` | Commands — `terminator`, `customTerminator`, `disconnectedPolicy`. Periodic sending — `periodMs` |
| Favorite Commands | `commands` | Commands — `favorites` |
| General | `terminal` | Terminal — name and connection type |
| Serial Port | `device`, `communication`, `signals`, `speeds` | Device — `portName` (T). Communication — `baudRate`, `dataBits`, `stopBits`, `parity`, `flowControl`. Control signals — `dtr`, `rts`. Custom baud rates — `baudRates` (W) |
| Socket | `remote`, `binding`, `tcp` | Remote endpoint — `protocol`, `host` (ST), `port` (WST), `connectTimeoutMs`. Local binding — `bindAddress` (WST), `bindPort` (T). TCP options — `keepAlive`, `noDelay` |
| Local Console | `launch`, `environment` | Launch — `program`, `arguments`, `workingDirectory` (WST), `runAsAdministrator` (T). Environment — `environment` |
| Lineflow | `processing` | Processing — mode, selected 2×2 Lineflow and terminal-local Inplace editor |
| Processors | `catalog` | Workspace processor catalog and definition editor |
| Favorites | `favorites` | Workspace processor favorites shared by selectors |

### Interaction and acceptance

- **Window entry and title (APP-40).** Use the same window design for all
  four menu entry points. Identify the scope in the title bar. Omit the
  entire **Settings for** selector row. Changing scope means opening the
  appropriate settings window from its menu.
- **Selected terminal (TERM-50).** Resolve the scope, target, type and eligible
  fields before building the search index. Hide empty groups, pages and
  categories. Search within the resulting
  layout. Switching the draft type in General replaces the type page and its
  search results immediately. Retain per-type drafts during editing. Apply
  only the selected type. Cancel restores the original type and values.
  For a serial terminal, Socket and Local Console are absent from both the
  tree and search results. General still offers the connection type selector.
- **Value source (SET-47).** Align the source label immediately to the right
  of each inheritable editor. Use muted text for inherited values and blue
  accent text with an adjacent undo arrow for a local override. Give the
  arrow an accessible name and a tooltip explaining the return to inheritance.
  An explicit override still counts when it equals the inherited value.
  Reset removes the local override in the draft and reveals the
  inherited value. Application reset restores factory defaults.
- **Custom baud rates (TERM-51).** Show each value as a compact tag with
  its own × button. Place the **Add speed** input after the tags and **Add**
  at the right edge of the same editor. Keep the editor reusable for similar
  lists. Editing the list changes only the workspace draft.
- **Restore defaults (SET-47).** Reset only the current page, including applicable
  plugin rows hidden by a text search. Skip read-only fields, inactive
  variants and actions without defaults. Never delete catalog entries,
  change terminal identity or disconnect a device as part of a draft reset.
  Application restores factory defaults. Workspace, Session and Terminal
  remove local overrides to reveal inherited values where available.
  Apply or OK validates drafts and delegates writes to the appropriate owners.
  Cancel discards unapplied drafts. Preserve conflict checks, unknown values
  and [existing persistence boundaries](configuration-service.md).
- **Local Console (TERM-52, APP-41, TERM-53, UI-55).** Keep **Run as
  administrator** in Launch for each local console. Follow the
  [Windows launch matrix and privilege indicators](local-console.md#windows-console-privileges).
  The checkbox describes the requested privilege for the next launch.
  The tab shield reflects the running shell's verified privilege.
- Verify all four layouts, type changes, search and page reset with multiple
  dirty pages. Repeat with the monitoring plugin loaded before and after the
  serial provider, then remove each provider independently. Check icon fallback,
  duplicate IDs, title changes, disabled plugins and retained settings.
  Compare light and dark rendering at normal and fractional scale.

## Dialog integration

UI-53 provides SettingsDialog::setTree with a target resolver. Registration
indexes the projected terms and creates forms on demand. A native Windows
fixture verified two same-title categories, keyboard selection, filtering,
empty results and selection restoration. The offscreen Qt platform on the
reference host lacks normal font rendering. Use the Windows platform for
visual comparison.

SET-46 groups registered fields by visual group across independent models. Each
model binds its own scope-filtered schema and target. Apply checks dirty models
for conflicts and validation errors before writing. File durability remains with
the owning application component. Release dialog, registry and form tests passed.

SET-47 displays the inherited source or local override beside registered overlay
fields. Restore defaults operates on active draft models on the selected page,
including filtered rows. Node fields require a schema default. Cancel leaves
the owners unchanged. Release form and dialog tests and a Windows capture
verified the control and equal-valued local overrides.

PLUGINS-8 adds synchronous removal preflight and dialog observation. The host checks
dependent providers before persisting disablement. Open registered dialogs drop
affected widgets before factory teardown. Reprojection retains surviving models
by schema identity. Release tests exercised three extension cycles, queued work,
dirty removal refusal and fallback on target loss.

APP-39 installs the five categories and four window policies from SettingsLayout.yaml.
The interface pages reuse the group action schema also consumed by help.
The Plugins action opens the manager that owns enablement and dependencies.

SET-48 splits the existing terminal appearance descriptor for navigation. The
creation dialog still consumes the complete descriptor. The registered pages
retain its 15 storage paths, command editors and the font and color preview.

TERM-50 adds the General model, a connection page per registered terminal type
and per-type drafts. The selected ID determines projected rows before search.
Name and type have no reset default. The save path checks the original name,
module, type and transport before changing the definition. The existing
connection transition remains responsible for intent and device lifetime.

TERM-51 registers Device, Communication and Control signals on Serial Port.
Workspace extends that page with integerTags. The editor accepts up to 256
unique positive signed 32-bit rates. The existing editable selector continues
to accept arbitrary valid rates outside the suggestion list.

TERM-52 applies the socket and console scope matrix in the connection descriptors.
A disconnected Release fixture verified the four projections, hidden saved
host and privilege values, and the absence of Socket from a console tree.

FLOW-51 uses a disconnected processing panel. Use changes transfers edited
properties to the enclosing draft. Bypass retains the diagram and Inplace data.
Only dialog persistence calls the terminal processing transaction. Its file
commit remains independent of a subsequent transport transition.

FLOW-52 exposes the existing Lineflow catalog editor and a workspace favorites
checklist. The favorites draft preserves unavailable IDs and explicit empty
lists. Apply rejects concurrent edits and delegates to ProcessorFavorites.
The catalog action has no draft mutation or delete operation.

APP-40 activates the four menu entry points. Tests with all three bundled
providers found 13 Application, 10 Workspace, 8 Session and 8 selected Terminal
pages and 48 original fields. The creation wizard retains its standalone
schemas. Removing the duplicate default transport templates changes the hosted
plugin interface to 14.0. TERM-53 subsequently raised it to 15.0. Rebuild
all hosted modules together.

PLUGINS-9 ran acme.monitor in all four real menu windows with a disconnected
serial fixture. Tests covered target suspension before serial registration,
dirty disable refusal, reload with an unrelated draft, conflicting writes,
retry, preservation of unknown keys and transport data, and workspace reopening.
The transport transition tests exercised failed saves and retry in main and
detached windows. The Release integration and registered settings suites passed.

UI-54 exercised the Windows platform plugin at scale factors 1, 1.25, 1.5
and 2 with light and dark Qt palettes. Run AppTests with
TERMASTER_LAYOUT_CAPTURE_DIR set to a fresh directory, TERMASTER_SETTINGS_PALETTE
set to light or dark and QT_SCALE_FACTOR set explicitly. Use
terminalTypeSettingsBundledDescriptors and privilegeIndicators, with
TERMASTER_TYPE_BUNDLED_CAPTURE and TERMASTER_LAYOUT_CAPTURE for the extra
terminal and tab captures. All eight runs passed (344 images in total).
Automated checks cover page selection, decorations, visible source widths,
screen bounds and reset placement after resize. Sampled captures include
Unicode names, a selected menu row, tag alignment and simulated shell state.
Only bundled navigation glyphs follow selected text. Command and processor
icons preserve their normal pixels. The palettes do not simulate OS high
contrast or assistive technology.

### HELP-6 verification

SettingsSchemaTests loads the five layout examples above and both
[standalone form examples](settings-forms.md#descriptor-contract).
PluginIntegrationTests loads the activation example from the plugin guide.
Both suites passed in Release and Debug. Clean external builds against the
generated SDK produced MonitoringPlugin and the independent fixture
consumer. A native probe using the independently built MonitoringPlugin
found its page in Workspace and Terminal only. The independent consumer
also loaded and stopped successfully.

The final Release run passed 75 of 75 CTest targets with the desktop and
external consumer fixtures enabled. Fourteen individual checks skipped
optional visuals, a native drag gesture, catalog timing and unavailable
symlink creation. Offline help source and browser tests passed.
See [PERF-52](settings-performance.md#perf-52-registered-settings) for the
initial regression runs and latency measurements.

## Interface theme and widget style

Selection keeps the normal icon color for settings categories and pages,
including plugin icons. The active style draws the row highlight and label.

Application and workspace settings share the optional field `ui/theme`. Its default
is system. Light and dark request a Qt color scheme. System releases the override.
Workspace reset removes its local value. The effective scheme follows the active
workspace on open, switch and close. Session and terminal settings never override
window colors. Terminal foreground and background remain independent.

Each named palette is a version 1 `termaster.theme` document in
`src/App/Res/Themes`, copied by CMake to `themes/` beside the executable.
The application discovers files in that directory at startup. Invalid files,
symlinks, files over 64 KiB and reserved IDs (`light`, `dark`, `system`) are skipped.
Missing presets fall back to the system palette without rewriting the saved ID.
The filename stem is the persisted theme ID. The catalog reads the display
name, light or dark scheme and seven opaque colors. It derives selection,
placeholder and disabled colors from the same palette. Returning to a Qt
scheme releases the custom palette.

Terminal tab groups forward palette changes to open pages, including hidden
processing panels. The active terminal tab uses Accent for its three-pixel
underline and a blend of Window and Highlight for its background.
Scope and diagnostic labels use WindowText. The property
table uses Base and Text, expandable headers use Button and ButtonText, and
subheadings use AlternateBase and Text. Fault messages pair Highlight with
HighlightedText. Changes preserve field values and section expansion.

Settings validation uses Highlight and HighlightedText. Reset actions use
the current button style and icon palette. Timestamp samples follow Base
and Text. Lineflow ports use Accent and Text, and bracket matching uses
the selection colors. Python syntax uses Link, LinkVisited, Accent, Text
and PlaceholderText. Terminal output retains its independent appearance.

The palettes adapt the colors of [Ayu](https://github.com/ayu-theme/vscode-ayu),
[Catppuccin](https://catppuccin.com/palette/), [Dracula](https://draculatheme.com/contribute),
[GitHub](https://github.com/primer/github-vscode-theme), [Gruvbox](https://github.com/morhetz/gruvbox),
[Nord](https://www.nordtheme.com/docs/colors-and-palettes), [One Dark](https://github.com/one-dark/vscode-one-dark-theme),
[One Light](https://github.com/akamud/vscode-theme-onelight), [Rosé Pine](https://rosepinetheme.com/palette/),
[Solarized](https://ethanschoonover.com/solarized/) and [Tokyo Night](https://github.com/tokyo-night/tokyo-night-vscode-theme)
to Qt widget roles.

The [VS Code collection](https://github.com/microsoft/vscode/tree/main/extensions)
covers the 19 built-in color themes in VS Code 1.151.1. The two existing Solarized
presets are shared. The other 17 adapt workbench and editor colors to Qt surfaces
with adjustments for text contrast. Syntax highlighting and file icons are independent.

The independent `ui/style` field stores a lowercase Qt style key or default.
SettingsPages enumerates QStyleFactory keys during registration. Default restores
the style captured at application startup. Unavailable styles fall back to that
style without rewriting the saved preference. A valid, modified Appearance page previews both
fields across all windows, including application choices masked by workspace
overrides. Queued updates allow editors to finish handling input before a style
change. Leaving the page or closing its dialog restores the effective saved
appearance. Returning to the page resumes its draft. Apply and OK commit through
the regular settings transaction and restore workspace precedence.

Windows tests exercised Fusion and the startup style, independent workspace
overrides, reopening and reset. Native captures verified both light and dark
settings pages, including the selected page and navigation icons. Qt reported
warnings when requesting a light native window border. The checks cover
the client area, not the operating system frame.
