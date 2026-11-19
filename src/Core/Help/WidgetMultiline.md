# Multiline text (`multiline`)

Supported schema type: `string`.

A plain-text editor preserves line breaks. Its preferred height is bounded between 90 and 180 pixels. A string remains a string, including text that resembles YAML.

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
      title: Multiline text
      default: 'First line

        Second line'
      x-settings-path: example/value
      x-widget: multiline
      maxLength: 4096
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="First line\nSecond line", widget="multiline")
```

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

Use yaml for structured values; multiline on an object or array still follows structured YAML handling.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
