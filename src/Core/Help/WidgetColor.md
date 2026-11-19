# Color picker (`color`)

Supported schema type: `string`.

A button shows the color code and a synchronized swatch. Choosing a color opens the Qt color dialog. Acceptance writes a #rrggbb string; cancellation retains the draft. Invalid loaded colors display a question-mark swatch.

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
      type: string
      title: Color picker
      default: '#33aaff'
      x-settings-path: example/value
      x-widget: color
      pattern: ^#[0-9A-Fa-f]{6}$
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="#33aaff", widget="color")
```

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

The builtin uses an RGB picker without an alpha option. The button is not a free-form color line editor; constrain accepted color syntax in the schema if required.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
