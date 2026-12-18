# Workspaces and sessions

A workspace is a chosen file independent of application configuration. It owns the session catalog, recent sessions, processing favorites and reusable processor definitions. Processor files live under `<workspace-file>.d/processors/`.

## Save and restore sessions

Sessions have stable IDs and mutable names. Each session.yaml stores terminals, settings and layout. Catalog removal does not delete files. Exit and workspace replacement save the active session; reopening restores the last session and resumes requested connections, including pending retries. **Close session** saves the session and clears automatic restoration for that workspace.

## Close a terminal view

**Close view** disconnects one terminal and clears its connection request. Its saved definition remains in the session. Reopening the session restores that view disconnected.

## Inherit settings

Application defaults are overridden by workspace, session and terminal settings. Reset removes a local override rather than copying inherited values.

## Related topics

- [Terminal windows](help:terminal)
- [Settings](help:settings)
