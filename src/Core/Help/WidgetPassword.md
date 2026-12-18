# Password text (`password`)

A single-line editor masks characters using Qt password echo mode. Masking is presentation only: it does not encrypt persisted values or turn them into secret storage.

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
value = Property(str, default="example", widget="password")
```

Declare the property inside a `Processor` subclass. Pass widget options as keyword arguments directly to `Property`.

## Behavior and limits

Do not use a real credential in shared examples or preview data.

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
      title: Password text
      default: example
      x-settings-path: example/value
      x-widget: password
      maxLength: 256
  required:
  - value
```

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
