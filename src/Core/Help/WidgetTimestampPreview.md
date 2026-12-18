# Timestamp output preview (`timestampPreview`)

The native preview reads the whole effective draft configuration: format, timeZone and template. A sample-packet line accepts up to 256 characters and is neither saved nor sent. A bounded built-in Timestamp instance renders synthetic output, refreshes at randomized 100–1000 ms intervals while visible, and stops its timer when hidden. Invalid timestamp configuration displays a concrete error. No Python source is executed by this preview.

## Place the preview

Place `x-widget` beside `properties` at the schema root. The preview has no stored value and ignores `setValue`. Bind companion fields separately with `x-settings-path`. The `fullWidth` option applies only to bound fields.

## Widget options

The built-in preview supplies the caption and sample input. It has no configurable options.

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

## Related topics

- [Widget catalogue](help:developer.widgets)
