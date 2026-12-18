# File path (`filePath`)

Enter a file path or use the chooser to select an existing file or a save destination. The selection updates the draft without opening, creating or writing the file.

**Schema type**  `string`.

## Widget options

| Option | Effect |
| --- | --- |
| `title` | Sets the chooser title. |
| `filter` | Passes a Qt file filter to the chooser. |
| `baseDirectory` | Sets the starting location for relative paths. |
| `placeholder` | Shows a hint in the empty field. |
| `suggestions` | Supplies completions as a list or a map with `windows` and `unix` lists. |
| `mode` | Use `save` for a destination file. All other values select an existing file. |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(Path, default=Path("capture.bin"), widget="filePath", placeholder="Enter a path", baseDirectory=".", suggestions=[".", "output"])
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Raw relative input is retained, without expansion or normalization. baseDirectory affects the chooser starting location, not persistence or Python Path resolution. Suggestions are case-insensitive completion hints, not installation or existence checks.

**Apply** validates and saves the draft. **Reset** removes the local override and restores the inherited value or default. The schema still applies. Unchanged invalid values remain available for diagnosis.

## Native settings form

The following YAML shows how a native settings form binds the editor. For a Lineflow node, the SDK builds the schema from the class declaration.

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

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
