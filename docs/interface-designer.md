# WYSIWYG interface designer

Status — proposed implementation contract. Track delivery in the [roadmap](roadmap.md#interface-designer). The existing [action layout editor](terminal-windows.md#shortcut-and-action-layout-usability-app-29) still edits selector lists. The [command registry and routing rules](contextual-actions.md) remain authoritative.

## Scope and entry points

Application Settings owns all layouts. Keep the two-level settings tree. Under Interface, show Toolbars, Status Bars and Menus as pages. A target picker on each page selects a surface. Switching targets, pages or search results keeps every pending edit. Keyboard Shortcuts remains a separate editor for the same command IDs.

| Page | Targets | Layout |
| --- | --- | --- |
| Toolbars | Main window, embedded terminal group, detached terminal group | Horizontal action strip |
| Status Bars | Embedded terminal group, detached terminal group | Horizontal controls beside reserved live status regions |
| Menus | Main menu, terminal tab menu, terminal display menu | Menu bar and cascading menus, or a context popup |

Use the same embedded or detached template for every corresponding group. Main menu customization applies to the main window. Secondary windows keep their supported menu subset and the existing window-specific routing. The currently disabled main toolbar becomes available through View and the designer, initially hidden. Editing its layout alone must not show it. Preserve its visibility setting separately. Offer Customize… from each surface even when empty via a host-owned hit area. For popups, expose customization from the owning context or Settings without intercepting terminal mouse reporting. Always retain a route to Settings and Restore defaults outside editable content.

## Editing contract

Show the selected target and a live-size preview above a searchable action catalog. Use the actual application icons, icon size, padding, palette, font, checked state, overflow controls and menu geometry. Support horizontal scrolling or overflow in narrow windows. Show an empty drop target for an intentionally blank layout. Preview states can simulate no terminal, serial, socket and local console without opening devices. The default edit view shows all assigned items, including dimmed unavailable ones. A runtime preview mode applies actual visibility and separator rules. Switching modes does not alter the draft.

The catalog groups commands by meaning for browsing only. Insert individual commands, including Start terminal, Stop terminal, Restart terminal, Clear screen, Terminal settings and Close view. Provide separate creation commands and console-only actions. Search title, command ID and shortcut. Show the label, icon, shortcut, availability reason and an already-placed indication. Catalog categories, raw selectors and transport-specific duplicates of shared commands cannot be inserted. The same command may appear on different surfaces.

| Gesture | Result |
| --- | --- |
| Drag from catalog or double-click | Insert at the marked gap or after the selected item, otherwise append |
| Drag within preview | Move the same item, with a live insertion marker and automatic scrolling |
| Drag over a menu | Open the destination after a short hover and show permitted insertion gaps |
| Drag out | Remove only on release over the marked removal zone. Releasing elsewhere cancels |
| Delete or context menu | Remove the selection. Removing a submenu is one undoable edit |
| Escape or invalid drop | Cancel the active gesture without changing the draft |
| Keyboard | Tab changes panes, arrows navigate, Enter inserts or opens, Alt+arrows reorder, context commands move between menus |
| Ctrl+Z / Ctrl+Y | Undo or redo a completed edit within the designer, preserving focus and selection |

Provide visible Add, Remove and Move alternatives and accessible names for icons, gaps and structural elements. Announce placement and errors. Ignore external drag data. The preview must never invoke real commands, change shortcuts, open sessions or execute plugin code through an action. Opening a preview menu is a local editing operation. Preview shortcuts stay local to the designer.

## Items and constraints

| Item | Allowed locations | Rules |
| --- | --- | --- |
| Command | Toolbars, status controls, popup menus | Reference a registered command ID. Only eligible targets are offered |
| Separator | Toolbars, status controls, popup menus | Vertical on strips, horizontal in menus. Give it a wider grip in edit mode |
| Fixed space | Toolbars and status controls | Width in logical pixels, 1–256, default 8 |
| Flexible space | Toolbars and status controls | Share remaining width equally. Never displace required indicators |
| Dropdown | Toolbar and status controls | Titled button with an icon and a child popup |
| Menu or submenu | Menu bar or popup | Menu bar accepts only named menus. Popup children may contain submenus |

Allow repeated structural elements. Reject duplicate command IDs within the same immediate container. Allow deliberate reuse across distinct menus. Reject empty titles, cycles, moving a parent into its descendant, illegal children and unsupported targets. Limit each target to 256 total items and four popup levels, counting the first popup as level one. A dropdown opens level one. Empty containers are allowed during editing and hidden in runtime. Provide a reason when insertion is rejected.

Keep every user-placed separator in the stored draft. Runtime first resolves eligibility and removes invisible commands and empty containers, then hides leading, trailing and consecutive separators. Spacers alone do not count as content. Disabled visible commands do count. For example, Start | hidden | Stop renders as Start | Stop. Hiding Stop leaves Start alone. A later visibility change restores the intended layout. Never generate separators from catalog categories.

## Plugin default placement

Proposed SDK contract for `PluginHost::contribute()`. Registration makes a command
available in the catalog. A separate contribution requests a position in a factory
layout. Plugins can target only existing application-owned surfaces and menu
containers. Creating plugin-owned toolbars, status bars or menus is out of scope.

Example after registering the command with both target capabilities

```cpp
host->contribute({
    .target = Target::TerminalToolbar,
    .command = "Console.Environment.Refresh",
    .after = "Terminal.Restart",
    .order = 10
});

host->contribute({
    .target = Target::MainMenu,
    .menu = "terminal",
    .command = "Console.Environment.Refresh",
    .before = "Terminal.Settings"
});
```

### Registration and validation

- Register on the GUI thread during provider startup. The host derives provider
  identity from the registration context and copies placement data. Return an
  owned registration handle tracked by the plugin registration owner. Failure
  reports the offending command, target and reason without partial insertion.
- Declare one placement per call. Target values are MainToolbar, TerminalToolbar,
  DetachedTerminalToolbar, TerminalStatusBar, DetachedTerminalStatusBar,
  MainMenu, TerminalTabMenu and TerminalDisplayMenu. TerminalToolbar and
  TerminalStatusBar refer to embedded groups. Detached targets opt in separately.
  A placement never changes surface visibility or grants command capabilities.
- Require an existing command owned by the caller and eligible for the target.
  MainMenu requires a stable built-in menu ID. Context menus default to their
  root and may name an existing submenu. Reject menu IDs on strips, unknown
  containers, structural items, duplicate placements in the same container and
  conflicts with an existing factory entry. Different containers may reuse a command.
- Accept at most one of `before` and `after`. Anchors are stable command IDs in
  the same factory container. Reject self-reference and known cross-container
  references. An anchor may belong to another provider. Omit both for the
  container's default insertion point. Signed integer `order` defaults to zero.

### Resolution and user control

1. Compose each default from its built-in template and active contributions.
   Resolve anchors before visibility filtering. Preserve built-in order and
   explicit separators. The tab menu insertion point precedes the final Close
   section. Other containers append by default. Keep reserved status regions intact.
2. Resolve anchored chains recursively. Sort siblings on the same side of an
   anchor by ascending order, provider ID and command ID using case-sensitive
   ordinal comparison. Emit before siblings, the anchor, then after siblings.
   Order is independent of plugin load order and translated labels.
3. For an absent anchor, use the default insertion point and retry on catalog
   changes. For a cycle, ignore anchor edges within that cycle and place its
   members at the default insertion point in the same deterministic order.
   Report unresolved anchors and cycles once per affected composition.
   Use identical composition for preview, runtime and Restore defaults.
4. Only targets without an override follow changes to defaults. The first
   manual edit snapshots the composed item list for that target in the draft.
   Explicitly empty lists remain empty. Opening the designer, editing a different
   target or applying unrelated settings must not freeze inherited defaults.
   Never inject a new command into an edited draft or customized layout.
5. On unload or startup rollback, revoke placements before releasing commands.
   Recompose inherited targets and preserve unavailable references in custom
   layouts and drafts. Reload restores those references in place. A manually
   removed item stays removed. Page reset restores inheritance on Apply using
   the current providers. Cancel leaves the previous override intact.

### Acceptance cases

Exercise reversed load order, equal priorities, chained and missing anchors,
cycles, invalid targets, foreign commands, failed registration rollback and
unload while a popup is open. Verify distinct embedded and detached layouts,
catalog-only commands, an explicitly empty toolbar, manual deletion, restart,
page reset, undo and Cancel. Check that layout changes never add shortcut
bindings or run plugin commands.

## Ownership and persistence

- Core retains CommandRegistry, CommandShortcuts and provider lifetime contracts. Register stable IDs and presentation metadata once. Keep translated titles, shortcuts, icons, enablement and checked state out of persisted command references.
- App owns the surface catalog, layout model, editing controller, validation, defaults and Qt adapters. Extend the existing settings editor registration and App CMake target. Use Qt item models, undo commands and native toolbars, menus and status bars. Keep Core independent of App.
- Resolve the same ordered model for preview and runtime. Use inert preview actions and existing host-bound actions at runtime. One shortcut binding per command and window. Do not copy accelerators onto menu proxies. Preserve terminal UUID, active group, plugin lifetime and window checks at dispatch.
- Keep retry, processing fault, connection information and transient messages in reserved status regions. They remain visible and usable with empty control layouts. Preserve standard terminal selection, clipboard, mouse reporting and tab close behavior.
- Keep recent workspaces and sessions dynamic through the existing registered slot IDs. Preserve provider order and runtime labels. Do not store paths or snapshots of menu contents. Plugin registration updates the catalog without silently appending items to customized layouts. Preserve unavailable IDs, positions and nested children across unload, Apply and restart. Restore them on re-registration. Release provider-owned UI before unloading.
- Replace the four selector arrays at ui/terminalGroups/{embedded,secondary}/{toolbar,status} with ordered item arrays. Add ui/mainToolbar and ui/menus/{main,terminalTab,terminalDisplay}. Keep all paths relative to application settings. Use the existing versioned YAML settings envelope and atomic settings owner. Do not introduce a separate layout file, legacy selector parser or migration. Prepare disposable development fixtures separately.
- Missing target means factory defaults. An explicit empty list means no user items. Restore defaults removes overrides only for the current page, is undoable before Apply and leaves other pages untouched. Show the affected targets. Factory layouts expand the existing command order explicitly, with separators stored as items. Keep Close view at the end of the default tab menu.
- Apply validates all affected drafts, checks concurrent changes, prepares candidate layouts and commits through the existing settings transaction. Failed validation or write keeps the live layout and pending draft intact. Reject invalid saved targets with a diagnostic and safe defaults without rewriting unrelated settings. Defer replacing open popups until they close. Successful Apply refreshes existing and future windows and resets the undo baseline. OK applies and closes on success. Cancel discards only edits since the last Apply.

Example of a toolbar field value inside settings content

```yaml
toolbar:
  - {kind: command, id: Terminal.Start}
  - {kind: command, id: Terminal.Stop}
  - {kind: command, id: Terminal.Restart}
  - {kind: separator}
  - {kind: command, id: Terminal.LocalEcho}
  - {kind: space, width: 8}
  - {kind: stretch}
  - kind: dropdown
    title: Tools
    icon: sliders-horizontal
    children:
      - {kind: command, id: Terminal.Settings}
      - {kind: command, id: Terminal.ClearScreen}
```

Menu containers use kind: menu, title and children. Built-in menu titles resolve through stable menu IDs and translated defaults. User-defined titles are plain text. Internal draft identity is independent of row position, title and command ID.

## Acceptance

Use synthetic commands and terminal fixtures. Compare the preview against the applied surface in main, split and detached windows at 100%, 150% and 200% Windows scaling, light and dark palettes, narrow widths and long Unicode titles. Check focus, keyboard navigation, one-shot shortcut dispatch, drag cancellation, separator normalization, empty layouts, stale targets, plugin unload during drag, missing providers, late registration, malformed input, failed writes, reopening and page-local reset. Verify that preview interaction triggers zero live actions. Record outcomes and limitations here before closing the milestone.
