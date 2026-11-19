# Terminal appearance preview (`terminalPreview`)

The native TerminalDisplay renders a bounded seven-line sample with Unicode, text attributes and sixteen foreground/background colors. It reads effective draft context keys appearance/fontFamily, appearance/fontSize, appearance/foreground and appearance/background. The preview is noninteractive and has no transport or outgoing data.

## Root auxiliary placement

Place `x-widget` on the schema root, beside `properties`. This creates an auxiliary presentation, not a saved property. Do not attach this widget to a Property or a bound field: it returns no value and ignores setValue. Ordinary companion fields remain flat and independently bound with `x-settings-path`.

## Consumed widget options

`title`: group-box caption, defaulting to Terminal preview. Root `fullWidth` is not a field layout option.

## Complete descriptor

The full versioned envelope includes a flat Draft 7 root schema.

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

## Python and preview limits

Python Property cannot attach a root auxiliary widget. Use a native descriptor when this auxiliary is required; ordinary Python string/color/font properties still work independently. The help preview renders declared schema and synthetic values only. It does not load a plugin source, start a processor graph, write settings or connect a terminal.

See [Widget catalogue](help:developer.widgets).
