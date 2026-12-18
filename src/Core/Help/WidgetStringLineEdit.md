# Single-line text (`stringLineEdit`)

A QLineEdit edits a string. Use schema minLength, maxLength and pattern to validate content. Validation errors remain in the draft until corrected; entering text does not invoke a processor.

**Schema type**  `string`.

## Widget options

| Option | Effect |
| --- | --- |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

```python
from pathlib import Path
from termaster import Property

# Declare inside a Processor subclass.
value = Property(str, default="Hello", widget="stringLineEdit")
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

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
      title: Single-line text
      default: Hello
      x-settings-path: example/value
      x-widget: stringLineEdit
      maxLength: 256
  required:
  - value
```

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
