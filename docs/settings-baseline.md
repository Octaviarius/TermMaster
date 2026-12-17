# SET-42. Settings baseline

Snapshot before the [settings layout changes](settings-layout.md). A, W, S
and T stand for Application, Workspace, Session and the selected Terminal.
The two scope columns describe editing availability. A hidden existing value
must survive the change. A path is relative to the supplied settings node.
The application owns shortcuts, layout and logging (the latter below
`settings/logging`). Appearance and transport use the active overlay.
T stores local overrides in `objects/<id>/settings` in the session document.
Serial suggestions belong to the workspace alone. Treat the two transport
descriptors per backend as one logical field set. The 48 properties exclude
plugin management, name/type, the catalog and processing state.

## Existing fields and planned placement

Defaults are schema literals. The original property key links to the
validator at the baseline revision in the source tree. T requires a nonempty
serial port or socket host. The corresponding A/W/S defaults allow empty
strings. A required nonempty device must be supplied before applying a
terminal configuration even when its schema default is empty.

| Owner and property | Relative path | Default | Validation | Current | Planned | Page |
| --- | --- | --- | --- | --- | --- | --- |
| App [`assignments`](../src/App/Res/Shortcuts.yaml#L10) | `shortcuts` | `{}` | map of strings | A | A | Keyboard Shortcuts |
| App [`minimumLevel`](../src/App/Res/Logging.yaml#L14) | `minimumLevel` | `"info"` | string trace, debug, info, warning, error, critical | A | A | Logging |
| App [`console`](../src/App/Res/Logging.yaml#L20) | `console` | `false` | boolean | A | A | Logging |
| App [`file`](../src/App/Res/Logging.yaml#L25) | `file` | `true` | boolean | A | A | Logging |
| App [`maximumFileBytes`](../src/App/Res/Logging.yaml#L30) | `maximumFileBytes` | `2097152` | integer 4096..16777216 | A | A | Logging |
| App [`retainedFiles`](../src/App/Res/Logging.yaml#L37) | `retainedFiles` | `3` | integer 0..10 | A | A | Logging |
| App [`tagLevels`](../src/App/Res/Logging.yaml#L44) | `tagLevels` | `{}` | up to 64 valid tag/level pairs | A | A | Logging |
| App [`embeddedToolbar`](../src/App/Res/SettingsSchema.yaml#L14) | `ui/terminalGroups/embedded/toolbar` | `["group:connection", "command:Terminal.LocalEcho", "command:View.WrapLines", "group:settings"]` | up to 64 unique group or command selectors | A | A | Toolbars |
| App [`embeddedStatus`](../src/App/Res/SettingsSchema.yaml#L31) | `ui/terminalGroups/embedded/status` | `["command:Terminal.BufferedInput", "command:Terminal.SendFile", "command:Terminal.Processing"]` | up to 64 unique group or command selectors | A | A | Status Bars |
| App [`secondaryToolbar`](../src/App/Res/SettingsSchema.yaml#L48) | `ui/terminalGroups/secondary/toolbar` | `["group:connection", "command:Terminal.LocalEcho", "command:View.WrapLines", "group:settings"]` | up to 64 unique group or command selectors | A | A | Toolbars |
| App [`secondaryStatus`](../src/App/Res/SettingsSchema.yaml#L65) | `ui/terminalGroups/secondary/status` | `["command:Terminal.BufferedInput", "command:Terminal.SendFile", "command:Terminal.Processing"]` | up to 64 unique group or command selectors | A | A | Status Bars |
| App [`fontFamily`](../src/App/Res/TerminalAppearance.yaml#L33) | `appearance/fontFamily` | `"Consolas"` | string 1..128 | AWST | AWST | Font & Colors |
| App [`fontSize`](../src/App/Res/TerminalAppearance.yaml#L43) | `appearance/fontSize` | `12` | number 6..72 | AWST | AWST | Font & Colors |
| App [`foreground`](../src/App/Res/TerminalAppearance.yaml#L52) | `appearance/foreground` | `"#e5e7eb"` | hex RGB #rrggbb | AWST | AWST | Font & Colors |
| App [`background`](../src/App/Res/TerminalAppearance.yaml#L61) | `appearance/background` | `"#15191f"` | hex RGB #rrggbb | AWST | AWST | Font & Colors |
| App [`scrollback`](../src/App/Res/TerminalAppearance.yaml#L70) | `appearance/scrollbackLines` | `10000` | integer 100..100000 | AWST | AWST | Screen |
| App [`wrapLines`](../src/App/Res/TerminalAppearance.yaml#L79) | `appearance/wrapLines` | `true` | boolean | AWST | AWST | Screen |
| App [`cursorShape`](../src/App/Res/TerminalAppearance.yaml#L87) | `appearance/cursorShape` | `"terminal"` | string terminal, block, underline, bar | AWST | AWST | Screen |
| App [`localEcho`](../src/App/Res/TerminalAppearance.yaml#L103) | `input/localEcho` | `false` | boolean | AWST | AWST | Input |
| App [`inputMode`](../src/App/Res/TerminalAppearance.yaml#L110) | `input/mode` | `"interactive"` | string interactive, buffered | AWST | AWST | Input |
| App [`terminator`](../src/App/Res/TerminalAppearance.yaml#L119) | `input/terminator` | `"cr"` | string lf, crlf, http, cr, nul, none, custom | AWST | AWST | Sending |
| App [`customTerminator`](../src/App/Res/TerminalAppearance.yaml#L128) | `input/customTerminator` | `""` | string 0..1024 | AWST | AWST | Sending |
| App [`pastePolicy`](../src/App/Res/TerminalAppearance.yaml#L137) | `input/pastePolicy` | `"edit"` | string edit, immediate | AWST | AWST | Input |
| App [`disconnectedPolicy`](../src/App/Res/TerminalAppearance.yaml#L146) | `input/disconnectedPolicy` | `"reject"` | string reject, retain | AWST | AWST | Sending |
| App [`periodMs`](../src/App/Res/TerminalAppearance.yaml#L155) | `input/periodMs` | `1000` | integer 100..86400000 | AWST | AWST | Sending |
| App [`favorites`](../src/App/Res/TerminalAppearance.yaml#L164) | `input/favorites` | `[]` | up to 100 command objects | AWST | AWST | Favorite Commands |
| Serial [`portName`](../src/SerialTerminal/Resources/Settings.yaml#L15) | `transport/portName` | `""` | string 1..* | AWST | T | Serial Port |
| Serial [`baudRate`](../src/SerialTerminal/Resources/Settings.yaml#L24) | `transport/baudRate` | `115200` | integer 1..2147483647 | AWST | AWST | Serial Port |
| Serial [`dataBits`](../src/SerialTerminal/Resources/Settings.yaml#L34) | `transport/dataBits` | `8` | integer 5, 6, 7, 8 | AWST | AWST | Serial Port |
| Serial [`stopBits`](../src/SerialTerminal/Resources/Settings.yaml#L43) | `transport/stopBits` | `"1"` | string 1, 1.5, 2 | AWST | AWST | Serial Port |
| Serial [`parity`](../src/SerialTerminal/Resources/Settings.yaml#L52) | `transport/parity` | `"None"` | string None, Even, Odd, Space, Mark | AWST | AWST | Serial Port |
| Serial [`flowControl`](../src/SerialTerminal/Resources/Settings.yaml#L61) | `transport/flowControl` | `"None"` | string None, RTS/CTS, XON/XOFF | AWST | AWST | Serial Port |
| Serial [`dtr`](../src/SerialTerminal/Resources/Settings.yaml#L70) | `transport/dtr` | `false` | boolean | AWST | AWST | Serial Port |
| Serial [`rts`](../src/SerialTerminal/Resources/Settings.yaml#L78) | `transport/rts` | `false` | boolean | AWST | AWST | Serial Port |
| Socket [`protocol`](../src/SocketTerminal/Resources/Settings.yaml#L21) | `transport/protocol` | `"TCP"` | string TCP, UDP | AWST | AWST | Socket |
| Socket [`host`](../src/SocketTerminal/Resources/Settings.yaml#L31) | `transport/host` | `""` | string 1..253 | AWST | ST | Socket |
| Socket [`port`](../src/SocketTerminal/Resources/Settings.yaml#L42) | `transport/port` | `5000` | integer 1..65535 | AWST | WST | Socket |
| Socket [`bindAddress`](../src/SocketTerminal/Resources/Settings.yaml#L53) | `transport/bindAddress` | `""` | string 0..128 | AWST | WST | Socket |
| Socket [`bindPort`](../src/SocketTerminal/Resources/Settings.yaml#L63) | `transport/bindPort` | `0` | integer 0..65535 | AWST | T | Socket |
| Socket [`connectTimeoutMs`](../src/SocketTerminal/Resources/Settings.yaml#L74) | `transport/connectTimeoutMs` | `10000` | integer 100..300000 | AWST | AWST | Socket |
| Socket [`keepAlive`](../src/SocketTerminal/Resources/Settings.yaml#L85) | `transport/keepAlive` | `true` | boolean | AWST | AWST | Socket |
| Socket [`noDelay`](../src/SocketTerminal/Resources/Settings.yaml#L94) | `transport/noDelay` | `true` | boolean | AWST | AWST | Socket |
| Console [`program`](../src/ConsoleTerminal/Resources/Settings.yaml#L17) | `transport/program` | `""` | string up to 32767, no NUL | AWST | AWST | Local Console |
| Console [`arguments`](../src/ConsoleTerminal/Resources/Settings.yaml#L34) | `transport/arguments` | `[]` | up to 256 strings of at most 32767 characters | AWST | AWST | Local Console |
| Console [`workingDirectory`](../src/ConsoleTerminal/Resources/Settings.yaml#L47) | `transport/workingDirectory` | `""` | string 0..32767 | AWST | WST | Local Console |
| Console [`environment`](../src/ConsoleTerminal/Resources/Settings.yaml#L57) | `transport/environment` | `{}` | up to 1024 name/string or null pairs | AWST | AWST | Local Console |
| Console [`runAsAdministrator`](../src/ConsoleTerminal/Resources/Settings.yaml#L73) | `transport/runAsAdministrator` | `false` | boolean | AWST | T | Local Console |
| Serial [`baudRates`](../src/SerialTerminal/Resources/WorkspaceSettings.yaml#L10) | `serial/baudRates` | `[]` | up to 256 unique integers 1..2147483647 | W | W | Serial Port |

Seven scope changes narrow editing to a concrete device, endpoint, working
directory or console privilege choice. Keep the existing validation constraints
inside each eligible context. The serial form round-trip test changes baud
rate through SettingsFormModel, saves and reloads the document, and checks a
quoted unknown transport value and an unavailable sibling plugin.

## Navigation measurements

Windows Release, Qt 6.12 MSVC x64, native scale 1, three isolated terminal
plugins. Run the [probe](settings-performance.md#reproduction) with four
cycles and the optional final argument `--navigation-only`, once per
starting offset 0 through 3 in fresh processes. Use the disconnected COM999
fixture and temporary workspace. Values are median / nearest-rank p95
milliseconds through the first paint, pooled by operation. Counts appear in
parentheses. First open is round zero for each scope. Page and repeat are
the two passes within each window. Typing covers font and baud.

| Scope | First open | Reopen | Page | Repeat | Typing | Clear |
| --- | --- | --- | --- | --- | --- | --- |
| Application | 36.19 / 48.47 (4) | 32.12 / 38.00 (12) | 9.04 / 13.26 (80) | 4.56 / 5.85 (80) | 2.55 / 4.25 (128) | 3.03 / 4.67 (32) |
| Workspace | 33.00 / 49.90 (4) | 30.86 / 39.29 (12) | 7.36 / 10.24 (32) | 3.85 / 4.80 (32) | 1.48 / 4.01 (128) | 3.20 / 4.65 (32) |
| Session | 32.44 / 47.34 (4) | 31.51 / 38.55 (12) | 7.37 / 10.28 (32) | 3.73 / 4.42 (32) | 1.44 / 3.86 (128) | 2.90 / 4.86 (32) |
| Terminal | 38.00 / 50.98 (4) | 30.12 / 35.98 (12) | 11.34 / 15.06 (32) | 3.81 / 4.29 (32) | 2.01 / 4.21 (128) | 2.81 / 4.36 (32) |

These samples cover navigation only. The original full probe stopped at
the font popup visibility/count check. Its extra popup, filter and edit
operations remain enabled by default and are excluded here. This small
baseline does not close SET-41 acceptance. No device or network was opened.
