# Terminal appearance preview (`terminalPreview`)

The native TerminalDisplay renders a bounded seven-line sample with Unicode, text attributes and sixteen foreground/background colors. It reads effective draft context keys appearance/fontFamily, appearance/fontSize, appearance/foreground and appearance/background. The preview is noninteractive and has no transport or outgoing data.

## Place the preview

Place `x-widget` beside `properties` at the schema root. The preview has no stored value and ignores `setValue`. Bind companion fields separately with `x-settings-path`. The `fullWidth` option applies only to bound fields.

## Widget options

| Option | Effect |
| --- | --- |
| `title` | Sets the caption. The default is **Terminal preview**. |

## Python and preview limits

Python Property cannot attach a root auxiliary widget. Use a native descriptor when this auxiliary is required; ordinary Python string/color/font properties still work independently. The help preview renders declared schema and synthetic values only. It does not load a plugin source, start a processor graph, write settings or connect a terminal.

## Native settings form

The following YAML shows how a native settings form binds the editor. For a Lineflow node, the SDK builds the schema from the class declaration.

```yaml
version: 1
type: termaster.settings-schema
description: Widget reference example
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  x-widget: terminalPreview
  properties:
    family:
      type: string
      default: Consolas
      x-widget: fontFamily
      x-settings-path: appearance/fontFamily
    size:
      type: number
      minimum: 6
      maximum: 48
      default: 12
      x-settings-path: appearance/fontSize
    foreground:
      type: string
      default: '#eeeeee'
      x-widget: color
      x-settings-path: appearance/foreground
    background:
      type: string
      default: '#15191f'
      x-widget: color
      x-settings-path: appearance/background
  required:
  - family
  - size
  - foreground
  - background
  x-widget-options:
    title: Appearance draft
```

## Related topics

- [Widget catalogue](help:developer.widgets)
