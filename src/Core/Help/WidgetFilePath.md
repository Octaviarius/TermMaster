# File path (`filePath`)

Supported schema type: `string`.

A raw path line edit and chooser select a file. Default mode opens an existing file; mode: save selects a save destination. Choosing a path changes only the draft. No file is opened, written or created by the settings editor.

## Consumed widget options

mode: "save" selects SaveFile; any other value uses OpenFile. title: chooser title. filter: Qt file filter string. baseDirectory: relative chooser starting-location base. placeholder: line-edit placeholder. suggestions: list of completion strings or {windows: [...], unix: [...]}. All bound fields also accept `fullWidth: true`, consumed by the form to span the row and use the title as an accessible name. Other options do not configure this builtin.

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
      title: File path
      default: capture.bin
      x-settings-path: example/value
      x-widget: filePath
      maxLength: 32767
      x-widget-options:
        placeholder: Enter a path
        baseDirectory: .
        suggestions:
        - .
        - output
  required:
  - value
```

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(Path, default=Path("capture.bin"), widget="filePath", placeholder="Enter a path", baseDirectory=".", suggestions=[".", "output"])
```

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

Raw relative input is retained, without expansion or normalization. baseDirectory affects the chooser starting location, not persistence or Python Path resolution. Suggestions are case-insensitive completion hints, not installation or existence checks.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
