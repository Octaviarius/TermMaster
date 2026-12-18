# Decimal integer (`integer`)

A numeric spinbox edits decimal integers. Ranges fitting a C++ int use QSpinBox; wider ranges use a zero-decimal QDoubleSpinBox. Inclusive and exclusive bounds constrain stepping. Invalid loaded values retain their original type/text until an actual edit.

**Schema type**  `integer`.

## Widget options

| Option | Effect |
| --- | --- |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(int, default=12, widget="integer", minimum=0, maximum=100)
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

The supported exact integer range is -9007199254740991 through 9007199254740991. Python step emits multipleOf validation; it does not configure the spin increment.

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
      type: integer
      title: Decimal integer
      default: 12
      x-settings-path: example/value
      x-widget: integer
      minimum: 0
      maximum: 100
  required:
  - value
```

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
