# Grouped interface layout editor

See the [roadmap](roadmap.md#interface-designer), [terminal controls](terminal-windows.md#configurable-action-placement) and [command routing](contextual-actions.md).

## Scope and entry points

Application Settings keeps two navigation levels. Interface contains Toolbars,
Menus and Status Bars. The picker above the editor selects a target on the page.
Each target is an application-owned ActionContainer with named groups.

| Page | Target | Stable container ID |
| --- | --- | --- |
| Toolbars | Terminal toolbar | `toolbar/terminal` |
| Toolbars | Detached terminal toolbar | `toolbar/detached` |
| Toolbars | Main window toolbar | `toolbar/main` |
| Menus | Main menu and existing submenus | `menu/<path>`, e.g. `menu/terminal` |
| Menus | Terminal tab context menu | `context/terminal-tab` |
| Menus | Terminal display context menu | `context/terminal-display` |
| Status Bars | Terminal status bar | `status/terminal` |
| Status Bars | Detached terminal status bar | `status/detached` |

Keep the existing menu hierarchy. The menu picker exposes individual menu paths.
Edit the groups within the selected menu. Preserve child menu references and
dynamic recent entries as host-owned items. Secondary windows project the
supported menu subset. Unrelated context menus and plugin-created surfaces are
outside this milestone. Keep the main toolbar initially hidden and control its
visibility separately. Customize… opens the corresponding settings target.
Settings and reset must remain reachable even with empty layouts.

## Editing contract

![Application toolbars and action groups](images/preferences/InterfaceToolbars.png)

The editor operates on a target selected within the current page. The following
system IDs are stable even after caption edits.

| Target | System groups in factory sequence |
| --- | --- |
| Embedded and detached toolbars | connection, input, output, settings |
| Embedded and detached status bars | input, processing |
| Main toolbar | terminalCreation |
| File | workspace, settings, recent, application |
| Edit | history, clipboard, selection |
| View | panels, terminal, window |
| Session | session, recent, settings |
| Terminal | create, connection, management, output, settings, allConnections |
| Tools | management |
| Help | documentation, about |
| Tab popup | connection, management, output, settings, processing, view, close |
| Display popup | clipboard, output, settings |

The Terminal controller declares the strip and context defaults. MenuLayouts
captures the existing menu groups and their registered actions. The submenu
objects for recent workspaces and sessions remain attached to their groups.
The Tools menu keeps Settings reachable. The context popups keep Customize
reachable even when every editable group is hidden.

- **Available actions** on the left shows searchable categories, real icons and
  labels. Search by label, command ID or shortcut. Check and dim actions already
  assigned anywhere in the target. Categories organize browsing only.
- **Groups and actions** on the right shows group rows with child commands and
  an action count. Groups are peers. A group cannot contain another group.
  Collapsing a row in the editor has no effect on runtime visibility.
- **Add and remove** between the panes act on one command. Add to the end of a
  selected group or immediately following the selected action. Double-clicking a
  catalog entry does the same. Disable insertion without a valid destination.
  Removing a placement leaves its registry command and shortcut intact.
- **Drag and drop** from the catalog into a group, reorder items within a group,
  move them across groups, and move entire groups by their grips. Mark the
  insertion gap. Reject duplicates, external data and invalid targets without
  changing the draft. Escape cancels a drag. Dropping outside cancels it too.
- **Group controls** below the tree add, rename and delete custom groups.
  Up and Down move a selected group or command among peers. Provide Move to
  group, Hide and Show through the context menu and keyboard. Confirm deletion
  of a populated custom group and list the affected placements. Never delete
  commands from the catalog. Keep selection and focus on a surviving neighbor.
- **Preview** below both panes reflects edits immediately at actual icon size.
  Use an inert toolbar, sample status strip or navigable popup with shortcut
  labels. Preview is read-only. No dragging onto the preview, live shortcuts,
  command dispatch, plugin execution or transport operations. Unavailable
  assignments stay visible in the tree with an explanation. The preview follows
  runtime visibility for the selected context. Show an empty-state hint if needed.
- Support keyboard-only editing, accessible names for icon controls, search,
  high DPI and narrow windows. Switching pages, filtering and changing targets
  preserve drafts. Undo and redo operate on completed edits and restore selection.

![Menu command catalog and popup preview control](images/preferences/InterfaceMenus.png)

Use Shift+F10 on a selected item for group operations. Alt+Up and Alt+Down
change the position among peers. F2 edits the group caption and Alt+H toggles
the group. Delete removes a placement or a custom group. Undo and redo use
the platform bindings.

## Groups and separators

A system group has a stable, container-local ID and a translated default caption.
Users may move, hide and relabel it. Its ID remains intact even when hidden or
empty. Renaming changes only the display title. Never call `renameGroup()` to
apply a display label. A custom group has a generated stable ID in a reserved
user namespace. It may also be deleted. Group titles must be nonblank and
distinguishable in the editor. Plugins target system groups only.

Group titles appear only in the editor. The action sequence and group sequence
determine placement. A command may occur once per container, including hidden
groups, and may be reused on other surfaces. To split a run of buttons, create
another group and move the relevant actions into it.

Resolve each visible group against the live registry and context. Omit missing
or hidden actions and empty submenus. Disabled visible actions still count.
Render exactly one native separator between consecutive nonempty groups, none
at either edge. A hidden middle group leaves one separator between its visible
neighbors. Recompute on state changes without mutating the draft. Separators
are vertical on strips and horizontal in menus. No independent separator rows,
spacers or arbitrary dropdown construction are required.

## Plugin default placement

Register each action during plugin startup. Leave its `group` empty for
catalog-only registration. Providing a menu group on the action already places
it in Terminal. Use separate calls for additional targets. The two examples
below assume the named commands belong to the calling console plugin.

```cpp
host->contribute("toolbar/terminal", "settings", "Console.Environment.Refresh");

host->contribute("context/terminal-tab", "settings", QStringList{
    "Console.Environment.Refresh",
    "Console.Environment.RefreshRestart"
});
```

Registration in CommandRegistry exposes an eligible command in the catalog.
Contribution requests factory placement only. The API accepts a container ID,
a system group ID and one command ID or a nonempty list. No positioning
parameters are accepted. Submit each destination separately.

1. Publish host containers and system groups independently of open windows.
   Register commands first. Validate on the GUI thread against the factory
   catalog, even for customized or currently hidden surfaces.
2. Check provider ownership, destination capability, container and group IDs,
   command existence and uniqueness within the target and batch. On failure,
   report the offending IDs and reason. Reject the entire call without mutation.
   Never create a missing group implicitly.
3. Append to the end of the declared group in registration sequence. Preserve
   list sequence. The host supplies built-ins first and processes providers in
   stable plugin ID sequence at startup. A late provider appends on registration.
   Resolve against logical containers even when no corresponding widget exists.
4. The plugin registration owner retains a revocable placement handle. Copy IDs,
   never borrow provider strings or embed provider callbacks in a saved layout.
   Revoke placements on failed startup or unload prior to command teardown.
   Remove only that provider's contributions. Unload must release active plugin
   UI safely, including during drag or popup tracking.
5. Inherited layouts follow factory changes. A customized target keeps its
   recorded groups and commands. New actions appear only in its catalog.
   Missing assigned IDs retain their positions and resolve in place on reload.
   Manual removal survives reload. Restore defaults returns to the current
   contributed factory layout. A contribution cannot unhide a surface.

## Ownership and persistence

- Core CommandRegistry and CommandShortcuts own command identity and bindings.
  App owns factory declarations, settings drafts and target resolution. Reuse
  ActionContainer and its Qt adapters for both preview and live presentations.
  Use addGroup, addAction and move operations with stable IDs. Retain the
  existing borrowed QAction and owned child-menu lifetime contracts.
- Use MenubarActionContainer, MenuActionContainer and ToolbarActionContainer.
  Reuse the strip adapter for status controls where possible. Keep retry,
  processing fault and transient messages in reserved regions. Preserve menu
  mnemonics, clipboard and terminal mouse handling. Revalidate terminal UUID,
  active window, capabilities and provider lifetime on every invocation.
  Keep a single shortcut binding per command per window.
- Use the existing schema-selected settings editor and atomic App settings
  owner. Store target overrides under application settings in the existing
  versioned YAML envelope. Keep ui/terminalGroups/{embedded,secondary}/{toolbar,status},
  ui/mainToolbar and ui/menus/{main,terminalTab,terminalDisplay}. Key main menu
  overrides by stable menu path. No separate file or legacy selector reader.
  Prepare disposable development fixtures for the new format.
- Persist ordered groups and ordered command IDs. Infer system membership from
  factory IDs. Store title overrides, custom titles and hidden state only as
  needed. Never persist translated defaults, shortcuts, separators, visibility
  computed from context or dynamic recent file paths. Limit each target to
  256 groups and 256 total command placements. Reject duplicate IDs, malformed
  values and unsupported targets. Preserve references to missing providers.

Example customized toolbar inside settings content

```yaml
toolbar:
  groups:
    - id: connection
      actions: [Terminal.Start, Terminal.Stop, Terminal.Restart]
    - id: input
      actions: [Terminal.BufferedInput, Terminal.LocalEcho]
    - id: output
      actions: [View.WrapLines]
    - id: settings
      actions: [Terminal.Settings]
```

A missing override inherits defaults. An explicitly empty layout stays empty.
Keep system groups available in the editor even when no commands are assigned.
The first actual edit snapshots the composed target. Opening settings or editing
another target never freezes inherited defaults. Preserve pending drafts during
registry refresh. Restore defaults lists the affected targets on the current
page and clears their overrides on Apply. Cancel discards unapplied edits only.

Validate all changed targets and concurrent changes together. Prepare candidate
layouts, commit atomically, then refresh open and future windows. Failed writes
preserve drafts and the live UI. Defer replacing open popups until closed.
Invalid stored layouts receive a diagnostic and safe fallback without rewriting
unrelated settings. Apply resets the undo baseline. OK closes only on success.

## Acceptance

Verify the editing workflow with keyboard and mouse, group reordering,
renaming and hiding, moving actions, duplicate prevention, automatic separators,
explicitly empty targets, missing providers, batch rollback, unload and reload,
late registration and page reset. Compare preview and runtime at 100%, 150%
and 200% Windows scaling, light and dark palettes, narrow widths and long Unicode
labels. Exercise split and detached windows, stale targets, failed writes,
single shortcut activation and zero command dispatch from preview.


### Windows verification

- Qt 6.12.0 and MSVC 2022 built the application in Debug and Release. Debug
  command, container, layout draft, provider lifecycle and terminal control
  tests passed. Release CTest covered all 92 configured suites.
- Native Windows tests exercised the editor and terminal controls with Qt scale
  factors 1, 1.5 and 2. Captures use the running Widgets application. Preview
  actions were triggered under a signal spy to check for accidental dispatch.
- The integration fixture adds a plugin-owned command without an implicit menu
  group, rejects a mixed-owner batch, places it in a menu and toolbar, edits its
  position and removes the provider with the page open. The draft retains its ID.
- Native exit tests passed for nine cases including extra windows, split groups,
  save failure, local console and nested processing. These checks use isolated
  data. They do not establish the cause of an earlier long-lived process.
- The fixtures use synthetic commands and data. A real external plugin unloading
  during an interactive mouse drag and a full system dark-theme switch were
  not exercised.
