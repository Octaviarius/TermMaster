# Real number (`number`)

A precision-preserving double spinbox accepts C-locale decimal and scientific notation. Schema minimum/maximum and exclusive bounds constrain stepping; finite-value and schema validation remain authoritative.

**Schema type**  `number`.

## Widget options

| Option | Effect |
| --- | --- |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(float, default=0.125, widget="number", minimum=0, maximum=1)
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Non-finite numbers are rejected. Integer-valued numbers must remain within the exact-double range. Python step becomes multipleOf; no decimals, suffix or singleStep widget option is consumed.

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
      type: number
      title: Real number
      default: 0.125
      x-settings-path: example/value
      x-widget: number
      minimum: 0
      maximum: 1
  required:
  - value
```

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
