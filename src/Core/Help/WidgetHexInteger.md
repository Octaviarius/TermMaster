# Hexadecimal integer (`hexInteger`)

Supported schema type: `integer`.

A hexadecimal line editor accepts uppercase or lowercase digits with an optional 0x prefix. Accepted edits normalize to uppercase digits with a 0x prefix on editing completion. The stored value remains numeric, not a hex string.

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

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

Only nonnegative exact integers up to 9007199254740991 are supported. Inclusive/exclusive bounds produce errors rather than clamping. All uint32 values are representable.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
