# Editor, testing and publication

Edit, check and test Python source, then save or apply the intended revision.

![Source editor with shared path inputs](Images/SourceEditor-100.png)

Source occupies the main pane; Properties, Ports and Execution occupy the right
inspector. Input/Output/Diagnostics use the lower splitter. Editing provides line
numbers, Python highlighting, indentation, bracket matching, Ctrl+/ comments,
Ctrl+F find, Ctrl+H replace, zoom and clickable traceback locations. Language-server
completion is not implemented.

## Actions and testing

| Action | Effect |
| --- | --- |
| Check | Imports source in a separate helper and refreshes Properties and Ports without publishing |
| Test | Separate synthetic instance with selected mode, parameters and lane |
| Save / Ctrl+S | Atomic source save with external-change detection; inline updates diagram draft |
| Apply | Checks, saves and publishes a reusable workspace definition |
| Stop | Cancels active editor check/test and controls affected processing through App |
| Restart | Restarts affected processing through App without owning terminal transport |

Check executes module imports, not just syntax validation. A checked script may
still fail at startup or in a handler. Test never exercises terminal transport.
Inspect packet boundaries, counts and ports as well as text. Use HEX for 00 FF,
explicit empty input and paired Rx/Tx selection. UTF-8/Latin-1 modes choose an
explicit encoding boundary.

Changing a source file does not silently activate it. Check again and Apply the
intended revision. Published external source is checked against its saved digest;
drift requires a new checked revision.

## External files and partial failure

Browsing an external file does not copy it into the workspace. Selection commits
only after discard confirmation and successful bounded read/load. Cancellation or
rejection retains the previous file and draft. Save detects concurrent disk changes
instead of silently overwriting them. Preserve/reconcile the external edits, load
the intended version and Check again.

Source save and catalog publication are separate operations, not a cross-file
transaction. A source save can succeed while publication fails; the partial result
is reported. Correct the concrete workspace/catalog failure and Apply again.
Catalog documents live under `<workspace-file>.d/processors/` with source snapshot,
digest and checked metadata. Workspace opening does not install packages/environments.

## Inline occurrence

![Inline occurrence header](Images/InlineSourceHeader-100.png)

Open by double-click, the node's editor button or **Edit source…** in its
properties. The chosen variant fixes topology; its name is read-only in the source
header.

The inline toolbar has three buttons. **Save** (Ctrl+S) checks the source and
updates the diagram draft. **Check** (Ctrl+Enter) refreshes properties and ports.
**Test** (Ctrl+T) runs a sample packet. During a check or test, **Stop** replaces
**Test**. Press F1 for help. Ctrl+Shift+Enter also saves to the draft.

Apply the outer diagram to persist changes. Occurrences remain independent.
Declared Node dependencies
require a published workspace Codeflow.
