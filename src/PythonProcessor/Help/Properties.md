# Property reference and native editors

Declare Property descriptors as class attributes. Names are stable configuration
keys and generated `x-settings-path` values. Renaming changes the stored key.
Read `self.field`; assigning raises `active configuration is immutable`. Initialize
ordinary mutable instance state in `start()`.

```text
Property(type, *, default=None, minimum=None, maximum=None, step=None,
         choices=None, title=None, group=None, description=None,
         documentation=None, widget=None,
         when=None, order=None, read_only=False, max_length=None, **options)
```

Always supply a typed default. The signature's None is not a nullable-property
feature. All defaults are validated during Check, including inactive fields.
Unknown runtime parameter keys are rejected.

## Supported types

| Type | Runtime value and validation |
| --- | --- |
| `bool` | Real boolean; integer 0/1 rejected |
| `int` | Exact integer excluding bool, within ±(2^53−1) |
| `float` | Finite number in that range; integer input becomes float |
| `str` | String; no implicit decoding from bytes |
| `pathlib.Path` | Persisted text becomes Path, relative to execution directory/workspace context |
| `Enum` subclass | Enum member at runtime; scalar member value persisted |

Enum values must be nonempty and share one supported scalar type: string,
integer, number or boolean. Numeric enum values obey exact-range bounds.
`Property(dict)` and `Property(list)` are unsupported. Generic settings YAML/custom
editors do not expand the Python Property type set or add recursive object forms.

## Field metadata

| Argument | Effect |
| --- | --- |
| `default` | Checked initial value; Enum members and Path text accepted |
| `minimum`, `maximum` | Inclusive numeric bounds |
| `step` | Positive increment; SDK validates relative to minimum or zero and emits JSON Schema multipleOf |
| `choices` | Allowed values; dictionaries generate label metadata (see the native editor limitation below) |
| `title` | Form label; otherwise derived from attribute name |
| `description` | Short hint shown with the field |
| `documentation` | Markdown notes in the selected parameter's Help details |
| `max_length` | Maximum number of characters for `str`. Emits `maxLength` in the schema |
| `group` | Generated `x-group` metadata |
| `order` | Generated `x-order`; declaration order is the default |
| `read_only` | `readOnly` editor hint; every running property is immutable |
| `widget` | Explicit `x-widget` editor identifier |
| `when` | Restricted selector condition; see [conditions](help:processing.codeflow.conditions) |
| `**options` | Flat `x-widget-options`; supported keys depend on editor |

`@processor(title=..., group=..., description=...)` attaches class metadata. The checked
descriptor uses its title. Use `group=` on each Property to group fields.
Use a class docstring or `documentation=` on the decorator for the article.
For file-backed modules, `documentation_file=` can supply the article instead.
Use `help_topic=` for a separate guide and `related=` for related catalog IDs.
See [Author a processor module](help:processing.codeflow.authoring).

## Hierarchical terminal groups

In terminal Lineflow properties, `/` separates nested presentation sections.
For example, this declaration places Payload size under CustomProto, then MoreData:

As a class attribute: `payload_size = Property(int, default=16,
title="Payload size", group="CustomProto/MoreData")`.

A slash-separated field title can add presentation sections beneath its group.
The attribute name remains the configuration key. Collapsing occurrence/group
sections preserves unapplied values and reset state. Reset restores an inherited
value through the normal draft and Apply flow.

Inline Python Code controls use the last Check/Apply descriptor, or the initial
template descriptor. Opening terminal properties does not run Check, import the
module or execute Python. Only declared Property metadata is shown; ordinary
private fields and recursive object members do not become form controls.

## Native editor options

See the [native widget catalog](help:developer.widgets) for supported types and
options. Path defaults select [filePath](help:widget.filePath); `mode="save"`
requests a save chooser, and `kind="directory"` selects
[directoryPath](help:widget.directoryPath). Raw relative text remains in settings
while runtime code receives a resolved Path. A chooser does not read/write contents.
`widget="multiline"` selects [multiline](help:widget.multiline) for strings.
Arbitrary options are forwarded, not interpreted by the SDK; misspelled options
do not create behavior. Dictionary choices generate `labels` in value order, but
the current native form does not consume that key. Use a choices list plus
`variantTitles={stored_value: display_label}` for native choice captions.

The SDK step check is relative to minimum (or zero), while generated multipleOf
is relative to zero. Choose aligned minima/steps so both validations agree. This
does not configure the native spin-box increment.

## Property showcase

This complete showcase passes data when Enabled is true, otherwise suppresses it.
It performs no file I/O. Its Help preview controls use the actual generated descriptor.

```python
from enum import Enum
from pathlib import Path
from termaster import Processor, Property, Input, Output, handles, processor

class Encoding(Enum):
    HEX = "hex"
    TEXT = "text"

@processor(title="Property showcase", group="Examples", description="Typed declarations")
class Codeflow(Processor):
    enabled = Property(bool, default=True, title="Enabled", group="General", order=0)
    count = Property(int, default=2, minimum=0, maximum=16, step=2, group="General", order=1)
    ratio = Property(float, default=1.5, minimum=0.0, maximum=4.0, step=0.5, group="General", order=2)
    label = Property(str, default="demo", description="A short label", group="General", order=3)
    encoding = Property(Encoding, default=Encoding.HEX, group="General", order=4)
    style = Property(str, default="compact", choices=["compact", "wide"], variantTitles={"compact": "Compact view", "wide": "Wide view"}, group="General", order=5)
    source = Property(Path, default="input.bin", mode="open", filter="Binary (*.bin);;All files (*)", group="Files", order=6)
    target = Property(Path, default="output.bin", mode="save", group="Files", order=7)
    folder = Property(Path, default=".", kind="directory", group="Files", order=8)
    note = Property(str, default="Ready", widget="multiline", read_only=True, group="General", order=9)
    incoming = Input()
    outgoing = Output()

    @handles(incoming, output=outgoing)
    def process(self, data):
        return data if self.enabled else None
```
