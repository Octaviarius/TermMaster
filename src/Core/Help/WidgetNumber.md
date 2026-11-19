# Real number (`number`)

Supported schema type: `number`.

A precision-preserving double spinbox accepts C-locale decimal and scientific notation. Schema minimum/maximum and exclusive bounds constrain stepping; finite-value and schema validation remain authoritative.

## Consumed widget options

None. All bound fields also accept `fullWidth: true`, consumed by the form to span the row and use the title as an accessible name. Other options do not configure this builtin.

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

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(float, default=0.125, widget="number", minimum=0, maximum=1)
```

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

Non-finite numbers are rejected. Integer-valued numbers must remain within the exact-double range. Python step becomes multipleOf; no decimals, suffix or singleStep widget option is consumed.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
