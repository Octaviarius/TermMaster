# Structured YAML (`yaml`)

A plain-text YAML editor represents the entire object or array as one field. It parses the text into a typed value before schema validation. Nested properties are not recursively converted into form rows.

**Schema type**  `object`, `array`, and scalar/untyped values when explicit YAML syntax is desired.

## Widget options

| Option | Effect |
| --- | --- |
| `fullWidth` | Set to `true` to span the row and use the field title as the accessible name. |

## Python Property

Python Property supports bool/int/float/str/Path/Enum only: dict and list declarations are unsupported. Use a native YAML settings descriptor for structured fields. For a YAML string scalar quote ambiguous text; use multiline for literal string editing.

## Behavior and limits

Use Draft 7 items/properties/additionalProperties to validate the complete value. Object and array fields automatically use YAML when no explicit widget is selected.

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
      type: object
      title: Structured YAML
      default:
        prefix: '[rx] '
        enabled: true
      x-settings-path: example/value
      x-widget: yaml
      additionalProperties: true
  required:
  - value
```

## Array example

Replace the example field definition with this schema to edit a bounded list as a single YAML value. The editor text would be `["one", "two"]` or an equivalent block sequence.

```yaml
type: array
title: Packet labels
default: [one, two]
maxItems: 32
items:
  type: string
  maxLength: 64
x-settings-path: example/labels
x-widget: yaml
x-widget-options:
  fullWidth: true
```

For objects use `properties`, `required` and `additionalProperties` inside the field schema. These validate the value; they do not create recursive GUI rows. Invalid or incomplete YAML stays visible and blocks Apply. YAML aliases and duplicate mapping keys are rejected rather than expanded or silently overwritten.

## Scalar Python Property

A scalar property may explicitly select the YAML editor, although literal text is usually clearer with multiline. The user must enter valid YAML representing the declared scalar type, for example `'false'` (quoted) for the string false.

```python
from termaster import Property

# Inside a Processor subclass; this remains a string, not a dict/list.
value = Property(str, default="false", widget="yaml")
```

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Plugin-owned editors](help:developer.widgets.plugins)
