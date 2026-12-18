# Hexadecimal integer (`hexInteger`)

Enter hexadecimal digits in either case, optionally prefixed with `0x`. When editing finishes, the field shows uppercase digits with the `0x` prefix and stores a number.

**Schema type**  `integer`.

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
      type: integer
      title: Hexadecimal integer
      default: 4294967295
      x-settings-path: example/value
      x-widget: hexInteger
      minimum: 0
      maximum: 4294967295
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(int, default=0xFFFFFFFF, widget="hexInteger", minimum=0, maximum=4294967295)
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Only nonnegative exact integers up to 9007199254740991 are supported. Inclusive/exclusive bounds produce errors rather than clamping. All uint32 values are representable.

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
