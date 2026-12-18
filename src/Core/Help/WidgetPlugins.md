# Plugin-owned and application editors

These names are not Core builtins. They require the appropriate factory in the form's registry; a Python declaration cannot make an unavailable editor exist. The help catalogue does not instantiate them because availability and runtime context are host-owned. Unknown widgets produce an error. Native plugins must retain their factory/library until all editors are destroyed.

| Exact widget name | Owner | Value and behavior |
|---|---|---|
| `serialPortSelector` | SerialTerminal | String port identifier; discovers ports, presents device identity and permits a configured unavailable port. Selecting a port does not open it. |
| `serialBaudRateSelector` | SerialTerminal | Positive integer baud rate; editable standard-rate combo plus workspace serial/baudRates suggestions. Rates must be 1–2147483647; up to 256 custom positive 32-bit integers are accepted as suggestions. Selection does not configure hardware. |
| `consoleEnvironment` | ConsoleTerminal | Object of explicit environment overrides. String values include the valid empty string; null removes a variable. This table is not a Python dict Property. |
| `pluginManager` | App | Manage installed plugins, their dependencies and enablement in Application settings. |
| `processorCatalog` | App | Manage reusable workspace processor definitions under Processing / Processors. |
| `processorFavorites` | App | Choose up to 128 shared processor IDs for Lineflow and terminal selectors in Workspace settings. |
| `lineflowSettings` | Terminal controller | Edit the selected terminal's Bypass mode, paired Lineflow selection and local Inplace diagram. |
| `commandShortcuts` | App | Object keyed by stable command ID; searches commands and edits portable shortcuts with Clear, Reset and conflict validation. Empty string disables a binding; absent key uses its default. |
| `actionLayout` | App | Array of ordered group:ID and command:ID selectors for embedded/secondary terminal-group toolbar and status-bar placement. An empty array hides the actions. |
| `commandFavorites` | App | Array of favorite-command objects with name, text, terminator and optional customTerminator fields. The current schema permits up to 100 entries. |
| `loggingTags` | App | Object mapping tag names to trace/debug/info/warning/error/critical minimum levels. The most-specific colon-delimited tag wins. |

`serialPortSelector` consumes `refreshIntervalMs` (default 1000, clamped to 500–60000 ms) for inventory refresh. `serialBaudRateSelector` and `consoleEnvironment` consume no widget-specific options. The App registrations listed above ignore widget-specific options. Bound fields still support form-level `fullWidth`. Workspace baud-rate suggestions use the [integerTags](help:widget.integerTags) editor. These editors are intended for their real settings pages and are not generic Python processor parameter dependencies.

## Descriptor fragments

The following are properties inside a flat Draft 7 root object; wrap that root in the version 1 termaster.settings-schema envelope before loading it.

```yaml
properties:
  port:
    type: string
    default: ''
    x-settings-path: transport/port
    x-widget: serialPortSelector
  baudRate:
    type: integer
    minimum: 1
    maximum: 2147483647
    default: 115200
    x-settings-path: transport/baudRate
    x-widget: serialBaudRateSelector
  environment:
    type: object
    default: {}
    additionalProperties:
      type: [string, 'null']
    x-settings-path: transport/environment
    x-widget: consoleEnvironment
```

Only include fields whose factories the host has registered. The console environment schema also bounds property count, names and values in production. Application-owned editors are contextual settings pages, rather than portable processor Property examples. Use [yaml](help:widget.yaml) for general structured plugin configuration.

## Related topics

- [Widget catalogue](help:developer.widgets)
