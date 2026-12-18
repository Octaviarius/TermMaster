# Local console

Windows uses ConPTY for interactive consoles.

## Configure a console

In the selected terminal's **Connections → Local Console** page, choose the executable, arguments, working directory and environment. The tab shows the executable filename. Hover for its configured path.

## Administrator access on Windows

**Run as administrator** belongs to this console. Changing the checkbox alone leaves the running process unchanged. Start the console explicitly to request elevation.

## Prepare for an administrator restart

The first approved request restarts Termaster with administrator rights until exit. Plugins and scripts also run with those rights. Only continue with trusted workspaces and plugins. Finish pending input and edits, close editors and stop active connections first. Termaster reopens the saved workspace and session. Screen history is lost. Declining the request leaves the original application open and the requested console stopped.

## Check console privileges

An elevated application shows **[Administrator]** in the window title. Each verified administrator shell has a shield on its tab. Further checked consoles start without another prompt. An unchecked console uses the standard Windows desktop account through a one-shot helper. If Termaster cannot verify that account or start the helper, the console stays stopped.

## Related topics

- [Terminal input](help:terminal)
- [Settings](help:settings)
