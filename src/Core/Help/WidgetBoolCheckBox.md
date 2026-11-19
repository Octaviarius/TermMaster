# Boolean checkbox (`boolCheckBox`)

Supported schema type: `boolean`.

A compact checkbox represents true or false. The form title supplies the label. An unchecked box is a false value, not an absent setting. Use the separate presence/reset control to remove an override.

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

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits



Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
