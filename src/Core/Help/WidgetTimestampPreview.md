# Timestamp output preview (`timestampPreview`)

The native preview reads the whole effective draft configuration: format, timeZone and template. A sample-packet line accepts up to 256 characters and is neither saved nor sent. A bounded built-in Timestamp instance renders synthetic output, refreshes at randomized 100–1000 ms intervals while visible, and stops its timer when hidden. Invalid timestamp configuration displays a concrete error. No Python source is executed by this preview.

## Root auxiliary placement

Place `x-widget` on the schema root, beside `properties`. This creates an auxiliary presentation, not a saved property. Do not attach this widget to a Property or a bound field: it returns no value and ignores setValue. Ordinary companion fields remain flat and independently bound with `x-settings-path`.

## Consumed widget options

None; the caption and sample input are supplied by the builtin. Root `fullWidth` is not a field layout option.

## Complete descriptor

The full versioned envelope includes a flat Draft 7 root schema.

```yaml
version: 1
type: termaster.settings-schema
description: Widget reference example
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  x-widget: timestampPreview
  properties:
    format:
      type: string
      default: yyyy-MM-dd HH:mm:ss.zzz
      maxLength: 512
      x-settings-path: format
    timeZone:
      type: string
      enum:
      - local
      - utc
      default: local
      x-settings-path: timeZone
    template:
      type: string
      default: '[{datetime}] {packet}'
      maxLength: 4096
      x-settings-path: template
  required:
  - format
  - timeZone
  - template
```

## Python and preview limits

Python Property cannot attach a root auxiliary widget. Use a native descriptor when this auxiliary is required; ordinary Python string/color/font properties still work independently. The help preview renders declared schema and synthetic values only. It does not load a plugin source, start a processor graph, write settings or connect a terminal.

See [Widget catalogue](help:developer.widgets).
