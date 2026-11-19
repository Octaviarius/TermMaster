# Directory path (`directoryPath`)

Supported schema type: `string`.

A raw path line edit and directory chooser select a directory. Acceptance changes the draft; cancellation retains it. The editor does not create directories or validate accessibility on behalf of the processor.

## Consumed widget options

title: chooser title. filter: passed to the shared path chooser. baseDirectory: relative chooser starting-location base. placeholder: line-edit placeholder. suggestions: completion list or {windows: [...], unix: [...]}. mode is read by the adapter but directoryPath always uses Directory mode. All bound fields also accept `fullWidth: true`, consumed by the form to span the row and use the title as an accessible name. Other options do not configure this builtin.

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
      title: Directory path
      default: .
      x-settings-path: example/value
      x-widget: directoryPath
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
value = Property(Path, default=Path("."), widget="directoryPath", placeholder="Enter a path", baseDirectory=".", suggestions=[".", "output"])
```

The declaration belongs inside a `Processor` subclass; imports and assignment alone are a declaration snippet, not an executable processor. Widget options are keyword arguments, not a `widget_options` dictionary.

## Behavior and limits

A Python Path Property defaults to filePath; use widget="directoryPath" or kind="directory". Paths resolve against the processor source directory during Python configuration preparation, independently of chooser baseDirectory.

Edits are local drafts. Apply validates and saves through the settings owner; reset removes a local override and reveals the inherited/default value. A widget hint does not relax the schema type or constraints. Untouched invalid loaded values are preserved for diagnosis.

See [Widget catalogue](help:developer.widgets) and [Plugin-owned editors](help:developer.widgets.plugins).
