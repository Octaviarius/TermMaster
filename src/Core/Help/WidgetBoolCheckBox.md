# Boolean checkbox (`boolCheckBox`)

A compact checkbox represents true or false. The form title supplies the label. An unchecked box is a false value, not an absent setting. Use the separate presence/reset control to remove an override.

**Schema type**  `boolean`.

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
      type: boolean
      title: Boolean checkbox
      default: true
      x-settings-path: example/value
      x-widget: boolCheckBox
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(bool, default=True, widget="boolCheckBox")
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
