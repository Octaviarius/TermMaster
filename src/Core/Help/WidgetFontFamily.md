# Font family (`fontFamily`)

A dropdown shows installed font families, names and font samples. A second selector filters All fonts, Monospaced or Proportional without changing the draft. Unknown saved names are retained; selecting a family changes only the family, not font size.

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
      title: Font family
      default: Consolas
      x-settings-path: example/value
      x-widget: fontFamily
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="Consolas", widget="fontFamily")
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Installed fonts depend on the machine. This is not a full QFont dialog; size, weight and style are separate settings.

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
