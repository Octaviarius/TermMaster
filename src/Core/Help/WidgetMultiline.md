# Multiline text (`multiline`)

A plain-text editor preserves line breaks. Its preferred height is bounded between 90 and 180 pixels. A string remains a string, including text that resembles YAML.

**Schema type**  `string`.

## Widget options

| Option | Effect |
| --- | --- |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="First line\nSecond line", widget="multiline")
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Use yaml for structured values; multiline on an object or array still follows structured YAML handling.

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Native settings form

The following YAML shows how a native settings form binds the editor. For a Lineflow node, the SDK builds the schema from the class declaration.

```yaml
version: 1
type: termaster.settings-schema
description: Widget reference example
content:
  $schema: http://json-schema.org/draft-07/schema#
  type: object
  properties:
    value:
      type: string
      title: Multiline text
      default: 'First line

        Second line'
      x-settings-path: example/value
      x-widget: multiline
      maxLength: 4096
  required:
  - value
```

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
