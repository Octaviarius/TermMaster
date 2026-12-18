# Termaster reference

Find a task, inspect a setting, or build your own processor. All installed documentation is available offline.

## Start here

- [Workspaces and sessions](help:workspace) — organize terminals and restore a saved layout.
- [Terminal windows and input](help:terminal) — connections, tabs, splits and keyboard input.
- [Keyboard shortcuts](help:shortcuts) — application commands and terminal key handling.
- [Settings and inheritance](help:settings) — local overrides, defaults and applying drafts.

## Work with data

- [Packet processing](help:processing) — packet boundaries and execution.
- [Lineflow editor](help:processing.lineflow) — build processing diagrams.
- [Processor parameter reference](help:processing.nodes) — settings for each native node.
- [Boundary recording](help:processing.boundaries) — Device and Terminal recording.

## Write processors

- [Python Codeflow](help:processing.codeflow) — complete API, execution, testing and recipes. Requires the installed Python processor module.
- [Widget catalogue](help:developer.widgets) — every built-in editor, its options, examples and live previews.
- [Create a processor plugin](help:developer.processor) — an end-to-end C++ plugin tutorial.
- [Build native Lineflow nodes](help:developer.nodesdk) covers C++ registration, packet tests, asynchronous output and deployment.
- [Author a Python module](help:processing.codeflow.authoring) covers local checks, publication and background producers.

## Use this reference

- Select a topic in **Contents** or press **Ctrl+K** and Enter to search across installed packages.
- Press **Ctrl+F** to search the current page. **Back** and **Forward** follow your reading history.
- Press **F1** on a setting or selected Lineflow node to open its reference.

## Adjust the view

Use the left and right panel buttons to hide or restore the contents and example panes. The example button is available on interactive pages. Drag the separators to resize the article and example panes. Press **Ctrl++** or **Ctrl+-** to change the text size. Maximize the window from the title bar or press **F11** for full screen.

## Try an example

Example controls use isolated drafts. Changes leave your settings untouched. Help never executes example code, starts connections or runs processors. Installed plugin documentation remains available even when the plugin is disabled.


On the [file path page](help:widget.filePath), switch between **Python** and **YAML** to compare the property declaration with the form descriptor. The copy button copies the selected example. Switching tabs keeps the preview draft.

![Contents, article, isolated file path editor and code tabs](Images/HelpWindow.png)
