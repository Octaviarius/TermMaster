# Settings and inheritance

Open the window for the values you want to change.

Hold **Ctrl** and turn the mouse wheel over a number field, slider or closed drop-down to change its value without clicking. Release **Ctrl** to scroll the page.

## Choose a settings window

- **Tools → Settings** sets application defaults. Environment contains shortcuts, plugins and logging. Interface controls the theme, toolbars, menus and status bars.
- **File → Workspace settings** overrides defaults for the current workspace. Processing opens the processor catalog and the shared favorites list.
- **Session → Session settings** changes the defaults for terminals in this session.
- **Terminal → Settings** edits the selected terminal. Connections → General changes its name or type. Only the chosen type has a connection page. Processing → Lineflow edits the selected terminal's processing configuration.

## Find a setting

In the left tree, choose a category and page. Search narrows the tree and the fields on the page. Clearing the search restores the rows and keeps your edits. Press **F1** on a field to see its schema reference.

## Inheritance and reset

The label beside a field identifies the source of its value. Editing creates an override in this window, even when the new value equals the inherited value. The arrow removes that override and reveals the value from the next applicable source.

**Restore defaults** affects the current page, including its applicable rows hidden by search. It restores factory defaults in Application and removes local overrides where inheritance is available. It leaves other pages and catalog entries alone.

## Save or discard edits

**Apply** saves changes across the window. **OK** saves and closes it. **Cancel** discards edits made since the last successful Apply. If a save fails, correct the reported cause and retry. Resolve conflicting edits before applying the same setting from another window.

## Common tasks

- Use **Terminal → Font & Colors** for the font and preview. Screen controls the cursor, wrapping and scrollback. Input and Sending have separate pages.
- In Workspace settings, open **Connections → Serial Port**. Enter a custom baud rate and choose **Add**. Use × to remove a suggestion. The serial editor also accepts valid rates outside the list.
- In Terminal settings, switching the connection type keeps the other types' drafts until you finish editing. Only the selected type is applied. Start the new connection explicitly after changing type.
- In Lineflow, **Use changes** transfers edits to the terminal settings draft. Apply the window to save them. Bypass retains the diagram.

## Choose a theme and widget style

Open **Interface → Appearance** in Application or Workspace settings. Choose **Follow system**, **Light**, **Dark** or a named palette under **Theme**. The workspace inherits the application theme until you override it. Use the reset arrow beside **Theme** to resume inheritance. **Follow system** explicitly tracks the operating system even when the application uses a fixed theme.

Try **Tokyo Night** for blue tones, **Nord** for a cool gray background, **Gruvbox Light** for warm paper tones or **Catppuccin Latte** for a pastel interface. The VS Code collection includes **Dark 2026**, **Light 2026**, **Monokai**, **Quiet Light**, **Abyss** and both **High Contrast** variants. Named palettes change window, panel, text, link, accent and selection colors. They keep your fonts and terminal colors.

To add a palette, copy an existing YAML file in **themes** beside **Termaster.exe**. Give the copy a unique filename, change its name and colors, then restart Termaster. Keep the filename stable once selected. The **styles** directory is for Qt plugins.

**Widget style** controls the shape and spacing of buttons, tabs and other controls. Select **Platform default** or an available Qt style such as **Fusion**. The workspace inherits each choice independently, so changing only the theme keeps the application style.

Preview both choices across all open windows as you edit. Switching pages temporarily restores the saved appearance. Return to **Appearance** to preview your draft again. Choose **Apply** or **OK** to save, or **Cancel** to discard changes since the last apply. Workspace overrides take precedence again when the preview ends.

Closing the workspace restores the application theme and style. **Terminal → Font & Colors** controls terminal text and background independently.

## Customize the interface

1. Open **Tools → Settings → Interface**. Choose **Toolbars**, **Menus** or **Status Bars**, then choose the target above the editor. Right-click a strip and choose **Customize…** to open its settings directly.
2. Select a group on the right. Search on the left by name, command ID or shortcut. Double-click an action to add it. A check mark means the action is already assigned.
3. Drag an action to another group or reorder it with **Alt+Up** and **Alt+Down**. Use **Add group** to separate a run of buttons. A separator appears automatically between visible groups.
4. Use **F2** to rename a group or **Alt+H** to hide or show it. Removing an action leaves the command and its shortcut available. Missing plugin actions keep their positions.
5. Check the preview and choose **Apply**. The preview never runs a command. **Restore defaults** resets the layouts on this page to the current plugin defaults.

The main toolbar starts hidden. Enable it with **View → Toolbar**. Embedded and detached terminals have independent toolbar and status layouts. Hiding buttons leaves connection messages and error details available.

## Related topics

- [Terminal windows and input](help:terminal)
- [Processing](help:processing)
