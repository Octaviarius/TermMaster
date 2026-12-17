# Local console terminal

The ConsoleTerminal SHARED plugin registers the `console` terminal type, launch
settings, an environment editor and icon actions in the Terminal menu/toolbar.
It uses the common project-owned terminal display and input encoder. It does not
introduce another terminal emulator or a background service.

## Launch and lifecycle

Terminal РІвЂ вЂ™ New console creates a disconnected session object. Start launches
the configured executable; Stop terminates the owned process tree; Restart closes
and launches it again. Terminal settings contain the executable, a YAML argument
array, working directory and environment overrides. An empty executable selects
PowerShell 7, Windows PowerShell or cmd on Windows, and `$SHELL` or `/bin/sh` on
Unix. Installed bash, ash and other shells can be selected by executable/path.
The shell executable uses the shared `filePath` x-widget: an editable text field
and small icon-only chooser, with completion for common platform commands. Windows suggestions include `pwsh.exe`,
`powershell.exe`, `cmd.exe`, `wsl.exe`, `bash.exe`, `sh.exe` and `ash.exe`; Unix
suggestions include `bash`, `sh`, `zsh`, `fish`, `dash`, `ash` and `pwsh`.
Suggestions do not imply installation. Any executable or script path can be entered
manually, including commands that may become available later. Empty input retains
automatic shell selection. The same descriptor/editor is used for scoped defaults,
terminal settings and terminal creation. Loading a value does not create an override.
Arguments are separate strings, not a command line parsed by the application.
Windows `.bat`/`.cmd` files use cmd; `.ps1` files use PowerShell `-File` without
changing execution policy. Batch paths/arguments reject quotes, percent signs
and line breaks because cmd cannot represent arbitrary literal argv.

Windows uses ConPTY with a job object. Redirected parent standard handles are
explicitly suppressed so the child attaches to ConPTY even when the application
was launched from an IDE or a redirected console. Unix uses a PTY, controlling terminal and
owned process group. A Unix descendant that deliberately creates a detached
session can escape process-group ownership. Resize events carry character-cell
geometry to the backend. Native workers handle byte I/O; callbacks and widgets
remain on the GUI thread. Both input/output queues are bounded to 1 MiB and writes
report accepted bytes separately from completed writes. Close cancels work and
joins workers before plugin unloading. The final received bytes precede the
natural-exit callback. A normal process exit clears connection intent, reports the
exit code in the tab tooltip and does not automatically relaunch the process.
Serial automatic reconnection remains enabled independently.

## Environment

The `consoleEnvironment` x-widget is a table editor with inherited values,
explicit overrides and removed variables. Editing an inherited value creates an
override. Add, remove and reset operate on the draft; Apply persists through the
existing settings owner. Only explicit overrides are saved. A null removes a
variable; an empty string preserves an empty value. Windows names compare without
case; Unix names are case-sensitive. Values are validated before process creation.
Application, workspace, session and terminal layers supply ordinary settings
inheritance. The environment baseline itself is never persisted or logged.

Each launch reads the user environment again and applies effective overrides.
Windows uses CreateEnvironmentBlock with inheritance disabled, including current
user/machine environment definitions rather than the development toolchain's
stale process environment. Unix uses the application's process environment;
arbitrary shell startup files are not executed for environment discovery.

Two commands are available:

- **Refresh user environment for next launch** refreshes open editor baselines
  without modifying overrides, marking drafts dirty or stopping running shells.
- **Refresh user environment and restart console** refreshes baselines and
  explicitly stops/starts the selected local console with the latest environment.

A running process's environment cannot be universally replaced from outside.
The first command therefore applies refreshed values to future launches; it does
not inject shell-specific commands into a running shell. Shell profile scripts may
further change the child environment. Restart terminates processes owned by that
terminal. Environment editing does not write the user's OS environment settings.

## Administrator shells on Windows

The terminal-local `transport/runAsAdministrator` checkbox defaults to false.
An explicit administrator launch from a standard application offers a full
restart via UAC. The new process retains elevation until exit. Plugins and
scripts in that process share those rights. See the [launch matrix](#windows-console-privileges)
and [restart constraints](#app-41-implementation-and-verification).

When the application is elevated, an unchecked console runs through a
standard one-shot `Helpers/ConsoleHost.exe` started by Windows Explorer.
The desktop shell receives only the helper path and generated handshake
arguments. Before sending the configuration, Termaster verifies the pipe
client PID, executable path, Windows session, desktop account SID, standard
token and nonce. The helper also rejects elevation in standard mode.
If desktop automation or verification fails, launch fails closed.

ConsoleHost is a one-shot QCoreApplication endpoint, not a service. It owns the
existing native ConPTY implementation and job/process tree. The main application
uses a bounded local named-pipe protocol for configuration, bytes, geometry,
completed writes and exit status. Both endpoints check the peer process ID; a
fresh random nonce authenticates the helper before configuration is transmitted.
The command line contains pipe/nonce/PID tokens, not shell arguments or environment
values. Standalone SDK consumers requesting elevation from a standard process
can launch the helper via runas and retain the ShellExecuteEx process handle.

The helper verifies token elevation before accepting production work. It exits on
channel closure or parent death, terminates its owned shell tree and drains native
workers. Data output pauses native reading under IPC backpressure; input has a
1 MiB outstanding-byte credit and completion acknowledges native writes rather than
pipe buffering. Frames, receive buffers and pending queues have explicit limits.
A separate `--test-mode` runs the same host at the caller's existing privilege level
for deterministic tests; the production launcher never passes that option.

Each launch reads its shell account's environment and applies the saved
explicit overrides. If UAC selects another account, its environment and executable
search paths may differ from the initiating user's environment editor preview.
Environment refresh without restart still leaves running shells unchanged.

Building ConsoleTerminal also builds ConsoleHost and copies its Qt Core/Network
runtime into `Helpers/`. Deploy that folder beside the application. Its runtime
DLLs stay outside plugin discovery, and the helper does not depend on a development
Qt/MSVC PATH inherited through UAC. No elevated acceptance is part of default tests.
The Windows consent dialog and a real elevated token require separate manual
acceptance; automated IPC tests launch the helper without requesting elevation.

## Windows console privileges

Each local console owns its **Run as administrator** checkbox. Editing or
saving the checkbox alone never prompts for UAC or changes a running shell.
Evaluate the saved choice at launch.

| Termaster at launch | Checkbox | Expected result |
| --- | --- | --- |
| Standard | Off | Launch as the original desktop user with standard rights. |
| Standard | On | Request UAC. On approval, elevate Termaster for the remainder of this run and launch an elevated shell. |
| Elevated | Off | Launch as the original desktop user with standard rights, even if a different administrator approved UAC. |
| Elevated | On | Launch an elevated shell without another UAC prompt. |

If consent is declined, keep Termaster running with standard rights and
leave the requested console stopped. Never silently substitute a different
privilege level. Other running consoles retain their own rights. Closing
the application ends the elevation lifetime. Persist the per-console choice
only. Never persist consent or credentials.

Show the application's current privilege level separately from console
status. Place a shield beside the terminal name on each tab whose running
shell is confirmed elevated. The tooltip reads **Running as administrator**.
Show no shield on a standard, stopped, failed or unverified console. Update
on start, exit and restart. Changing the checkbox alone leaves the indicator
unchanged. Verify mixed standard and elevated tabs in the same window.

## SDK and verification

HostedPlugin ABI version 4 adds host messages, optional device geometry,
reconnection policy and natural process-exit callbacks. Rebuild hosted plugins
against the current SDK; no compatibility aliases are provided.

`TERMASTER_BUILD_CONSOLE_TESTS=ON` enables the deterministic native ConsoleChild
fixture, backend lifecycle/byte/resize/queue tests, environment validation/editor
tests and plugin registration/rollback tests. Fixtures are executable test inputs,
not production plugins. Application integration also launches PowerShell with
`-NoProfile -NonInteractive` (or `/bin/sh` on Unix), checks displayed output and
natural exit, and unloads the plugin. No serial hardware or external network is
used. Terminal protocol compatibility remains the subset documented in
[terminal emulation](terminal-emulation.md).

Windows verification with Qt 6.12 / MSVC 2022: the Debug application and both
production plugins build, and all 20 CTest suites pass. The native fixture covers
actual console handles, byte input/output, UTF-8, argv quoting, environment
application, resize, natural exit, output draining, partial queued writes,
blocked-write cancellation, child-tree shutdown and batch paths with spaces.
Application acceptance displays output from a real profile-free PowerShell child,
observes exit code 7, and unloads terminal/settings factories. The environment
editor was rendered with the Windows Qt platform at 100% and 200% scaling; its
[1280 × 800 capture](images/local-console/ConsoleEnvironment.png) contains only
synthetic environment values. The POSIX implementation has not been built or run
on this Windows host.

The shared path input preserves platform suggestions through text completion,
arbitrary manual paths, empty/automatic values and unchanged draft loading.
Program NUL validation remains part of the console schema. Current SET-39 captures
and verification are recorded in the settings-form documentation.

Administrator-host verification adds bounded/fragmented protocol checks and an
actual helper/ConPTY round trip at the test process's existing privilege level.
All 25 Debug CTest suites passed, including UTF-8, resize, output backpressure,
write credit, invalid authentication, cancellation, reentrant owner replacement
and reopen from Closed. The helper also starts with PATH removed, using its
private runtime folder. No UAC prompt or real elevated-token acceptance was run.

The native 1280 × 800 settings capture includes the editable dropdown and the
administrator flag in the generated Launch group. Environment fields were filtered
out before capture; the preview edits only a draft and never starts a shell or UAC.

Future process-pipe terminals and existing-process attachment options are recorded
in [process terminal planning](process-terminal.md). Implementation remains planned
and requires a separate start instruction.

## Intermittent acceptance observation (2026-11-09)

During the FLOW-8 names/flip full Debug suite, ConsoleElevationTests terminated
with Windows heap-corruption status 0xc0000374 after reporting the received row of
ownerReleaseInCallback as passed. The earlier full suite passed. One immediate
isolated rerun and three subsequent isolated runs passed all ten cases without
skips. The cause is not confirmed. The target does not link Core and its console
implementation and test sources were unchanged in FLOW-8. Review identified a
possible existing socket/event-dispatch lifetime hazard when a received callback
releases the device owner, but no crash dump establishes that as the cause.
No console source change is included with the processing/editor feature.
## Socket notification lifetime fix (2026-11-10)

A debugger reproduction of `ConsoleElevationTests::ownerReleaseInCallback`
detected a freed heap block modified before `ElevatedConsoleDevice::_cleanup`
returned from socket shutdown. Direct local-socket/server notification handlers
could invoke application callbacks that released the last device owner. Its
QObject child socket was then destroyed while Qt's native notification stack
still used it; calling `deleteLater()` did not protect a child whose parent was
being destroyed.

Server acceptance, socket reads and disconnect handling now use context-bound
queued connections. Device ownership remains valid through protocol dispatch;
generation guards ignore stale socket notifications after close/reopen.
Disconnect handling drains complete final frames before reporting unexpected
closure. Child ownership and synchronous transport shutdown remain intact, so no
socket or plugin callback is left alive after its owning device is destroyed.

Regression coverage includes replacing the device from Open, received, Closed
and Failed callbacks, plus application-process exit with an active console and
an open duplex Inplace editor containing a Pattern Framer draft. These use an
isolated workspace and the existing-privilege helper path, without UAC or real
serial/network endpoints. Ten repeated owner-release runs passed all four
callback scenarios after the fix.
Acceptance: the complete Qt 6.12.0 / MSVC x64 Debug build and all 49 CTest suites
passed. A repeat of the original debugger owner-release reproduction passed
without the earlier freed-block modification report. Release and actual elevated
UAC acceptance were not run.

## TERM-48. Local console resize

On Windows, each change in the number of visible rows or columns updates
the terminal grid and emits terminalSizeChanged during the drag. Changes
that keep the same cell dimensions require no notification. The native
worker waits on process exit and an auto-reset resize event. It reads
the latest requested dimensions under the queue lock and calls
ConptyResizePseudoConsole outside the lock. Pending requests can coalesce
while the worker is busy. No timer or frame-release event gates resizing.

Windows builds use the pinned [Microsoft ConPTY package](https://www.nuget.org/packages/Microsoft.Windows.Console.ConPTY/1.25.261109001)
from components/ConPTY. The system host tested on Windows 11 repainted
the visible page after each resize. Old frames could arrive after a newer
width had already taken effect, causing extra line wraps and duplicate
scrollback. The packaged host streams VT output and leaves ordinary text
reflow to the terminal. The transport forwards all output, including
application-initiated redraws.

CMake checks the package SHA-256 and extracts the target architecture
offline. Deploy conpty.dll and OpenConsole.exe together beside Termaster.exe
and beside Helpers/ConsoleHost.exe. Keep both pairs outside plugin discovery.
The package supplies the Windows console host and transport API. Termaster
continues to own the parser, history, cursor and rendering.

The minimum width is two cells to accommodate wide glyphs.
TerminalScreen rewraps mutable primary rows at the new width. It joins
soft wraps, keeps explicit breaks and moves overflow
through the existing history and recording boundary. The cursor and saved
cursor follow their source cells within the retained grid. A pending wrap
keeps the insertion point after the last printed glyph. Frozen history
does not participate in the rewrite. The alternate buffer keeps its fixed
VT grid behavior. Serial, socket and disconnected views retain the existing
resize policy.

### Resize verification

The [window test](../tools/tests/App/AppTests.cpp) checks live cursor and
size updates between WM_ENTERSIZEMOVE and WM_EXITSIZEMOVE, including
input during the drag and no duplicate notification on release.
The [ConPTY regression](../tools/tests/Console/ConsoleDeviceTests.cpp)
compares a 55-line transcript at every step of a 20-step drag. A child
process reads WINDOW_BUFFER_SIZE_EVENT and reports its actual grid at
intermediate, narrow and restored sizes. The test also checks UTF-8 output
after restoration. [Screen tests](../tools/tests/TerminalDisplay/TerminalScreenTests.cpp)
cover history limits, committed text, pending wraps, wide glyphs, combining
marks, color, saved cursor and a redraw starting inside a logical line.

A Windows cmd.exe help probe compared logical text before, during and
after three 35-step drags at each of three requested step intervals
(0, 2 and 14 ms). All 36 samples retained the same 5,604 characters.
The previous system-host run grew to 7,851 characters at 2 ms.

Both window and child tests passed on Windows x64 at 100%, 125%, 150%
and 200% scaling. Ten additional child runs passed at 125%. All 73 Release
CTest suites passed with 15 skipped cases. The helper ran in test mode
without elevation. Actual UAC and other architectures were not exercised.

### APP-41 implementation and verification

An explicit administrator request in a standard Windows instance offers to
restart the complete application through ShellExecuteExW with the runas verb.
The warning covers plugins, scripts and loss of in-memory screen history.
Settings and source editors, active connections, pending sends, command drafts
and pending processing properties block restart. Refusal leaves the original
process open. Startup restoration alone never requests UAC.

The handoff specifies the workspace path and terminal UUID. It carries no
credentials or consent. The elevated application opens the workspace, restores
the session and checks the requested console ID, type and saved checkbox.
Elevation lasts until exit. Launch success does not confirm workspace recovery.
An administrator using another account must have access to the workspace and
uses that account's application settings. A live ConPTY cannot transfer to the
replacement GUI. Stop existing connections before the first elevated launch.

Release tests checked Unicode paths, invalid IDs and rejection by a standard
or unverified process. Real approval, cancellation, recovery and repeat launches
require a separately authorized interactive Windows run.

### TERM-53 shell identity

The saved administrator choice must be local to the console. For an unchecked
launch from an elevated process, use the standard account of the current
Windows desktop shell in the same session and build that account's environment.
Verify the suspended child account, session and elevation before resuming.
Fail closed if the standard desktop identity cannot be established.
The one-shot host remains available for standalone SDK callers. A verified
shell status is propagated across the transport worker in hosted ABI 15.0.

Release coverage includes standard ConPTY, environment validation, worker
state transitions, simulated helper traffic and hidden parent overrides.
UAC and cross-account launches remain outside automated acceptance.

UI-55 marks elevated application windows in their titles. A separate shield
and accessible tooltip appear on verified running administrator shells only.
Windows tests checked simulated mixed tabs, exit and restart, ordinary console
lifecycle and caption geometry. These checks did not request elevation.

### Interactive Windows verification

Build ConsoleUacProbe explicitly. Stage the executable with its matching Qt
runtime, Helpers directory, ConPTY files and only ConsoleTerminal.dll inside
fixture. Run ConsoleUacProbe.exe --interactive-uac from a standard desktop
in a trusted directory. Each invocation creates a separate UacTest directory
beside the executable. The probe confirms its own application dialog for
this isolated fixture. Windows controls the actual UAC decision. Inspect
result.txt after the replacement process exits. No CTest requests elevation.

Windows 11 x64 Release testing reproduced a failed direct lower-rights
ConPTY launch and a workspace log collision. The final desktop-host run
opened a standard shell, stopped it, relaunched after UAC, restored the
session and displayed a shield. A standard shell then ran alongside the
elevated shell. A second administrator shell opened without another UAC
and its shield disappeared on stop. No log collision remained. The separate
desktopShell test passed with TERMASTER_TEST_DESKTOP_SHELL=1. Testing with
another administrator account remains open.
