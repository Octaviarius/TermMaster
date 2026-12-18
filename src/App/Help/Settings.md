# Settings and inheritance

Open the window for the values you want to change.

## Choose a settings window

- **Tools → Settings** sets application defaults. Environment contains shortcuts, plugins and logging. Interface controls toolbars and status bars.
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
- In Interface, add and reorder controls for embedded or secondary windows. Empty lists hide the configured buttons. Unavailable plugin selectors remain stored.

## Related topics

- [Terminal windows and input](help:terminal)
- [Processing](help:processing)
