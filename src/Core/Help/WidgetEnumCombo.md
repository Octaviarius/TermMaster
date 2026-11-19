# Enumerated choice (`enumCombo`)

Supported schema types: scalar fields with `enum` (for example `string` or `integer`).

A combo box displays the schema enum values and returns the selected original typed value. A loaded value outside the choices remains invalid until explicitly replaced. Numeric enums remain numeric across reloads.

## Consumed widget options

variantTitles: mapping from each value converted to text to its display label. Missing labels fall back to the value text (null displays as null). All bound fields also accept `fullWidth: true`, consumed by the form to span the row and use the title as an accessible name. Other options do not configure this builtin.

## Descriptor example

Save the full versioned envelope as a settings descriptor; `content` is the Draft 7 schema.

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

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

With no explicit widget, enum takes precedence over the inferred boolean/numeric editor. Python choices={...} emits labels, which this builtin does not consume: use choices=[...] with variantTitles for captions.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
