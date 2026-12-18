# Directory path (`directoryPath`)

Enter a directory path or select one in the chooser. Cancelling leaves the draft unchanged. The editor neither creates directories nor checks access for the processor.

**Schema type**  `string`.

## Widget options

| Option | Effect |
| --- | --- |
| `title` | Sets the chooser title. |
| `filter` | Passes a Qt file filter to the chooser. |
| `baseDirectory` | Sets the starting location for relative paths. |
| `placeholder` | Shows a hint in the empty field. |
| `suggestions` | Supplies completions as a list or a map with `windows` and `unix` lists. |
| `mode` | Always selects a directory. |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(Path, default=Path("."), widget="directoryPath", placeholder="Enter a path", baseDirectory=".", suggestions=[".", "output"])
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

A Python Path Property defaults to filePath; use widget="directoryPath" or kind="directory". Paths resolve against the processor source directory during Python configuration preparation, independently of chooser baseDirectory.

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

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
