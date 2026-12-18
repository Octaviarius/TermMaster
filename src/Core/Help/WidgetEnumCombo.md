# Enumerated choice (`enumCombo`)

A combo box displays the schema enum values and returns the selected original typed value. A loaded value outside the choices remains invalid until explicitly replaced. Numeric enums remain numeric across reloads.

**Schema type**  scalar fields with `enum` (for example `string` or `integer`).

## Widget options

| Option | Effect |
| --- | --- |
| `variantTitles` | Maps string representations of values to captions. Missing captions use the value text, including `null`. |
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
      title: Enumerated choice
      default: raw
      x-settings-path: example/value
      x-widget: enumCombo
      enum:
      - raw
      - hex
      x-widget-options:
        variantTitles:
          raw: Raw bytes
          hex: Hex text
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="raw", widget="enumCombo", choices=["raw", "hex"], variantTitles={"raw": "Raw bytes", "hex": "Hex text"})
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Without an explicit widget, `enum` takes precedence over the inferred boolean or numeric editor. For Python captions, use `choices=[...]` with `variantTitles`. The editor ignores labels from `choices={...}`.

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
