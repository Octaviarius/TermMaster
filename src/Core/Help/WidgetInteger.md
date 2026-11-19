# Decimal integer (`integer`)

Supported schema type: `integer`.

A numeric spinbox edits decimal integers. Ranges fitting a C++ int use QSpinBox; wider ranges use a zero-decimal QDoubleSpinBox. Inclusive and exclusive bounds constrain stepping. Invalid loaded values retain their original type/text until an actual edit.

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

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(int, default=12, widget="integer", minimum=0, maximum=100)
```

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

The supported exact integer range is -9007199254740991 through 9007199254740991. Python step emits multipleOf validation; it does not configure the spin increment.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
