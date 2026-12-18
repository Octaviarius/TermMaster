# Color picker (`color`)

A button shows the color code and a synchronized swatch. Choosing a color opens the Qt color dialog. Acceptance writes a #rrggbb string; cancellation retains the draft. Invalid loaded colors display a question-mark swatch.

**Schema type**  `string`.

## Widget options

| Option | Effect |
| --- | --- |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Descriptor example

Save the entire descriptor. The `content` section contains the Draft 7 schema.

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
      title: Color picker
      default: '#33aaff'
      x-settings-path: example/value
      x-widget: color
      pattern: ^#[0-9A-Fa-f]{6}$
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="#33aaff", widget="color")
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

The builtin uses an RGB picker without an alpha option. The button is not a free-form color line editor; constrain accepted color syntax in the schema if required.

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
